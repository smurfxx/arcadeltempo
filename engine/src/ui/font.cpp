#include "ui/font.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "overlay.h"

namespace ui {

uint32_t nextCodepoint(const std::string& s, size_t& i) {
    const uint8_t c = uint8_t(s[i++]);
    int extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    if (!extra) return c;
    uint32_t cp = c & (0x3F >> extra);
    for (; extra > 0; extra--) {
        if (i >= s.size() || (uint8_t(s[i]) & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | (uint8_t(s[i++]) & 0x3F);
    }
    return cp;
}

// ---------------------------------------------------------------- TrueType

uint32_t TrueType::u32(size_t o) const {
    if (o + 4 > d_.size()) return 0;
    return uint32_t(d_[o]) << 24 | uint32_t(d_[o + 1]) << 16 | uint32_t(d_[o + 2]) << 8 | d_[o + 3];
}
uint16_t TrueType::u16(size_t o) const {
    if (o + 2 > d_.size()) return 0;
    return uint16_t(d_[o] << 8 | d_[o + 1]);
}

bool TrueType::load(const std::string& path) {
    unitsPerEm_ = 0;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    d_.resize(n > 0 ? size_t(n) : 0);
    const bool read = n > 12 && std::fread(d_.data(), 1, d_.size(), f) == d_.size();
    std::fclose(f);
    if (!read || (u32(0) != 0x00010000 && u32(0) != 0x74727565)) {  // TrueType outlines only
        d_.clear();
        return false;
    }
    size_t head = 0, hhea = 0, maxp = 0, cmap = 0;
    const int tables = u16(4);
    for (int i = 0; i < tables; i++) {
        const size_t e = 12 + size_t(i) * 16;
        const uint32_t tag = u32(e), off = u32(e + 8);
        if (tag == 0x68656164) head = off;       // head
        else if (tag == 0x68686561) hhea = off;  // hhea
        else if (tag == 0x6D617870) maxp = off;  // maxp
        else if (tag == 0x636D6170) cmap = off;  // cmap
        else if (tag == 0x676C7966) glyf_ = off; // glyf
        else if (tag == 0x6C6F6361) loca_ = off; // loca
        else if (tag == 0x686D7478) hmtx_ = off; // hmtx
    }
    if (!head || !hhea || !maxp || !cmap || !glyf_ || !loca_ || !hmtx_) {
        d_.clear();
        return false;
    }
    // Unicode BMP subtable in format 4
    const int subtables = u16(cmap + 2);
    for (int i = 0; i < subtables && !cmap4_; i++) {
        const size_t rec = cmap + 4 + size_t(i) * 8;
        const int platform = u16(rec), encoding = u16(rec + 2);
        const size_t sub = cmap + u32(rec + 4);
        if (((platform == 3 && encoding == 1) || platform == 0) && u16(sub) == 4) cmap4_ = sub;
    }
    if (!cmap4_) {
        d_.clear();
        return false;
    }
    locaLong_ = s16(head + 50);
    ascent_ = s16(hhea + 4);
    descent_ = s16(hhea + 6);
    numHMetrics_ = u16(hhea + 34);
    numGlyphs_ = u16(maxp + 4);
    unitsPerEm_ = u16(head + 18);
    return unitsPerEm_ > 0;
}

uint16_t TrueType::glyphIndex(uint32_t cp) const {
    if (!ok() || cp > 0xFFFF) return 0;
    const size_t c = cmap4_;
    const int segX2 = u16(c + 6);
    const size_t ends = c + 14, starts = ends + segX2 + 2, deltas = starts + segX2, ranges = deltas + segX2;
    for (int i = 0; i < segX2 / 2; i++) {
        if (cp > u16(ends + 2 * size_t(i))) continue;
        const uint32_t start = u16(starts + 2 * size_t(i));
        if (cp < start) return 0;
        const uint16_t delta = u16(deltas + 2 * size_t(i)), ro = u16(ranges + 2 * size_t(i));
        if (!ro) return uint16_t(cp + delta);
        const uint16_t g = u16(ranges + 2 * size_t(i) + ro + 2 * (cp - start));
        return g ? uint16_t(g + delta) : 0;
    }
    return 0;
}

float TrueType::advance(uint32_t cp, float px) const {
    if (!ok()) return 0;
    const int g = glyphIndex(cp);
    const int m = std::min(g, numHMetrics_ - 1);
    return u16(hmtx_ + 4 * size_t(m)) * px / unitsPerEm_;
}

void TrueType::outline(uint16_t g, std::vector<std::vector<Point>>& contours, int depth) const {
    if (g >= numGlyphs_ || depth > 4) return;
    const size_t at = locaLong_ ? u32(loca_ + 4 * size_t(g)) : size_t(u16(loca_ + 2 * size_t(g))) * 2;
    const size_t next = locaLong_ ? u32(loca_ + 4 * size_t(g) + 4) : size_t(u16(loca_ + 2 * size_t(g) + 2)) * 2;
    if (next <= at) return;  // empty (a space)
    const size_t p0 = glyf_ + at;
    const int n = s16(p0);
    if (n >= 0) {  // simple glyph
        std::vector<int> ends(static_cast<size_t>(n));
        for (int i = 0; i < n; i++) ends[size_t(i)] = u16(p0 + 10 + 2 * size_t(i));
        if (!n) return;
        const int points = ends.back() + 1;
        size_t p = p0 + 10 + 2 * size_t(n);
        p += 2 + u16(p);  // instructions
        std::vector<uint8_t> flags;
        while (int(flags.size()) < points && p < d_.size()) {
            const uint8_t fl = d_[p++];
            flags.push_back(fl);
            if (fl & 8 && p < d_.size()) {
                int rep = d_[p++];
                while (rep-- > 0 && int(flags.size()) < points) flags.push_back(fl);
            }
        }
        if (int(flags.size()) < points) return;
        std::vector<Point> pts(static_cast<size_t>(points));
        int v = 0;
        for (int i = 0; i < points; i++) {
            const uint8_t fl = flags[size_t(i)];
            if (fl & 2) {
                const int dv = p < d_.size() ? d_[p] : 0;
                p++;
                v += (fl & 16) ? dv : -dv;
            } else if (!(fl & 16)) {
                v += s16(p);
                p += 2;
            }
            pts[size_t(i)].x = float(v);
            pts[size_t(i)].on = fl & 1;
        }
        v = 0;
        for (int i = 0; i < points; i++) {
            const uint8_t fl = flags[size_t(i)];
            if (fl & 4) {
                const int dv = p < d_.size() ? d_[p] : 0;
                p++;
                v += (fl & 32) ? dv : -dv;
            } else if (!(fl & 32)) {
                v += s16(p);
                p += 2;
            }
            pts[size_t(i)].y = float(v);
        }
        int first = 0;
        for (int c = 0; c < n; c++) {
            const int last = ends[size_t(c)];
            if (last < first || last >= points) break;
            contours.emplace_back(pts.begin() + first, pts.begin() + last + 1);
            first = last + 1;
        }
        return;
    }
    // composite glyph: other glyphs moved / scaled (accented letters)
    size_t p = p0 + 10;
    for (;;) {
        const uint16_t fl = u16(p), child = u16(p + 2);
        p += 4;
        float dx, dy;
        if (fl & 1) {
            dx = s16(p);
            dy = s16(p + 2);
            p += 4;
        } else {
            dx = float(int8_t(p < d_.size() ? d_[p] : 0));
            dy = float(int8_t(p + 1 < d_.size() ? d_[p + 1] : 0));
            p += 2;
        }
        if (!(fl & 2)) dx = dy = 0;  // point matching: not supported
        float a = 1, b = 0, c = 0, e = 1;
        auto f2 = [&](size_t o) { return s16(o) / 16384.0f; };
        if (fl & 8) {
            a = e = f2(p);
            p += 2;
        } else if (fl & 0x40) {
            a = f2(p);
            e = f2(p + 2);
            p += 4;
        } else if (fl & 0x80) {
            a = f2(p);
            b = f2(p + 2);
            c = f2(p + 4);
            e = f2(p + 6);
            p += 8;
        }
        const size_t before = contours.size();
        outline(child, contours, depth + 1);
        for (size_t i = before; i < contours.size(); i++)
            for (Point& q : contours[i]) {
                const float x = q.x, y = q.y;
                q.x = a * x + c * y + dx;
                q.y = b * x + e * y + dy;
            }
        if (!(fl & 0x20) || p >= d_.size()) break;
    }
}

namespace {

// Signed-area accumulation rasterizer: each edge adds its coverage to the cells it crosses,
// a running sum along the rows gives the coverage of every pixel.
struct Raster {
    int w, h;
    std::vector<float> acc;
    Raster(int w_, int h_) : w(w_), h(h_), acc(size_t(w_) * h_ + 4, 0.0f) {}

    void add(long i, float v) {
        if (i >= 0 && i < long(acc.size())) acc[size_t(i)] += v;
    }
    void line(float x0, float y0, float x1, float y1) {
        if (y0 == y1) return;
        float dir = 1;
        if (y0 > y1) {
            std::swap(x0, x1);
            std::swap(y0, y1);
            dir = -1;
        }
        const float dxdy = (x1 - x0) / (y1 - y0);
        float x = x0;
        if (y0 < 0) x -= y0 * dxdy;
        const int yEnd = std::min(h, int(std::ceil(y1)));
        for (int y = std::max(0, int(y0)); y < yEnd; y++) {
            const long row = long(y) * w;
            const float dy = std::min(float(y + 1), y1) - std::max(float(y), y0);
            const float xnext = x + dxdy * dy;
            const float d = dy * dir;
            const float xa = std::min(x, xnext), xb = std::max(x, xnext);
            const float xaFloor = std::floor(xa);
            const int ia = int(xaFloor);
            const float xbCeil = std::ceil(xb);
            const int ib = int(xbCeil);
            if (ib <= ia + 1) {
                const float xmf = 0.5f * (x + xnext) - xaFloor;
                add(row + ia, d - d * xmf);
                add(row + ia + 1, d * xmf);
            } else {
                const float s = 1.0f / (xb - xa);
                const float xaf = xa - xaFloor;
                const float a0 = 0.5f * s * (1 - xaf) * (1 - xaf);
                const float xbf = xb - xbCeil + 1;
                const float am = 0.5f * s * xbf * xbf;
                add(row + ia, d * a0);
                if (ib == ia + 2) {
                    add(row + ia + 1, d * (1 - a0 - am));
                } else {
                    const float a1 = s * (1.5f - xaf);
                    add(row + ia + 1, d * (a1 - a0));
                    for (int xi = ia + 2; xi < ib - 1; xi++) add(row + xi, d * s);
                    const float a2 = a1 + float(ib - ia - 3) * s;
                    add(row + ib - 1, d * (1 - a2 - am));
                }
                add(row + ib, d * am);
            }
            x = xnext;
        }
    }
};

}  // namespace

TrueType::Bitmap TrueType::render(uint32_t cp, float px) const {
    Bitmap bm;
    if (!ok()) return bm;
    std::vector<std::vector<Point>> contours;
    outline(glyphIndex(cp), contours);
    if (contours.empty()) return bm;
    const float scale = px / unitsPerEm_;
    float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
    for (const auto& c : contours)
        for (const Point& p : c) {
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y);
            maxY = std::max(maxY, p.y);
        }
    const int x0 = int(std::floor(minX * scale)) - 1, x1 = int(std::ceil(maxX * scale)) + 1;
    const int top = int(std::ceil(maxY * scale)), bottom = int(std::floor(minY * scale));
    bm.w = x1 - x0 + 1;
    bm.h = top - bottom;
    if (bm.w <= 0 || bm.h <= 0 || bm.w > 2048 || bm.h > 2048) return Bitmap{};
    bm.left = x0;
    bm.top = top;
    Raster ras(bm.w, bm.h);
    auto X = [&](float x) { return x * scale - float(x0); };
    auto Y = [&](float y) { return float(top) - y * scale; };
    for (const auto& c : contours) {
        if (c.size() < 2) continue;
        // implied on-curve points between two off-curve ones, then start on an on-curve point
        std::vector<Point> q;
        for (size_t i = 0; i < c.size(); i++) {
            const Point& a = c[i];
            const Point& b = c[(i + 1) % c.size()];
            q.push_back(a);
            if (!a.on && !b.on) q.push_back({(a.x + b.x) / 2, (a.y + b.y) / 2, true});
        }
        const auto firstOn = std::find_if(q.begin(), q.end(), [](const Point& p) { return p.on; });
        if (firstOn == q.end()) continue;
        std::rotate(q.begin(), firstOn, q.end());
        const size_t n = q.size();
        float cx = X(q[0].x), cy = Y(q[0].y);
        size_t i = 1;
        while (i <= n) {
            const Point& p = q[i % n];
            if (p.on) {
                const float nx = X(p.x), ny = Y(p.y);
                ras.line(cx, cy, nx, ny);
                cx = nx;
                cy = ny;
                i++;
            } else {
                const Point& e = q[(i + 1) % n];
                const float ctlX = X(p.x), ctlY = Y(p.y), ex = X(e.x), ey = Y(e.y);
                const float len = std::hypot(ctlX - cx, ctlY - cy) + std::hypot(ex - ctlX, ey - ctlY);
                const int steps = std::clamp(int(len / 2.5f) + 1, 1, 24);
                for (int s = 1; s <= steps; s++) {
                    const float t = float(s) / float(steps), u = 1 - t;
                    const float nx = u * u * cx + 2 * u * t * ctlX + t * t * ex;
                    const float ny = u * u * cy + 2 * u * t * ctlY + t * t * ey;
                    ras.line(cx, cy, nx, ny);
                    cx = nx;
                    cy = ny;
                }
                i += 2;
            }
        }
    }
    bm.a.resize(size_t(bm.w) * bm.h);
    float sum = 0;
    for (size_t k = 0; k < bm.a.size(); k++) {
        sum += ras.acc[k];
        bm.a[k] = uint8_t(std::min(1.0f, std::fabs(sum)) * 255.0f + 0.5f);
    }
    return bm;
}

// ---------------------------------------------------------------- Text

namespace {

std::string findFont(const std::vector<std::string>& names) {
    namespace fs = std::filesystem;
    std::vector<std::string> dirs;
    if (const char* win = std::getenv("WINDIR")) dirs.push_back(std::string(win) + "/Fonts");
    dirs.push_back("C:/Windows/Fonts");
    for (const char* d : {"/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/TTF", "/usr/share/fonts/dejavu",
                          "/usr/share/fonts/truetype/noto", "/usr/share/fonts/noto", "/system/fonts"})
        dirs.push_back(d);
    std::error_code ec;
    for (const std::string& n : names)
        for (const std::string& d : dirs)
            if (fs::exists(fs::path(d) / n, ec)) return (fs::path(d) / n).string();
    // anywhere under the usual font folders (Linux distributions differ)
    std::vector<std::string> roots = {"/usr/share/fonts", "/usr/local/share/fonts"};
    if (const char* home = std::getenv("HOME")) roots.push_back(std::string(home) + "/.local/share/fonts");
    for (const std::string& root : roots) {
        if (!fs::is_directory(root, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator();
             it.increment(ec))
            for (const std::string& n : names)
                if (it->path().filename() == n) return it->path().string();
    }
    return {};
}

}  // namespace

Text::~Text() {
    for (auto& [k, g] : cache_)
        if (g.tex) SDL_DestroyTexture(g.tex);
}

bool Text::load() {
    const std::string reg = findFont({"segoeui.ttf", "DejaVuSans.ttf", "NotoSans-Regular.ttf", "Roboto-Regular.ttf",
                                      "LiberationSans-Regular.ttf"});
    if (reg.empty() || !regular_.load(reg)) return false;
    const std::string bold = findFont({"seguisb.ttf", "segoeuib.ttf", "DejaVuSans-Bold.ttf", "NotoSans-Bold.ttf",
                                       "Roboto-Bold.ttf", "LiberationSans-Bold.ttf"});
    if (!bold.empty()) bold_.load(bold);
    return true;
}

const Text::Glyph& Text::glyph(uint32_t cp, int px, bool bold) {
    bold = bold && bold_.ok();
    const uint64_t key = uint64_t(cp) | uint64_t(px) << 32 | uint64_t(bold) << 48;
    auto found = cache_.find(key);
    if (found != cache_.end()) return found->second;
    Glyph g;
    std::vector<uint32_t> argb;
    if (hasFont()) {
        const TrueType& f = face(bold);
        if (!f.has(cp) && cp > ' ') cp = f.has(0xFFFD) ? 0xFFFD : '?';
        const TrueType::Bitmap bm = f.render(cp, float(px));
        g.advance = f.advance(cp, float(px));
        g.w = bm.w;
        g.h = bm.h;
        g.left = bm.left;
        g.top = bm.top;
        argb.resize(bm.a.size());
        for (size_t i = 0; i < bm.a.size(); i++) argb[i] = uint32_t(bm.a[i]) << 24 | 0xFFFFFF;
    } else {  // built-in capitals, whole pixels
        const int s = std::max(1, (px + 5) / 10);
        g.advance = float(6 * s);
        const char* pattern = cp < 128 ? overlay::glyph(char(cp)) : nullptr;
        if (pattern) {
            g.w = 5 * s;
            g.h = 7 * s;
            g.top = 7 * s;
            argb.assign(size_t(g.w) * g.h, 0);
            for (int y = 0; y < g.h; y++)
                for (int x = 0; x < g.w; x++)
                    if (pattern[(y / s) * 5 + x / s] == '#') argb[size_t(y) * g.w + x] = 0xFFFFFFFF;
        }
    }
    if (g.w > 0 && g.h > 0) {
        g.tex = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, g.w, g.h);
        if (g.tex) {
            SDL_UpdateTexture(g.tex, nullptr, argb.data(), g.w * 4);
            SDL_SetTextureBlendMode(g.tex, SDL_BLENDMODE_BLEND);
        }
    }
    return cache_.emplace(key, g).first->second;
}

int Text::width(const std::string& s, float px, bool bold) {
    const int size = std::max(1, int(px + 0.5f));
    float w = 0;
    for (size_t i = 0; i < s.size();) w += glyph(nextCodepoint(s, i), size, bold).advance;
    return int(std::ceil(w));
}

void Text::draw(int x, int y, const std::string& s, float px, SDL_Color c, bool bold) {
    const int size = std::max(1, int(px + 0.5f));
    float asc, desc;
    if (hasFont()) {
        asc = face(bold).ascent(float(size));
        desc = face(bold).descent(float(size));
    } else {
        asc = float(7 * std::max(1, (size + 5) / 10));
        desc = 0;
    }
    const int baseline = y + int((float(lineHeight(px)) - (asc + desc)) / 2 + asc + 0.5f);
    float pen = float(x);
    for (size_t i = 0; i < s.size();) {
        const Glyph& g = glyph(nextCodepoint(s, i), size, bold);
        if (g.tex) {
            SDL_SetTextureColorMod(g.tex, c.r, c.g, c.b);
            SDL_SetTextureAlphaMod(g.tex, c.a);
            const SDL_Rect dst{int(std::lround(pen)) + g.left, baseline - g.top, g.w, g.h};
            SDL_RenderCopy(r_, g.tex, nullptr, &dst);
        }
        pen += g.advance;
    }
}

std::vector<std::string> Text::wrap(const std::string& s, float px, int maxW, bool bold) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= s.size()) {
        size_t nl = s.find('\n', start);
        if (nl == std::string::npos) nl = s.size();
        const std::string para = s.substr(start, nl - start);
        std::string line;
        size_t p = 0;
        while (p <= para.size()) {
            size_t sp = para.find(' ', p);
            if (sp == std::string::npos) sp = para.size();
            const std::string word = para.substr(p, sp - p);
            const std::string tryLine = line.empty() ? word : line + " " + word;
            if (!line.empty() && width(tryLine, px, bold) > maxW) {
                lines.push_back(line);
                line = word;
            } else {
                line = tryLine;
            }
            p = sp + 1;
        }
        lines.push_back(line);
        start = nl + 1;
    }
    return lines;
}

}  // namespace ui
