// Test bench for the x86 interpreter running the original AOT.EXE code.
//
//   aotvm GAME_DIR unpack        run the original FA57F00D decompressor on every entry
//                                of AOT0.TAF and compare with the native one
//   aotvm GAME_DIR init [FLAG]   load DATA, run the state initialisation 0x4A7F2 (or the function at FLAG)
//                                and print what it changes in the object table
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../src/archive.h"
#include "../src/unpack.h"
#include "../src/vm/cpu.h"
#include "../src/vm/le.h"

namespace {

// DATA tables: (offset in the data object, size), in file order (AOT.EXE 0x1EC90)
const uint32_t kTables[14][2] = {
    {0x51B58, 0x3960}, {0x73B0C, 0x7C2E}, {0x50F78, 0x3D0},  {0x554B8, 0x1950}, {0x5AE64, 0x17C64},
    {0x7B785, 0x951},  {0x4D4B0, 0x1770}, {0x4EC20, 0x258},  {0x4CD30, 0x320},  {0x57748, 0x1AF4},
    {0x72AC8, 0x12C},  {0x4EE78, 0x1100}, {0x72F64, 0x32A},  {0x230AC, 0xF4},
};
const uint32_t kObjects = 0x73B0C, kObjRec = 0x22, kObjCount = 0x7C2E / 0x22;
const uint32_t kStack = 0x1F00000;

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
        if (!readFile(root + "/AOT.EX_", exe)) {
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
        cpu.hook(0x4E968, [](Cpu&) {}, 4);  // __CHK stack probe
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
        FILE* f = std::fopen((root + "/AOT0.TAF").c_str(), "rb");
        if (!f) return 1;
        raw.resize(e.size);
        std::fseek(f, long(e.offset), SEEK_SET);
        const size_t got = std::fread(raw.data(), 1, raw.size(), f);
        std::fclose(f);
        if (got != raw.size() || !isPacked(raw)) continue;
        const uint32_t outSize = rd32(&raw[4]);
        if (raw.size() - 8 >= outSize) continue;  // stored, nothing to decode
        const uint32_t src = 0x400000, dst = 0x1000000;
        vm.mem.write(src, raw.data() + 8, uint32_t(raw.size() - 8));
        std::memset(vm.mem.ptr(dst, outSize + 64), 0, outSize + 64);
        vm.cpu.r[ESP] = kStack;
        const uint64_t s0 = vm.cpu.steps;
        vm.cpu.call(0x1B5B0, src, uint32_t(raw.size() - 8), dst, 0);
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
    std::printf("indirizzo scritto dalla prima istruzione di init: %08X\n", vm.mem.r32(0x4A80A + 2));
    if (std::getenv("AOTVM_ZERO"))  // wipe the tables to see what init writes
        for (const auto& t : kTables) std::memset(vm.mem.ptr(vm.img.data(t[0]), t[1]), 0, t[1]);
    Bytes dataBefore(dobj.size);
    vm.mem.read(dobj.base, dataBefore.data(), dobj.size);
    vm.cpu.call(flag ? uint32_t(flag) : 0x4A7F2u);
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
    std::fprintf(stderr, "comando sconosciuto\n");
    return 2;
}
