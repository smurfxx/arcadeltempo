#include "render.h"

#include <algorithm>
#include <cmath>
#include <limits>

void Canvas::resize(int w_, int h_) {
    w = w_;
    h = h_;
    px.assign(size_t(w) * h, 0);
    z.assign(size_t(w) * h, std::numeric_limits<float>::infinity());
}

void Canvas::clearZ() { std::fill(z.begin(), z.end(), std::numeric_limits<float>::infinity()); }

void blit(Canvas& c, const Sprite& s) {
    for (int y = 0; y < s.h; y++) {
        const int dy = s.y + y;
        if (dy < 0 || dy >= c.h) continue;
        for (int x = 0; x < s.w; x++) {
            const int dx = s.x + x;
            if (dx < 0 || dx >= c.w) continue;
            const size_t i = size_t(y) * s.w + x;
            if (s.mask[i]) c.px[size_t(dy) * c.w + dx] = s.px[i];
        }
    }
}

void drawLine(Canvas& c, int x0, int y0, int x1, int y1, uint16_t color) {
    const int dx = std::abs(x1 - x0), dy = -std::abs(y1 - y0);
    const int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (int guard = 0; guard < 8192; guard++) {
        if (x0 >= 0 && x0 < c.w && y0 >= 0 && y0 < c.h) c.px[size_t(y0) * c.w + x0] = color;
        if (x0 == x1 && y0 == y1) break;
        const int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

// camera space: c = R * (p - pos)
static void toCamera(const Room3D& r, const float p[3], float out[3]) {
    const float d[3] = {p[0] - r.pos[0], p[1] - r.pos[1], p[2] - r.pos[2]};
    for (int i = 0; i < 3; i++) out[i] = r.rot[i * 3] * d[0] + r.rot[i * 3 + 1] * d[1] + r.rot[i * 3 + 2] * d[2];
}

bool project(const Room3D& r, const Canvas& c, const float p[3], float& sx, float& sy) {
    float cc[3];
    toCamera(r, p, cc);
    if (cc[2] <= 1.f) return false;
    sx = c.w / 2.f + r.focal * cc[0] / cc[2];
    sy = c.h / 2.f + r.focal * cc[1] / cc[2];
    return true;
}

static bool insideQuad(const Panel& p, float x, float z) {
    bool in = false;
    for (int i = 0, j = 3; i < 4; j = i++) {
        if ((p.z[i] > z) != (p.z[j] > z) && x < (p.x[j] - p.x[i]) * (z - p.z[i]) / (p.z[j] - p.z[i]) + p.x[i])
            in = !in;
    }
    return in;
}

bool pickFloor(const Room3D& r, const Canvas& c, float sx, float sy, float out[3]) {
    const float dc[3] = {(sx - c.w / 2.f) / r.focal, (sy - c.h / 2.f) / r.focal, 1.f};
    float dir[3];
    for (int j = 0; j < 3; j++) dir[j] = r.rot[j] * dc[0] + r.rot[3 + j] * dc[1] + r.rot[6 + j] * dc[2];
    if (std::fabs(dir[1]) < 1e-6f) return false;
    float best = std::numeric_limits<float>::infinity();
    for (const Panel& p : r.panels) {
        const float t = (p.ymin - r.pos[1]) / dir[1];
        if (t <= 0 || t >= best) continue;
        const float x = r.pos[0] + dir[0] * t, z = r.pos[2] + dir[2] * t;
        if (!insideQuad(p, x, z)) continue;
        best = t;
        out[0] = x;
        out[1] = p.ymin;
        out[2] = z;
    }
    return best < std::numeric_limits<float>::infinity();
}

void drawPanels(Canvas& c, const Room3D& r) {
    for (const Panel& p : r.panels) {
        const bool floor = p.ymax - p.ymin < 50.f;
        const uint16_t col = floor ? 0x03E0 : 0x7C00;  // green floor, red obstacle
        for (float y : {p.ymin, p.ymax}) {
            if (floor && y == p.ymax) break;
            for (int i = 0; i < 4; i++) {
                const int j = (i + 1) & 3;
                const float a[3] = {p.x[i], y, p.z[i]}, b[3] = {p.x[j], y, p.z[j]};
                float ax, ay, bx, by;
                if (project(r, c, a, ax, ay) && project(r, c, b, bx, by))
                    drawLine(c, int(ax), int(ay), int(bx), int(by), col);
            }
        }
    }
}

namespace {
struct ScreenVert {
    float x, y, z, level;  // level: 0 bright .. 1 dark
};
}  // namespace

void drawModel(Canvas& c, const Room3D& r, const Model& m, const Bytes& textures, int frame, const Placement& at,
               int headFrame) {
    if (m.frames.empty() || r.shade.empty() || r.flat.empty()) return;
    const auto& verts = m.frames[size_t(frame) % m.frames.size()];
    const float cs = std::cos(at.yaw), sn = std::sin(at.yaw);
    // a fixed key light for now; the room lights are not interpreted yet
    float L[3] = {0.4f, 0.7f, -0.6f};
    const float ll = std::sqrt(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
    for (float& v : L) v /= ll;

    std::vector<ScreenVert> sv(verts.size());
    std::vector<uint8_t> ok(verts.size());
    for (size_t i = 0; i < verts.size(); i++) {
        const Vertex& v = verts[i];
        const float x = v.x / 16.f, y = v.y / 16.f, z = v.z / 16.f;
        const float w[3] = {cs * x + sn * z + at.pos[0], y + at.pos[1], -sn * x + cs * z + at.pos[2]};
        const float nx = v.nx / 16384.f, ny = v.ny / 16384.f, nz = v.nz / 16384.f;
        const float n[3] = {cs * nx + sn * nz, ny, -sn * nx + cs * nz};
        const float lum = std::max(0.f, n[0] * L[0] + n[1] * L[1] + n[2] * L[2]) * 0.75f + 0.25f;
        float cam[3];
        toCamera(r, w, cam);
        ok[i] = cam[2] > 1.f;
        if (!ok[i]) continue;
        sv[i] = {c.w / 2.f + r.focal * cam[0] / cam[2], c.h / 2.f + r.focal * cam[1] / cam[2], cam[2], 1.f - lum};
    }

    for (size_t fi = 0; fi < m.faces.size(); fi++) {
        const Face& f = m.faces[fi];
        if (f.a >= verts.size() || f.b >= verts.size() || f.c >= verts.size()) continue;
        if (!ok[f.a] || !ok[f.b] || !ok[f.c]) continue;
        const ScreenVert &A = sv[f.a], &B = sv[f.b], &C = sv[f.c];
        const float den = (B.y - C.y) * (A.x - C.x) + (C.x - B.x) * (A.y - C.y);
        if (std::fabs(den) < 1e-6f) continue;
        const int x0 = std::max(0, int(std::floor(std::min({A.x, B.x, C.x}))));
        const int x1 = std::min(c.w - 1, int(std::ceil(std::max({A.x, B.x, C.x}))));
        const int y0 = std::max(0, int(std::floor(std::min({A.y, B.y, C.y}))));
        const int y1 = std::min(c.h - 1, int(std::ceil(std::max({A.y, B.y, C.y}))));
        if (x0 > x1 || y0 > y1) continue;

        const TexInfo* tex = m.textured ? hommoTexture(f.mat) : nullptr;
        size_t texOff = 0;
        if (tex) {
            texOff = size_t(tex->offset) + (tex->mat == 1 ? size_t(headFrame % kHeadFrames) * tex->w * tex->h : 0);
            if (texOff + size_t(tex->w) * tex->h > textures.size()) tex = nullptr;
        }
        const auto& uv = m.uv.empty() ? std::array<float, 6>{} : m.uv[fi];
        const int mat = std::min<int>(f.mat, kFlatMats - 1);

        for (int y = y0; y <= y1; y++) {
            const float py = y + 0.5f;
            for (int x = x0; x <= x1; x++) {
                const float px = x + 0.5f;
                const float w0 = ((B.y - C.y) * (px - C.x) + (C.x - B.x) * (py - C.y)) / den;
                const float w1 = ((C.y - A.y) * (px - C.x) + (A.x - C.x) * (py - C.y)) / den;
                const float w2 = 1.f - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                const float z = w0 * A.z + w1 * B.z + w2 * C.z;
                const size_t pi = size_t(y) * c.w + x;
                if (z >= c.z[pi]) continue;
                const float lv = std::clamp(w0 * A.level + w1 * B.level + w2 * C.level, 0.f, 1.f);
                uint16_t col;
                if (tex) {
                    const float u = w0 * uv[0] + w1 * uv[2] + w2 * uv[4];
                    const float v = w0 * uv[1] + w1 * uv[3] + w2 * uv[5];
                    const int ui = ((int(u) % tex->w) + tex->w) % tex->w;
                    const int vi = std::clamp(int(v), 0, tex->h - 1);
                    const uint8_t idx = textures[texOff + size_t(vi) * tex->w + ui];
                    col = r.shade[size_t(idx) * kShadeLevels + int(lv * (kShadeLevels - 1))];
                } else {
                    col = r.flat[size_t(mat) * kFlatLevels + int(lv * (kFlatLevels - 1))];
                }
                c.px[pi] = col;
                c.z[pi] = z;
            }
        }
    }
}
