// Test bench for the x86 interpreter running the original AOT.EXE code.
//
//   aotvm GAME_DIR unpack        run the original FA57F00D decompressor on every entry
//                                of AOT0.TAF and compare with the native one
//   aotvm GAME_DIR init [FLAG]   load DATA, run the state initialisation 0x4A7F2 (or the function at FLAG)
//                                and print what it changes in the object table
//   aotvm GAME_DIR boot [SECONDS] [SAVE_DIR]
//                                start AOT.EXE from its entry point with the native DOS/DPMI host
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <array>
#include <map>
#include <vector>

#include "../src/archive.h"
#include "../src/fsutil.h"
#include "../src/unpack.h"
#include "../src/vm/cpu.h"
#include "../src/vm/dos.h"
#include "../src/vm/le.h"

namespace {

// DATA tables: (offset in the data object, size), in file order (AOT.EXE 0x1EC90)
const uint32_t kTables[14][2] = {
    {0x51B58, 0x3960}, {0x73B0C, 0x7C2E}, {0x50F78, 0x3D0},  {0x554B8, 0x1950}, {0x5AE64, 0x17C64},
    {0x7B785, 0x951},  {0x4D4B0, 0x1770}, {0x4EC20, 0x258},  {0x4CD30, 0x320},  {0x57748, 0x1AF4},
    {0x72AC8, 0x12C},  {0x4EE78, 0x1100}, {0x72F64, 0x32A},  {0x230AC, 0xF4},
};
const uint32_t kObjects = 0x73B0C, kObjRec = 0x22, kObjCount = 0x7C2E / 0x22;
const uint32_t kStack = 0x00F00000;

bool readFile(const std::string& path, Bytes& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fseek(f, 0, SEEK_END);
    out.resize(size_t(std::ftell(f)));
    std::fseek(f, 0, SEEK_SET);
    const bool ok = std::fread(out.data(), 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok;
}

struct Vm {
    Memory mem;
    LeImage img;
    Cpu cpu{mem};

    bool load(const std::string& root) {
        Bytes exe;
        std::string err;
        if (!readFile(findFileNoCase(root, "AOT.EX_"), exe)) {
            std::fprintf(stderr, "AOT.EX_ non trovato\n");
            return false;
        }
        if (!loadLE(exe, mem, img, err)) {
            std::fprintf(stderr, "LE: %s\n", err.c_str());
            return false;
        }
        std::printf("LE: codice %08X+%X, dati %08X+%X, %d rilocazioni\n", img.objects[0].base, img.objects[0].size,
                    img.objects[1].base, img.objects[1].size, img.fixups);
        cpu.r[ESP] = kStack;
        cpu.hook(img.code(0x4E968), [](Cpu&) {}, 4);  // __CHK stack probe
        return true;
    }
};

int testUnpack(Vm& vm, Resources& res, const std::string& root) {
    const TafArchive* a = res.archive("AOT0");
    int ok = 0, bad = 0;
    uint64_t steps = 0;
    for (const TafEntry& e : a->entries()) {
        Bytes raw, native;
        if (!a->read(e.name, native)) continue;  // unpacked by the native code
        // the packed bytes, read straight from the file
        FILE* f = std::fopen(findFileNoCase(root, "AOT0.TAF").c_str(), "rb");
        if (!f) return 1;
        raw.resize(e.size);
        std::fseek(f, long(e.offset), SEEK_SET);
        const size_t got = std::fread(raw.data(), 1, raw.size(), f);
        std::fclose(f);
        if (got != raw.size() || !isPacked(raw)) continue;
        const uint32_t outSize = rd32(&raw[4]);
        if (raw.size() - 8 >= outSize) continue;  // stored, nothing to decode
        const uint32_t src = 0x200000, dst = 0x600000;
        vm.mem.write(src, raw.data() + 8, uint32_t(raw.size() - 8));
        std::memset(vm.mem.ptr(dst, outSize + 64), 0, outSize + 64);
        vm.cpu.r[ESP] = kStack;
        const uint64_t s0 = vm.cpu.steps;
        vm.cpu.call(vm.img.code(0x1B5B0), src, uint32_t(raw.size() - 8), dst, 0);
        steps += vm.cpu.steps - s0;
        if (!vm.cpu.ok()) {
            std::printf("  %s: errore %s\n", e.name.c_str(), vm.cpu.error().c_str());
            return 1;
        }
        if (std::memcmp(vm.mem.ptr(dst, outSize), native.data(), outSize) == 0) {
            ok++;
        } else {
            bad++;
            std::printf("  %s: diverso\n", e.name.c_str());
        }
    }
    std::printf("decompressore originale: %d uguali, %d diversi, %llu istruzioni\n", ok, bad,
                (unsigned long long)steps);
    return bad ? 1 : 0;
}

int testInit(Vm& vm, Resources& res, int flag) {
    Bytes data;
    if (!res.get("AOTS", "DATAI", data) && !res.get("AOTS", "DATAE", data)) return 1;
    size_t pos = 0;
    for (const auto& t : kTables) {
        vm.mem.write(vm.img.data(t[0]), &data[pos], t[1]);
        pos += t[1];
    }
    Bytes before(kObjCount * kObjRec);
    vm.mem.read(vm.img.data(kObjects), before.data(), uint32_t(before.size()));
    const LeObject dobj = vm.img.objects[1];
    std::printf("indirizzo scritto dalla prima istruzione di init: %08X\n", vm.mem.r32(vm.img.code(0x4A80A) + 2));
    if (std::getenv("AOTVM_ZERO"))  // wipe the tables to see what init writes
        for (const auto& t : kTables) std::memset(vm.mem.ptr(vm.img.data(t[0]), t[1]), 0, t[1]);
    Bytes dataBefore(dobj.size);
    vm.mem.read(dobj.base, dataBefore.data(), dobj.size);
    vm.cpu.call(vm.img.code(flag ? uint32_t(flag) : 0x4A7F2u));
    if (!vm.cpu.ok()) {
        std::printf("errore: %s\n", vm.cpu.error().c_str());
        return 1;
    }
    Bytes after(before.size());
    vm.mem.read(vm.img.data(kObjects), after.data(), uint32_t(after.size()));
    int changed = 0;
    for (uint32_t i = 0; i < before.size(); i++) {
        if (before[i] == after[i]) continue;
        if (changed < 40)
            std::printf("  oggetto %3u +%02X: %02X -> %02X\n", i / kObjRec, i % kObjRec, before[i], after[i]);
        changed++;
    }
    {
        Bytes dataAfter(dobj.size);
        vm.mem.read(dobj.base, dataAfter.data(), dobj.size);
        uint32_t runStart = 0, n = 0, total = 0;
        for (uint32_t i = 0; i <= dobj.size; i++) {
            const bool diff = i < dobj.size && dataBefore[i] != dataAfter[i];
            if (diff && !n) runStart = i;
            if (diff) n++, total++;
            if (!diff && n) {
                std::printf("  dati +%05X: %u byte\n", runStart, n);
                n = 0;
            }
        }
        std::printf("  %u byte cambiati nei dati\n", total);
    }
    std::printf("init(%d): %llu istruzioni, %d byte cambiati nella tabella oggetti\n", flag,
                (unsigned long long)vm.cpu.steps, changed);
    return 0;
}

void saveBmp(const std::string& path, const uint16_t* px, int w, int h) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t row = uint32_t(w) * 3, size = 54 + row * h;
    uint8_t hdr[54] = {'B', 'M'};
    auto put32 = [&](int o, uint32_t v) { for (int i = 0; i < 4; i++) hdr[o + i] = uint8_t(v >> (8 * i)); };
    put32(2, size);
    put32(10, 54);
    put32(14, 40);
    put32(18, uint32_t(w));
    put32(22, uint32_t(h));
    hdr[26] = 1;
    hdr[28] = 24;
    std::fwrite(hdr, 1, 54, f);
    std::vector<uint8_t> line(row);
    for (int y = h - 1; y >= 0; y--) {
        for (int x = 0; x < w; x++) {
            const uint16_t p = px[y * w + x];
            const int r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
            line[x * 3] = uint8_t(b << 3 | b >> 2);
            line[x * 3 + 1] = uint8_t(g << 3 | g >> 2);
            line[x * 3 + 2] = uint8_t(r << 3 | r >> 2);
        }
        std::fwrite(line.data(), 1, row, f);
    }
    std::fclose(f);
}

void saveWav(const std::string& path, const std::vector<int16_t>& pcm) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    const uint32_t bytes = uint32_t(pcm.size() * 2), rate = Miles::kOutRate;
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f);
    u32(36 + bytes);
    std::fwrite("WAVEfmt ", 1, 8, f);
    u32(16);
    u16(1);
    u16(2);
    u32(rate);
    u32(rate * 4);
    u16(4);
    u16(16);
    std::fwrite("data", 1, 4, f);
    u32(bytes);
    std::fwrite(pcm.data(), 2, pcm.size(), f);
    std::fclose(f);
}

// Starts AOT.EXE from its entry point and runs it for `seconds` of emulated time.
int boot(Vm& vm, const std::string& root, double seconds, const std::string& saveDir) {
    DosHost dos(vm.cpu, vm.img, root, saveDir);
    dos.log = [](const std::string& s) { std::printf("  %s\n", s.c_str()); };
    dos.verbose = std::getenv("AOTVM_VERBOSE") != nullptr;
    dos.sound = std::getenv("AOTVM_NOSOUND") == nullptr;
    if (const char* l = std::getenv("AOTVM_LANG")) dos.language = l[0];
    dos.movieSubtitles = std::getenv("AOTVM_SUBTITLES") != nullptr;
    // AOTVM_WAV=file.wav: everything the game played
    const char* wavPath = std::getenv("AOTVM_WAV");
    std::vector<int16_t> audio;
    dos.boot();
    // recent instructions, printed on failure
    std::vector<uint32_t> ring(64);
    size_t ringPos = 0;
    // AOTVM_WATCH="19FF0,1A040": how many times these code addresses run
    std::map<uint32_t, uint64_t> watch;
    if (const char* w = std::getenv("AOTVM_WATCH"))
        for (const char* p = w; *p;) {
            watch[vm.img.code(uint32_t(std::strtoul(p, nullptr, 16)))] = 0;
            while (*p && *p != ',') p++;
            if (*p) p++;
        }
    vm.cpu.trace = [&](Cpu& c) {
        ring[ringPos++ % ring.size()] = c.eip;
        if (!watch.empty()) {
            auto it = watch.find(c.eip);
            if (it != watch.end()) it->second++;
        }
    };

    // AOTVM_KEYS="3:01,3.1:81": scancodes (hex, set 1) to press at given seconds
    std::vector<std::pair<double, int>> keys;
    if (const char* k = std::getenv("AOTVM_KEYS")) {
        std::string s = k;
        size_t pos = 0;
        while (pos < s.size()) {
            const size_t comma = s.find(',', pos);
            const std::string item = s.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
            const size_t colon = item.find(':');
            if (colon != std::string::npos)
                keys.push_back({std::atof(item.substr(0, colon).c_str()), int(std::strtol(item.substr(colon + 1).c_str(), nullptr, 16))});
            pos = comma == std::string::npos ? s.size() : comma + 1;
        }
    }
    // AOTVM_SHOTS="5,10": extra screenshots at these seconds
    std::vector<double> shots;
    if (const char* k = std::getenv("AOTVM_SHOTS")) {
        for (const char* p = k; *p;) {
            shots.push_back(std::atof(p));
            while (*p && *p != ',') p++;
            if (*p) p++;
        }
    }
    // AOTVM_MOUSE="8:320:300:1,8.2:320:300:0": seconds:x:y:buttons
    std::vector<std::array<double, 4>> mouse;
    if (const char* k = std::getenv("AOTVM_MOUSE")) {
        std::array<double, 4> ev{};
        int n = 0;
        for (const char* p = k;;) {
            ev[n++] = std::atof(p);
            while (*p && *p != ':' && *p != ',') p++;
            if (n == 4) {
                mouse.push_back(ev);
                n = 0;
            }
            if (!*p) break;
            p++;
        }
    }
    size_t nextKey = 0, nextShot = 0, nextMouse = 0;

    const double instrPerMs = 20000;  // a fast Pentium
    double clock = 0;
    // AOTVM_LOAD=file: start from a save state; AOTVM_SAVE="seconds:file": write one
    if (const char* l = std::getenv("AOTVM_LOAD")) {
        std::vector<uint8_t> st;
        if (FILE* f = std::fopen(l, "rb")) {
            std::fseek(f, 0, SEEK_END);
            st.resize(size_t(std::ftell(f)));
            std::fseek(f, 0, SEEK_SET);
            st.resize(std::fread(st.data(), 1, st.size(), f));
            std::fclose(f);
        }
        std::string err;
        if (!dos.loadState(st, err)) {
            std::printf("stato %s: %s\n", l, err.c_str());
            return 1;
        }
        clock = dos.emulatedMs();
        std::printf("  stato caricato da %s (%.1f s)\n", l, clock / 1000);
        while (nextKey < keys.size() && keys[nextKey].first * 1000 <= clock) nextKey++;
        while (nextMouse < mouse.size() && mouse[nextMouse][0] * 1000 <= clock) nextMouse++;
        while (nextShot < shots.size() && shots[nextShot] * 1000 <= clock) nextShot++;
    }
    double saveAt = -1;
    std::string savePath;
    if (const char* sv = std::getenv("AOTVM_SAVE")) {
        saveAt = std::atof(sv);
        if (const char* c = std::strchr(sv, ':')) savePath = c + 1;
    }
    uint64_t next = vm.cpu.steps + 2000;
    while (vm.cpu.ok() && clock < seconds * 1000) {
        vm.cpu.step();
        if (vm.cpu.steps >= next) {
            next += 2000;
            clock += 2000 / instrPerMs;
            dos.advance(2000 / instrPerMs);
            if (wavPath) dos.takeAudio(audio);
            while (nextKey < keys.size() && keys[nextKey].first * 1000 <= clock) dos.keyEvent(uint8_t(keys[nextKey++].second));
            while (nextMouse < mouse.size() && mouse[nextMouse][0] * 1000 <= clock) {
                const auto& m = mouse[nextMouse++];
                dos.mouseEvent(int(m[1]), int(m[2]), int(m[3]));
            }
            if (saveAt >= 0 && saveAt * 1000 <= clock) {
                std::vector<uint8_t> st;
                dos.saveState(st);
                if (FILE* f = std::fopen(savePath.c_str(), "wb")) {
                    std::fwrite(st.data(), 1, st.size(), f);
                    std::fclose(f);
                }
                std::printf("  [%.1f s] stato -> %s (%zu KB)\n", clock / 1000, savePath.c_str(), st.size() / 1024);
                saveAt = -1;
            }
            if (nextShot < shots.size() && shots[nextShot] * 1000 <= clock && dos.graphics()) {
                char nm[32];
                std::snprintf(nm, sizeof nm, "aotvm-%.1fs.bmp", shots[nextShot]);
                const std::string name = nm;
                saveBmp(name, dos.screen(), dos.screenW(), dos.screenH());
                std::printf("  [%.1f s] schermo -> %s\n", clock / 1000, name.c_str());
                nextShot++;
            }
        }
    }
    for (const auto& [a, n] : watch) std::printf("  %X: %llu volte\n", vm.img.link(a), (unsigned long long)n);
    if (wavPath) {
        saveWav(wavPath, audio);
        std::printf("audio: %.1f s in %s\n", audio.size() / 2.0 / Miles::kOutRate, wavPath);
    }
    std::printf("tempo emulato %.2f s, %llu istruzioni\n", clock / 1000, (unsigned long long)vm.cpu.steps);
    {
        // where the code is now: the most recent instruction addresses
        std::map<uint32_t, int> hist;
        for (uint32_t a : ring) hist[vm.img.link(a)]++;
        std::printf("indirizzi recenti:");
        for (const auto& [a, n] : hist) std::printf(" %X", a);
        std::printf("\n");
    }
    if (!vm.cpu.ok()) {
        std::printf("arresto: %s (codice %08X)\n", vm.cpu.error().c_str(), vm.img.link(vm.cpu.eip));
        std::printf("ultime istruzioni:");
        for (size_t i = 0; i < 16; i++) std::printf(" %X", vm.img.link(ring[(ringPos + ring.size() - 16 + i) % ring.size()]));
        std::printf("\nindirizzi di ritorno sullo stack:");
        const LeObject& code = vm.img.objects[0];
        int shown = 0;
        for (uint32_t sp = vm.cpu.r[ESP]; shown < 12 && sp < vm.cpu.r[ESP] + 0x400; sp += 4) {
            const uint32_t v = vm.mem.r32(sp);
            if (v >= code.base && v < code.base + code.size) {
                std::printf(" %X", vm.img.link(v));
                shown++;
            }
        }
        std::printf("\n");
        vm.mem.clearFault();
    }
    if (dos.graphics()) {
        saveBmp("aotvm-screen.bmp", dos.screen(), dos.screenW(), dos.screenH());
        std::printf("schermo salvato in aotvm-screen.bmp\n");
    }
    return dos.exited() ? dos.exitCode() : (vm.cpu.ok() ? 0 : 1);
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 3) {
        std::fprintf(stderr, "uso: aotvm GAME_DIR unpack|init [FLAG]\n");
        return 2;
    }
    const std::string root = argv[1], cmd = argv[2];
    Resources res;
    std::string err;
    if (!res.open(root, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }
    Vm vm;
    if (!vm.load(root)) return 1;
    if (cmd == "unpack") return testUnpack(vm, res, root);
    if (cmd == "init") return testInit(vm, res, argc > 3 ? std::atoi(argv[3]) : 0);
    if (cmd == "boot") return boot(vm, root, argc > 3 ? std::atof(argv[3]) : 20.0, argc > 4 ? argv[4] : "aotvm-save");
    std::fprintf(stderr, "comando sconosciuto\n");
    return 2;
}
