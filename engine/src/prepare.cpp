// aotplay --prepare: the setup step for launchers (see prepare.h). The CD image is read like
// cdimage.py does: the data track is found by its ISO 9660 volume descriptor, whatever the
// container around it (2048-byte sectors in ISO and NRG, raw 2352-byte ones in BIN and MDF), and
// the Joliet tree is preferred when there is one.
#include "prepare.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// written last, so a copy that was cut short never looks finished; "done" in recomplauncher.json
const char* const kMarker = "arcadeltempo-copy.txt";
const char* const kMarkerVersion = "arcadeltempo copy 1";

void say(const std::string& line) {
    std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

void progress(double f, const std::string& text) {
    std::printf("progress %.2f %s\n", std::clamp(f, 0.0, 1.0), text.c_str());
    std::fflush(stdout);
}

// the player picked something that is not Ark of Time: the launcher asks for it again
int wrongInput(const std::string& why) {
    say("wrong-input game " + why);
    return 1;
}

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string readText(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::ostringstream s;
    s << f.rdbuf();
    return s.str();
}

// a file in dir, whatever the case of its name; empty when it is not there
fs::path findNoCase(const fs::path& dir, const std::string& name) {
    std::error_code ec;
    if (fs::is_regular_file(dir / fs::u8path(name), ec)) return dir / fs::u8path(name);
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && upper(e.path().filename().u8string()) == upper(name)) return e.path();
    return {};
}

bool hasGame(const fs::path& dir) { return !findNoCase(dir, "AOT.EX_").empty(); }

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

// Progress lines for the copy, between 0.05 and 0.98, one at most every 1%.
struct Progress {
    uint64_t total = 1, done = 0;
    double last = -1;
    void add(uint64_t n, const std::string& name) {
        done += n;
        const double f = 0.05 + 0.93 * double(done) / double(std::max<uint64_t>(total, 1));
        if (f - last >= 0.01) {
            last = f;
            progress(f, "Copying " + name);
        }
    }
};

// ---------------------------------------------------------------- CD images

const uint8_t kMagic[7] = {1, 'C', 'D', '0', '0', '1', 1};  // primary volume descriptor

struct Image {
    std::ifstream f;
    uint64_t size = 0, start = 0;
    uint32_t sector = 2048, skip = 0;  // sector size, user data offset in it

    bool readAt(uint64_t pos, uint8_t* out, size_t n) {
        f.clear();
        f.seekg(std::streamoff(pos));
        f.read(reinterpret_cast<char*>(out), std::streamsize(n));
        return size_t(f.gcount()) == n;
    }

    bool isPvd(uint64_t st, uint32_t sec, uint32_t sk) {
        uint8_t d[2048];
        if (!readAt(st + 16ull * sec + sk, d, sizeof d)) return false;
        // logical block size 2048, both byte orders
        if (std::memcmp(d, kMagic, 7) != 0 || d[128] != 0 || d[129] != 8 || d[130] != 8 || d[131] != 0) return false;
        // the next sector holds another descriptor (at least the terminator): with the wrong
        // sector size this lands in the middle of a sector
        uint8_t n[6];
        return readAt(st + 17ull * sec + sk, n, sizeof n) && std::memcmp(n + 1, "CD001", 5) == 0;
    }

    bool open(const fs::path& p) {
        f.open(p, std::ios::binary);
        std::error_code ec;
        size = fs::file_size(p, ec);
        if (!f || ec) return false;
        // the descriptor is near the start of every format seen (NRG: 300 KB in; BIN: 16 sectors)
        std::vector<uint8_t> head(size_t(std::min<uint64_t>(size, 8u << 20)));
        if (!readAt(0, head.data(), head.size())) return false;
        static const uint32_t layouts[][2] = {{2048, 0}, {2352, 16}, {2352, 24}, {2336, 8}};
        for (auto it = head.begin();; ++it) {
            it = std::search(it, head.end(), kMagic, kMagic + 7);
            if (it == head.end()) return false;
            const uint64_t pos = uint64_t(it - head.begin());
            for (const auto& l : layouts) {
                const uint64_t back = 16ull * l[0] + l[1];
                if (pos >= back && isPvd(pos - back, l[0], l[1])) {
                    start = pos - back;
                    sector = l[0];
                    skip = l[1];
                    return true;
                }
            }
        }
    }

    // len bytes of user data from logical block lba on
    bool read(uint32_t lba, uint64_t len, std::vector<uint8_t>& out) {
        out.resize(size_t(len));
        if (sector == 2048) return readAt(start + uint64_t(lba) * 2048, out.data(), out.size());
        for (uint64_t done = 0; done < len; lba++) {
            const size_t n = size_t(std::min<uint64_t>(2048, len - done));
            if (!readAt(start + uint64_t(lba) * sector + skip, out.data() + done, n)) return false;
            done += n;
        }
        return true;
    }
};

struct Entry {
    std::string path;  // UTF-8, "/" between folders
    uint32_t lba = 0;
    uint64_t size = 0;
    bool dir = false;
};

// Latin-1 (ISO 9660) or UTF-16BE (Joliet) to UTF-8, without the ";1" version and trailing dots
std::string decodeName(const uint8_t* raw, size_t n, bool joliet) {
    std::string out;
    auto put = [&](uint32_t c) {
        if (c >= 0xD800 && c <= 0xDFFF) c = '_';
        if (c < 0x80) out += char(c);
        else if (c < 0x800) {
            out += char(0xC0 | (c >> 6));
            out += char(0x80 | (c & 0x3F));
        } else {
            out += char(0xE0 | (c >> 12));
            out += char(0x80 | ((c >> 6) & 0x3F));
            out += char(0x80 | (c & 0x3F));
        }
    };
    if (joliet)
        for (size_t i = 0; i + 1 < n; i += 2) put(uint32_t(raw[i]) << 8 | raw[i + 1]);
    else
        for (size_t i = 0; i < n; i++) put(raw[i]);
    const size_t semi = out.find(';');
    if (semi != std::string::npos) out.resize(semi);
    while (!out.empty() && out.back() == '.') out.pop_back();
    return out;
}

// a name that stays inside the destination folder
bool safeName(const std::string& n) {
    if (n.empty() || n == "." || n == "..") return false;
    for (const char c : n)
        if (c == '/' || c == '\\' || c == ':' || static_cast<unsigned char>(c) < 0x20) return false;
    return true;
}

// the root directory: the Joliet tree when there is one, as it keeps the names with upper and
// lower case and longer than 8.3
bool rootDir(Image& img, uint32_t& lba, uint32_t& len, bool& joliet) {
    bool found = false;
    std::vector<uint8_t> d;
    for (uint32_t n = 16; n < 64; n++) {
        if (!img.read(n, 2048, d) || std::memcmp(&d[1], "CD001", 5) != 0 || d[0] == 255) break;
        const bool j = d[0] == 2 && d[88] == '%' && d[89] == '/' && (d[90] == '@' || d[90] == 'C' || d[90] == 'E');
        if ((d[0] == 1 && !found) || j) {
            lba = le32(&d[156 + 2]);
            len = le32(&d[156 + 10]);
            joliet = j;
            found = true;
        }
    }
    return found;
}

bool walk(Image& img, uint32_t lba, uint32_t len, bool joliet, const std::string& prefix, int depth, std::vector<Entry>& out) {
    if (depth > 16 || len > (16u << 20)) return false;
    std::vector<uint8_t> data;
    if (!img.read(lba, len, data)) return false;
    size_t i = 0;
    while (i < data.size()) {
        const uint8_t n = data[i];
        if (n == 0) {  // records never cross a sector: go to the next one
            i = (i / 2048 + 1) * 2048;
            continue;
        }
        if (n < 34 || i + n > data.size()) return false;
        const uint8_t* r = &data[i];
        i += n;
        const uint8_t nameLen = r[32];
        if (33u + nameLen > n) return false;
        if (nameLen == 1 && (r[33] == 0 || r[33] == 1)) continue;  // . and ..
        const std::string name = decodeName(r + 33, nameLen, joliet);
        if (!safeName(name)) continue;
        Entry e{prefix + name, le32(r + 2), le32(r + 10), (r[25] & 2) != 0};
        out.push_back(e);
        if (e.dir && !walk(img, e.lba, uint32_t(e.size), joliet, e.path + "/", depth + 1, out)) return false;
    }
    return true;
}

// the data track a .cue sheet names first (its first FILE line)
fs::path cueTrack(const fs::path& cue) {
    std::ifstream f(cue);
    std::string line;
    while (std::getline(f, line)) {
        const size_t p = line.find_first_not_of(" \t");
        if (p == std::string::npos || upper(line.substr(p, 5)) != "FILE ") continue;
        const std::string rest = line.substr(p + 5);
        std::string name;
        const size_t q1 = rest.find('"');
        if (q1 != std::string::npos) {
            const size_t q2 = rest.find('"', q1 + 1);
            if (q2 != std::string::npos) name = rest.substr(q1 + 1, q2 - q1 - 1);
        } else {
            std::istringstream(rest) >> name;
        }
        if (name.empty()) continue;
        const fs::path found = findNoCase(cue.parent_path(), fs::u8path(name).filename().u8string());
        return found.empty() ? cue.parent_path() / fs::u8path(name) : found;
    }
    return {};
}

// ---------------------------------------------------------------- the copy

// empties the destination: what an earlier run (cut short, or from another copy) left goes
bool resetDest(const fs::path& dest) {
    std::error_code ec;
    fs::remove_all(dest, ec);
    fs::create_directories(dest, ec);
    if (ec) say("Couldn't make the folder " + dest.u8string() + ": " + ec.message());
    return !ec;
}

int writeFailed(const fs::path& p) {
    say("Couldn't write " + p.u8string() + ". Is the drive full?");
    return 1;
}

int finish(const fs::path& dest, const std::string& stamp) {
    if (!hasGame(dest)) {
        say("The copy in " + dest.u8string() + " has no AOT.EX_.");
        return 1;
    }
    std::ofstream m(dest / kMarker, std::ios::binary | std::ios::trunc);
    m << stamp;
    m.close();
    if (m.fail()) return writeFailed(dest / kMarker);
    progress(1, "Ready");
    return 0;
}

int fromImage(const fs::path& file, const fs::path& dest, const std::string& stamp) {
    fs::path image = file;
    if (upper(file.extension().u8string()) == ".CUE") {
        image = cueTrack(file);
        std::error_code ec;
        if (image.empty() || !fs::is_regular_file(image, ec))
            return wrongInput("The .bin file that .cue names isn't beside it. Keep them in the same folder.");
    }
    Image img;
    if (!img.open(image))
        return wrongInput("That file isn't a CD image this can read (ISO, BIN/CUE, NRG, MDF or IMG). "
                          "A compressed one (CHD, 7z, ZIP) has to be unpacked first.");
    uint32_t lba = 0, len = 0;
    bool joliet = false;
    std::vector<Entry> entries;
    if (!rootDir(img, lba, len, joliet) || !walk(img, lba, len, joliet, "", 0, entries))
        return wrongInput("That CD image can't be read: it may be incomplete or damaged.");
    const bool ark = std::any_of(entries.begin(), entries.end(), [](const Entry& e) {
        return !e.dir && e.path.find('/') == std::string::npos && upper(e.path) == "AOT.EX_";
    });
    if (!ark) return wrongInput("That CD image isn't Ark of Time: it has no AOT.EX_. It needs the complete DOS version of the CD.");

    progress(0.05, "Copying the game files from your CD image");
    if (!resetDest(dest)) return 1;
    Progress pr;
    pr.total = 0;
    for (const Entry& e : entries) pr.total += e.dir ? 0 : e.size;
    std::vector<uint8_t> buf;
    for (const Entry& e : entries) {
        const fs::path to = dest / fs::u8path(e.path);
        std::error_code ec;
        if (e.dir) {
            fs::create_directories(to, ec);
            continue;
        }
        fs::create_directories(to.parent_path(), ec);
        std::ofstream o(to, std::ios::binary | std::ios::trunc);
        if (!o) return writeFailed(to);
        for (uint64_t at = 0; at < e.size;) {
            const uint64_t n = std::min<uint64_t>(e.size - at, 2048 * 512);
            if (!img.read(e.lba + uint32_t(at / 2048), n, buf))
                return wrongInput("That CD image ends too early (" + e.path + " is cut off): it may be incomplete.");
            o.write(reinterpret_cast<const char*>(buf.data()), std::streamsize(n));
            if (!o) return writeFailed(to);
            at += n;
            pr.add(n, e.path);
        }
        o.close();
        if (o.fail()) return writeFailed(to);
    }
    return finish(dest, stamp);
}

int fromFolder(const fs::path& src, const fs::path& dest, const std::string& stamp) {
    if (!hasGame(src))
        return wrongInput("That folder has no AOT.EX_. Pick the folder with all the files of the Ark of Time CD, or its disc image.");
    std::error_code ec;
    struct File {
        fs::path from, rel;
        uint64_t size;
    };
    std::vector<File> files;
    Progress pr;
    pr.total = 0;
    for (auto it = fs::recursive_directory_iterator(src, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code same;
        if (it->is_directory(ec) && fs::equivalent(it->path(), dest, same)) {  // the destination inside the copy
            it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(ec)) continue;
        const uint64_t size = it->file_size(ec);
        files.push_back({it->path(), fs::relative(it->path(), src, ec), size});
        pr.total += size;
    }
    if (ec) {
        say("Couldn't read the folder " + src.u8string() + ": " + ec.message());
        return 1;
    }

    progress(0.05, "Copying the game files from your folder");
    if (!resetDest(dest)) return 1;
    std::vector<char> buf(1 << 20);
    for (const File& f : files) {
        const fs::path to = dest / f.rel;
        fs::create_directories(to.parent_path(), ec);
        std::ifstream in(f.from, std::ios::binary);
        std::ofstream o(to, std::ios::binary | std::ios::trunc);
        if (!in) {
            say("Couldn't read " + f.from.u8string() + ".");
            return 1;
        }
        if (!o) return writeFailed(to);
        while (in) {
            in.read(buf.data(), std::streamsize(buf.size()));
            const std::streamsize n = in.gcount();
            if (n <= 0) break;
            o.write(buf.data(), n);
            if (!o) return writeFailed(to);
            pr.add(uint64_t(n), f.rel.generic_u8string());
        }
        o.close();
        if (o.fail()) return writeFailed(to);
    }
    return finish(dest, stamp);
}

}  // namespace

int runPrepare(int argc, char** argv) {
    std::string game, out;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a.rfind("--game=", 0) == 0) game = a.substr(7);
        else if (a == "--game" && i + 1 < argc) game = argv[++i];
        else if (a.rfind("--out=", 0) == 0) out = a.substr(6);
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
    }
    if (out.empty()) {
        say("usage: aotplay --prepare --game=COPY --out FOLDER");
        return 2;
    }
    const fs::path dest = fs::u8path(out);
    const fs::path marker = dest / kMarker;
    progress(0, "Checking your copy of Ark of Time");

    // no copy given (the launcher builds again after an update): what is there is enough
    if (game.empty()) {
        if (readText(marker).rfind(kMarkerVersion, 0) == 0 && hasGame(dest)) {
            progress(1, "Already built");
            return 0;
        }
        say("There is no finished copy of the game files in " + out + ". Pick your Ark of Time CD image or folder again.");
        return 1;
    }

    std::error_code ec;
    fs::path src = fs::absolute(fs::u8path(game), ec);
    if (ec) src = fs::u8path(game);
    const bool isFile = fs::is_regular_file(src, ec);
    std::string stamp = std::string(kMarkerVersion) + "\nsource=" + src.u8string() + "\n";
    if (isFile) stamp += "size=" + std::to_string(fs::file_size(src, ec)) + "\n";
    if (readText(marker) == stamp && hasGame(dest)) {
        progress(1, "Already built");
        return 0;
    }
    if (fs::exists(dest, ec) && fs::equivalent(src, dest, ec)) {  // the copy is the destination itself
        if (!hasGame(dest)) return wrongInput("That folder has no AOT.EX_.");
        return finish(dest, stamp);
    }
    if (isFile) return fromImage(src, dest, stamp);
    if (fs::is_directory(src, ec)) return fromFolder(src, dest, stamp);
    return wrongInput("That file or folder isn't there any more. Pick your copy of the game again.");
}
