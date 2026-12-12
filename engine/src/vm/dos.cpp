#include "dos.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdarg>
#include <ctime>
#include <filesystem>

namespace fs = std::filesystem;

namespace {
// low memory layout (the game itself is loaded at 16 MB)
const uint32_t kPSP = 0x10000, kEnv = 0x11000, kStub = 0x12000, kModeList = 0x12100;
const uint32_t kCallbackRet = kStub + 0x10;  // pop es; pop ds; popad; iret
const uint32_t kDosStart = 0x20000, kDosEnd = 0x9F000;
const uint32_t kWindow = 0xA0000, kWindowSize = 0x10000;
const uint32_t kHeapStart = 0x01100000;
const uint16_t kSelCode = 0x20, kSelData = 0x28, kSelPSP = 0x40, kSelEnv = 0x48;
const uint32_t kVramSize = 2u << 20;

std::string upper(std::string s) {
    for (char& c : s) c = char(std::toupper(uint8_t(c)));
    return s;
}

// '*' and '?' DOS wildcard match (case-insensitive)
bool wildMatch(const std::string& pat, const std::string& name) {
    std::string p = upper(pat), n = upper(name);
    if (p == "*.*") return true;
    size_t pi = 0, ni = 0, star = std::string::npos, mark = 0;
    while (ni < n.size()) {
        if (pi < p.size() && (p[pi] == '?' || p[pi] == n[ni])) {
            pi++;
            ni++;
        } else if (pi < p.size() && p[pi] == '*') {
            star = pi++;
            mark = ni;
        } else if (star != std::string::npos) {
            pi = star + 1;
            ni = ++mark;
        } else {
            return false;
        }
    }
    while (pi < p.size() && p[pi] == '*') pi++;
    return pi == p.size();
}
}  // namespace

DosHost::DosHost(Cpu& cpu, const LeImage& img, std::string gameDir, std::string saveDir)
    : cpu_(cpu), mem_(cpu.mem), img_(img), gameDir_(std::move(gameDir)), saveDir_(std::move(saveDir)),
      dosTop_(kDosStart), vram_(kVramSize, 0), screen_(640 * 480, 0) {
    cpu_.onInt = [this](Cpu&, int n) { return onInt(n); };
    cpu_.onIO = [this](Cpu&, uint16_t port, int size, bool write, uint32_t v) { return onIO(port, size, write, v); };
}

void DosHost::note(const char* fmt, ...) {
    if (!log) return;
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    log(buf);
}

void DosHost::boot(const std::string& tail) {
    cpu_.setSelector(kSelPSP, kPSP);
    cpu_.setSelector(kSelEnv, kEnv);

    std::memset(mem_.ptr(kPSP, 256), 0, 256);
    mem_.w16(kPSP, 0x20CD);
    mem_.w16(kPSP + 0x2C, kSelEnv);
    const std::string t = tail.substr(0, 126);
    mem_.w8(kPSP + 0x80, uint8_t(t.size()));
    mem_.write(kPSP + 0x81, t.data(), uint32_t(t.size()));
    mem_.w8(kPSP + 0x81 + uint32_t(t.size()), '\r');

    const char env[] = "PATH=C:\\\0COMSPEC=C:\\COMMAND.COM\0\0\1\0C:\\AOT\\AOT.EXE\0";
    mem_.write(kEnv, env, sizeof env);

    mem_.w8(kStub, 0xCF);  // iret: default target of every interrupt vector
    const uint8_t ret[] = {0x07, 0x1F, 0x61, 0xCF};
    mem_.write(kCallbackRet, ret, sizeof ret);
    const uint16_t modes[] = {0x110, 0x111, 0xFFFF};
    mem_.write(kModeList, modes, sizeof modes);

    for (int i = 0; i < 4; i++) cpu_.r[i] = 0;
    cpu_.eip = img_.eip;
    cpu_.r[ESP] = img_.esp;
    cpu_.setSreg(Cpu::CS_, kSelCode);
    cpu_.setSreg(Cpu::DS_, kSelData);
    cpu_.setSreg(Cpu::SS_, kSelData);
    cpu_.setSreg(Cpu::ES_, kSelPSP);
    cpu_.setSreg(Cpu::FS_, 0);
    cpu_.setSreg(Cpu::GS_, 0);
    fs::create_directories(saveDir_);
    writeIni();
    {  // identifies the executable in save states (FNV-1a of the code object)
        uint32_t h = 2166136261u;
        const LeObject& code = img_.objects[0];
        for (uint32_t i = 0; i < code.size; i++) h = (h ^ mem_.r8(code.base + i)) * 16777619u;
        imageHash_ = h;
    }
    if (movieSubtitles) {
        // movie player 0x1D2A0: "xor eax,eax; mov al,[sound flag]; mov [ebp-1Ch],eax" sets the
        // subtitles off when there is sound. Without the load (5 NOPs) they start on.
        const uint32_t at = img_.code(0x1D2BC);
        if (mem_.r8(at) == 0xA0 && mem_.r8(at - 2) == 0x31 && mem_.r8(at + 5) == 0x89)
            for (uint32_t i = 0; i < 5; i++) mem_.w8(at + i, 0x90);
        else
            note("sottotitoli dei filmati: codice diverso dal previsto, non modificato");
    }
    if (sound) {
        miles_ = std::make_unique<Miles>(cpu_, img_);
        if (verbose) miles_->log = [this](const char* m) { note("%s", m); };
    }
}

// AOT.INI (read at 0x10137): six u16 settings copied to data +0x20..+0x2A
// (detail, sound, music, two volumes 0..100, ?), then the CD-ROM drive letter.
void DosHost::writeIni() {
    const fs::path path = fs::path(saveDir_) / "AOT.INI";
    std::error_code ec;
    if (sound) {  // the game turns sound on only when it can open DIG.INI (contents unused: hooked)
        const fs::path dig = fs::path(saveDir_) / "DIG.INI";
        if (!fs::exists(dig, ec))
            if (FILE* f = std::fopen(dig.string().c_str(), "wb")) {
                std::fputs("; Miles Sound System: emulated by the engine\n", f);
                std::fclose(f);
            }
    }
    // AOT.INI: six u16 settings, the CD-ROM drive letter, then the language index
    // (read only when the game starts, see languageIndex)
    std::vector<uint8_t> ini;
    if (FILE* f = std::fopen(path.string().c_str(), "rb")) {
        uint8_t b[64];
        ini.assign(b, b + std::fread(b, 1, sizeof b, f));
        std::fclose(f);
    }
    if (ini.size() < 13) {
        // the defaults the original installer writes (checked in DOSBox): the sixth is 0
        const uint16_t settings[6] = {1, 1, 1, 100, 100, 0};
        ini.assign(reinterpret_cast<const uint8_t*>(settings), reinterpret_cast<const uint8_t*>(settings) + 12);
        ini.push_back('C');
    }
    const int lang = languageIndex(language);
    if (ini.size() < 14) ini.push_back(uint8_t(lang > 0 ? lang : 2));
    else if (lang > 0) ini[13] = uint8_t(lang);
    if (FILE* f = std::fopen(path.string().c_str(), "wb")) {
        std::fwrite(ini.data(), 1, ini.size(), f);
        std::fclose(f);
    }
}

// Language letters of the DATAx/SENTSx files -> the index stored in AOT.INI
// (table "EJESIGFE" at data +0x1018B; 1..6 also select the game's message tables).
int DosHost::languageIndex(char letter) {
    switch (std::toupper(uint8_t(letter))) {
        case 'J': return 1;
        case 'E': return 2;
        case 'S': return 3;
        case 'I': return 4;
        case 'G': case 'D': return 5;
        case 'F': return 6;
        default: return 0;
    }
}

// ---------------------------------------------------------------- memory

uint32_t DosHost::heapAlloc(uint32_t size) {
    size = (size + 0xFFF) & ~0xFFFu;
    uint32_t at = kHeapStart;
    for (const auto& [a, s] : heap_) {
        if (a >= at + size) break;
        at = std::max(at, (a + s + 0xFFF) & ~0xFFFu);
    }
    if (uint64_t(at) + size > mem_.size()) return 0;
    heap_[at] = size;
    std::memset(mem_.ptr(at, size), 0, size);
    return at;
}

bool DosHost::heapFree(uint32_t addr) { return heap_.erase(addr) != 0; }

uint32_t DosHost::dosAlloc(uint32_t paragraphs) {
    const uint32_t size = paragraphs * 16;
    if (dosTop_ + size > kDosEnd) return 0;
    const uint32_t at = dosTop_;
    dosTop_ = (dosTop_ + size + 15) & ~15u;
    return at;
}

uint16_t DosHost::newSelector(uint32_t base) {
    const uint16_t sel = nextSelector_;
    nextSelector_ += 8;
    cpu_.setSelector(sel, base);
    return sel;
}

// ---------------------------------------------------------------- files

std::string DosHost::hostPath(const std::string& dosPath, bool forWrite) const {
    std::string p = dosPath;
    if (p.size() >= 2 && p[1] == ':') p = p.substr(2);
    std::replace(p.begin(), p.end(), '\\', '/');
    while (!p.empty() && (p[0] == '/' || p.rfind("./", 0) == 0)) p = p.substr(p[0] == '/' ? 1 : 2);
    const std::string base = p.substr(p.find_last_of('/') == std::string::npos ? 0 : p.find_last_of('/') + 1);
    if (forWrite) return (fs::path(saveDir_) / upper(base)).string();
    // files the game wrote win over the originals
    for (const std::string& dir : {saveDir_, gameDir_}) {
        std::error_code ec;
        // relative path inside the folder, components matched case-insensitively
        fs::path cur = dir;
        bool ok = true;
        size_t start = 0;
        while (ok && start <= p.size()) {
            const size_t slash = p.find('/', start);
            const std::string part = p.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
            start = slash == std::string::npos ? p.size() + 1 : slash + 1;
            if (part.empty()) continue;
            bool found = false;
            for (const auto& e : fs::directory_iterator(cur, ec)) {
                if (upper(e.path().filename().string()) == upper(part)) {
                    cur = e.path();
                    found = true;
                    break;
                }
            }
            ok = found;
        }
        if (ok && fs::is_regular_file(cur, ec)) return cur.string();
        // absolute install paths (e.g. C:\AOT\...) are looked up by file name
        for (const auto& e : fs::directory_iterator(dir, ec))
            if (upper(e.path().filename().string()) == upper(base)) return e.path().string();
    }
    return {};
}

// ---------------------------------------------------------------- interrupts

bool DosHost::onInt(int n) {
    switch (n) {
        case 0x21: return int21();
        case 0x31: return int31();
        default: {
            Regs r{cpu_.r[EDI], cpu_.r[ESI], cpu_.r[EBP], cpu_.r[EBX], cpu_.r[EDX], cpu_.r[ECX], cpu_.r[EAX],
                   uint16_t(cpu_.flags), cpu_.sreg[Cpu::ES_], cpu_.sreg[Cpu::DS_]};
            if (!realInt(n, r, true)) return false;
            cpu_.r[EDI] = r.edi;
            cpu_.r[ESI] = r.esi;
            cpu_.r[EBX] = r.ebx;
            cpu_.r[EDX] = r.edx;
            cpu_.r[ECX] = r.ecx;
            cpu_.r[EAX] = r.eax;
            cpu_.flags = (cpu_.flags & ~0x8D5u) | (r.flags & 0x8D5u);
            return true;
        }
    }
}

bool DosHost::int21() {
    uint32_t* R = cpu_.r;
    const uint8_t ah = uint8_t(R[EAX] >> 8), al = uint8_t(R[EAX]);
    auto setAX = [&](uint32_t v) { R[EAX] = (R[EAX] & 0xFFFF0000u) | (v & 0xFFFF); };
    auto error = [&](uint16_t code) {
        setAX(code);
        setCarry(true);
        return true;
    };
    setCarry(false);
    switch (ah) {
        case 0x02:
            if (verbose) note("dos: putc %c", char(R[EDX]));
            return true;
        case 0x06:
            if (uint8_t(R[EDX]) == 0xFF) cpu_.flags |= 0x40;  // no character ready (ZF)
            return true;
        case 0x01:
        case 0x07:
        case 0x08: R[EAX] &= ~0xFFu; return true;
        case 0x09: note("dos: print %s", mem_.cstr(dsLinear(R[EDX]), 200).c_str()); return true;
        case 0x0B: R[EAX] &= ~0xFFu; return true;
        case 0x0E: R[EAX] = (R[EAX] & ~0xFFu) | 26; return true;
        case 0x19: R[EAX] = (R[EAX] & ~0xFFu) | 2; return true;
        case 0x1A: dta_ = dsLinear(R[EDX]); return true;
        case 0x25: pmVectors_[al] = {cpu_.sreg[Cpu::DS_], R[EDX]}; note("dos: vettore %02X = %04X:%08X", al, cpu_.sreg[Cpu::DS_], R[EDX]); return true;
        case 0x35: {
            auto it = pmVectors_.find(al);
            const Vector v = it == pmVectors_.end() ? Vector{kSelCode, kStub} : it->second;
            cpu_.setSreg(Cpu::ES_, v.sel);
            R[EBX] = v.off;
            return true;
        }
        case 0x2A: {
            const std::time_t t = std::time(nullptr);
            const std::tm* tm = std::localtime(&t);
            R[ECX] = (R[ECX] & ~0xFFFFu) | uint32_t(tm->tm_year + 1900);
            R[EDX] = (R[EDX] & ~0xFFFFu) | uint32_t(((tm->tm_mon + 1) << 8) | tm->tm_mday);
            R[EAX] = (R[EAX] & ~0xFFu) | uint32_t(tm->tm_wday);
            return true;
        }
        case 0x2C: {
            const std::time_t t = std::time(nullptr);
            const std::tm* tm = std::localtime(&t);
            const int cs = int(clockMs_ / 10) % 100;
            R[ECX] = (R[ECX] & ~0xFFFFu) | uint32_t((tm->tm_hour << 8) | tm->tm_min);
            R[EDX] = (R[EDX] & ~0xFFFFu) | uint32_t((tm->tm_sec << 8) | cs);
            return true;
        }
        case 0x30: R[EAX] = 0x0A07; return true;  // DOS 7.10, no Phar Lap / DOS/16M signature
        case 0x36:
            setAX(8);
            R[EBX] = (R[EBX] & ~0xFFFFu) | 0xFFFF;
            R[ECX] = (R[ECX] & ~0xFFFFu) | 512;
            R[EDX] = (R[EDX] & ~0xFFFFu) | 0xFFFF;
            return true;
        case 0x3B: return true;
        case 0x3C:
        case 0x3D: {
            const std::string name = mem_.cstr(dsLinear(R[EDX]), 260);
            const bool create = ah == 0x3C;
            if (!sound && upper(name).find("DIG.INI") != std::string::npos) return error(2);
            const int mode = create ? 2 : (al & 3);
            std::string path = hostPath(name, false);
            FILE* f = nullptr;
            if (create) {
                path = hostPath(name, true);
                f = std::fopen(path.c_str(), "w+b");
            } else if (mode == 0) {
                if (!path.empty()) f = std::fopen(path.c_str(), "rb");
            } else {
                // writing: work on a copy in the save folder
                const std::string w = hostPath(name, true);
                if (!path.empty() && path != w) {
                    std::error_code ec;
                    fs::copy_file(path, w, fs::copy_options::overwrite_existing, ec);
                }
                f = std::fopen(w.c_str(), "r+b");
                path = w;
            }
            if (verbose || !f) note("dos: %s %s -> %s", create ? "create" : "open", name.c_str(), f ? path.c_str() : "non trovato");
            if (!f) return error(2);
            int h = 5;
            while (files_.count(h)) h++;
            files_[h] = {f, path, create || mode != 0};
            setAX(uint32_t(h));
            return true;
        }
        case 0x3E: {
            auto it = files_.find(int(R[EBX] & 0xFFFF));
            if (it == files_.end()) return int(R[EBX] & 0xFFFF) < 5 ? true : error(6);
            std::fclose(it->second.f);
            files_.erase(it);
            return true;
        }
        case 0x3F: {
            auto it = files_.find(int(R[EBX] & 0xFFFF));
            if (it == files_.end()) {
                R[EAX] = 0;
                return int(R[EBX] & 0xFFFF) < 5 ? true : error(6);
            }
            uint8_t* p = mem_.ptr(dsLinear(R[EDX]), R[ECX]);
            if (!p) return error(5);
            R[EAX] = uint32_t(std::fread(p, 1, R[ECX], it->second.f));
            return true;
        }
        case 0x40: {
            const int h = int(R[EBX] & 0xFFFF);
            uint8_t* p = mem_.ptr(dsLinear(R[EDX]), R[ECX]);
            if (!p && R[ECX]) return error(5);
            if (h == 1 || h == 2) {
                note("dos: %.*s", int(R[ECX]), reinterpret_cast<const char*>(p));
                R[EAX] = R[ECX];
                return true;
            }
            auto it = files_.find(h);
            if (it == files_.end()) return error(6);
            R[EAX] = R[ECX] ? uint32_t(std::fwrite(p, 1, R[ECX], it->second.f)) : 0;
            return true;
        }
        case 0x41: {
            std::error_code ec;
            fs::remove(hostPath(mem_.cstr(dsLinear(R[EDX]), 260), true), ec);
            return true;
        }
        case 0x42: {
            auto it = files_.find(int(R[EBX] & 0xFFFF));
            if (it == files_.end()) return error(6);
            const int32_t off = int32_t(((R[ECX] & 0xFFFF) << 16) | (R[EDX] & 0xFFFF));
            std::fseek(it->second.f, off, al == 0 ? SEEK_SET : al == 1 ? SEEK_CUR : SEEK_END);
            const uint32_t pos = uint32_t(std::ftell(it->second.f));
            R[EAX] = pos & 0xFFFF;
            R[EDX] = (R[EDX] & ~0xFFFFu) | (pos >> 16);
            return true;
        }
        case 0x43: {
            const std::string path = hostPath(mem_.cstr(dsLinear(R[EDX]), 260), false);
            if (path.empty()) return error(2);
            R[ECX] = (R[ECX] & ~0xFFFFu) | 0x20;
            return true;
        }
        case 0x44:
            if (al == 0) {
                const int h = int(R[EBX] & 0xFFFF);
                R[EDX] = (R[EDX] & ~0xFFFFu) | (h < 5 ? 0x80D3u : 0x0002u);
            }
            return true;
        case 0x47: mem_.w8(dsLinear(R[ESI]), 0); return true;
        case 0x48: {
            const uint32_t a = heapAlloc((R[EBX] & 0xFFFF) * 16);
            if (!a) return error(8);
            setAX(newSelector(a));
            return true;
        }
        case 0x49:
        case 0x4A: return true;
        case 0x4C:
            exited_ = true;
            exitCode_ = al;
            note("dos: uscita con codice %d", al);
            cpu_.fail("uscita del programma");
            return true;
        case 0x4E:
        case 0x4F: {
            if (ah == 0x4E) {
                findList_.clear();
                findPos_ = 0;
                const std::string pat = mem_.cstr(dsLinear(R[EDX]), 260);
                std::string p = pat.substr(pat.find_last_of("\\/:") == std::string::npos ? 0 : pat.find_last_of("\\/:") + 1);
                std::error_code ec;
                for (const std::string& dir : {saveDir_, gameDir_})
                    for (const auto& e : fs::directory_iterator(dir, ec))
                        if (e.is_regular_file() && wildMatch(p, e.path().filename().string()) &&
                            std::find(findList_.begin(), findList_.end(), upper(e.path().filename().string())) == findList_.end())
                            findList_.push_back(upper(e.path().filename().string()));
            }
            if (findPos_ >= findList_.size()) return error(18);
            const std::string name = findList_[findPos_++];
            const std::string path = hostPath(name, false);
            std::error_code ec;
            const uint32_t size = uint32_t(fs::file_size(path, ec));
            mem_.w8(dta_ + 21, 0x20);
            mem_.w16(dta_ + 22, 0);
            mem_.w16(dta_ + 24, 0x2921);
            mem_.w32(dta_ + 26, size);
            char nm[13] = {};
            std::strncpy(nm, name.c_str(), 12);
            mem_.write(dta_ + 30, nm, 13);
            return true;
        }
        case 0x56: {
            const std::string from = hostPath(mem_.cstr(dsLinear(R[EDX]), 260), true);
            const std::string to = hostPath(mem_.cstr(esLinear(R[EDI]), 260), true);
            std::error_code ec;
            fs::rename(from, to, ec);
            return ec ? error(2) : true;
        }
        case 0x57: return true;
        case 0x51:
        case 0x62: R[EBX] = (R[EBX] & ~0xFFFFu) | kSelPSP; return true;
        case 0xFF:
            if ((R[EAX] & 0xFFFF) == 0xFF00 && (R[EDX] & 0xFFFF) == 0x78) {  // DOS/4G present?
                R[EAX] = (R[EAX] & ~0xFFu) | 1;
                return true;
            }
            break;
    }
    note("dos: int 21h AH=%02X non gestito (eax=%08X)", ah, R[EAX]);
    return false;
}

bool DosHost::int31() {
    uint32_t* R = cpu_.r;
    const uint16_t ax = uint16_t(R[EAX]);
    auto lo = [&](int i) { return R[i] & 0xFFFF; };
    auto set16 = [&](int i, uint32_t v) { R[i] = (R[i] & 0xFFFF0000u) | (v & 0xFFFF); };
    setCarry(false);
    switch (ax) {
        case 0x0000: {
            const uint16_t first = nextSelector_;
            for (uint32_t i = 0; i < std::max<uint32_t>(1, lo(ECX)); i++) newSelector(0);
            set16(EAX, first);
            return true;
        }
        case 0x0001: return true;
        case 0x0002: set16(EAX, newSelector(lo(EBX) * 16)); return true;
        case 0x0003: set16(EAX, 8); return true;
        case 0x0006: {
            const uint32_t base = cpu_.selectorBase(uint16_t(lo(EBX)));
            set16(ECX, base >> 16);
            set16(EDX, base);
            return true;
        }
        case 0x0007: cpu_.setSelector(uint16_t(lo(EBX)), (lo(ECX) << 16) | lo(EDX)); return true;
        case 0x0008:
        case 0x0009: return true;
        case 0x000A: set16(EAX, newSelector(cpu_.selectorBase(uint16_t(lo(EBX))))); return true;
        case 0x000B: {
            const uint32_t base = cpu_.selectorBase(uint16_t(lo(EBX)));
            const uint32_t a = esLinear(R[EDI]);
            mem_.w16(a, 0xFFFF);
            mem_.w16(a + 2, uint16_t(base));
            mem_.w8(a + 4, uint8_t(base >> 16));
            mem_.w8(a + 5, 0xF2);
            mem_.w8(a + 6, 0xCF);
            mem_.w8(a + 7, uint8_t(base >> 24));
            return true;
        }
        case 0x000C: {
            const uint32_t a = esLinear(R[EDI]);
            cpu_.setSelector(uint16_t(lo(EBX)),
                             mem_.r16(a + 2) | (uint32_t(mem_.r8(a + 4)) << 16) | (uint32_t(mem_.r8(a + 7)) << 24));
            return true;
        }
        case 0x0100: {
            const uint32_t a = dosAlloc(lo(EBX));
            if (!a) {
                set16(EAX, 8);
                set16(EBX, (kDosEnd - dosTop_) / 16);
                setCarry(true);
                return true;
            }
            set16(EAX, a >> 4);
            set16(EDX, newSelector(a));
            return true;
        }
        case 0x0101:
        case 0x0102: return true;
        case 0x0200: {
            const uint32_t v = rmVectors_.count(uint8_t(R[EBX])) ? rmVectors_[uint8_t(R[EBX])] : 0xF0000000u;
            set16(ECX, v >> 16);
            set16(EDX, v);
            return true;
        }
        case 0x0201: rmVectors_[uint8_t(R[EBX])] = (lo(ECX) << 16) | lo(EDX); return true;
        case 0x0202: set16(ECX, kSelCode); R[EDX] = kStub; return true;
        case 0x0203: return true;
        case 0x0204: {
            auto it = pmVectors_.find(uint8_t(R[EBX]));
            const Vector v = it == pmVectors_.end() ? Vector{kSelCode, kStub} : it->second;
            set16(ECX, v.sel);
            R[EDX] = v.off;
            return true;
        }
        case 0x0205:
            pmVectors_[uint8_t(R[EBX])] = {uint16_t(lo(ECX)), R[EDX]};
            note("dpmi: vettore %02X = %04X:%08X", uint8_t(R[EBX]), lo(ECX), R[EDX]);
            return true;
        case 0x0300:
        case 0x0301:
        case 0x0302: {
            const uint32_t a = esLinear(R[EDI]);
            Regs r{mem_.r32(a), mem_.r32(a + 4), mem_.r32(a + 8), mem_.r32(a + 16), mem_.r32(a + 20), mem_.r32(a + 24),
                   mem_.r32(a + 28), mem_.r16(a + 32), mem_.r16(a + 34), mem_.r16(a + 36)};
            if (ax != 0x0300) {
                note("dpmi: chiamata a procedura in modo reale %04X:%04X non gestita", mem_.r16(a + 44), mem_.r16(a + 42));
                setCarry(true);
                return true;
            }
            if (!realInt(uint8_t(R[EBX]), r, false)) return false;
            mem_.w32(a, r.edi);
            mem_.w32(a + 4, r.esi);
            mem_.w32(a + 8, r.ebp);
            mem_.w32(a + 16, r.ebx);
            mem_.w32(a + 20, r.edx);
            mem_.w32(a + 24, r.ecx);
            mem_.w32(a + 28, r.eax);
            mem_.w16(a + 32, r.flags);
            mem_.w16(a + 34, r.es);
            mem_.w16(a + 36, r.ds);
            return true;
        }
        case 0x0303:
            note("dpmi: callback in modo reale %04X:%08X richiesto", cpu_.sreg[Cpu::DS_], R[ESI]);
            set16(ECX, 0xF000);
            set16(EDX, 0x0100);
            return true;
        case 0x0304: return true;
        case 0x0400:
            set16(EAX, 0x005A);
            set16(EBX, 5);
            R[ECX] = (R[ECX] & ~0xFFu) | 3;
            set16(EDX, 0x0870);
            return true;
        case 0x0500: {
            const uint32_t a = esLinear(R[EDI]);
            std::memset(mem_.ptr(a, 0x30), 0xFF, 0x30);
            const uint32_t freeBytes = mem_.size() - kHeapStart;
            mem_.w32(a, freeBytes);
            mem_.w32(a + 4, freeBytes / 4096);
            mem_.w32(a + 8, freeBytes / 4096);
            mem_.w32(a + 0x14, freeBytes / 4096);
            return true;
        }
        case 0x0501: {
            const uint32_t size = (lo(EBX) << 16) | lo(ECX);
            const uint32_t a = heapAlloc(size);
            note("dpmi: alloca %u byte -> %08X", size, a);
            if (!a) {
                set16(EAX, 0x8013);
                setCarry(true);
                return true;
            }
            set16(EBX, a >> 16);
            set16(ECX, a);
            set16(ESI, a >> 16);
            set16(EDI, a);
            return true;
        }
        case 0x0502: heapFree((lo(ESI) << 16) | lo(EDI)); return true;
        case 0x0503: {
            const uint32_t old = (lo(ESI) << 16) | lo(EDI), size = (lo(EBX) << 16) | lo(ECX);
            const uint32_t oldSize = heap_.count(old) ? heap_[old] : 0;
            const uint32_t a = heapAlloc(size);
            if (!a) {
                set16(EAX, 0x8013);
                setCarry(true);
                return true;
            }
            if (oldSize) std::memmove(mem_.ptr(a, std::min(oldSize, size)), mem_.ptr(old, std::min(oldSize, size)), std::min(oldSize, size));
            heapFree(old);
            set16(EBX, a >> 16);
            set16(ECX, a);
            set16(ESI, a >> 16);
            set16(EDI, a);
            return true;
        }
        case 0x0600:
        case 0x0601:
        case 0x0702:
        case 0x0703: return true;
        case 0x0800: return true;  // physical address mapping: identity
        case 0x0900:
        case 0x0901:
        case 0x0902: {
            const bool was = cpu_.interruptsEnabled();
            if (ax == 0x0900) cpu_.flags &= ~0x200u;
            if (ax == 0x0901) cpu_.flags |= 0x200u;
            R[EAX] = (R[EAX] & ~0xFFu) | (was ? 1 : 0);
            return true;
        }
        case 0x0A00: setCarry(true); return true;  // no vendor extensions
    }
    note("dpmi: int 31h AX=%04X non gestito", ax);
    return false;
}

bool DosHost::realInt(int n, Regs& r, bool pm) {
    const uint16_t ax = uint16_t(r.eax);
    switch (n) {
        case 0x10: return video(r) || (pm ? true : true);
        case 0x33: return mouse(r);
        case 0x16: {
            const uint8_t ah = uint8_t(ax >> 8);
            if (ah == 0x01 || ah == 0x11) {
                r.flags |= 0x40;  // no key (ZF)
                return true;
            }
            if (ah == 0x00 || ah == 0x10) {
                r.eax &= ~0xFFFFu;
                return true;
            }
            if (ah == 0x02 || ah == 0x12) {
                r.eax &= ~0xFFu;
                return true;
            }
            return true;
        }
        case 0x2F:
            if (ax == 0x1600) r.eax &= ~0xFFu;                   // no Windows
            else if (ax == 0x1686) r.eax &= ~0xFFFFu;             // in protected mode
            else if (ax == 0x1684) { r.es = 0; r.edi &= ~0xFFFFu; }  // no VxD
            return true;
        case 0x1A:
            if ((ax >> 8) == 0) {
                const uint32_t ticks = uint32_t(clockMs_ * 18.2065 / 1000.0);
                r.ecx = (r.ecx & ~0xFFFFu) | (ticks >> 16);
                r.edx = (r.edx & ~0xFFFFu) | (ticks & 0xFFFF);
            }
            return true;
        case 0x15:
        case 0x17:
        case 0x05: return true;
    }
    note("int %02Xh AX=%04X non gestito", n, ax);
    return false;
}

// ---------------------------------------------------------------- video (VESA, banked)

void DosHost::setBank(int bank) {
    if (bank == bank_) return;
    std::memcpy(&vram_[size_t(bank_) * kWindowSize], mem_.ptr(kWindow, kWindowSize), kWindowSize);
    bank_ = std::clamp(bank, 0, int(kVramSize / kWindowSize) - 1);
    std::memcpy(mem_.ptr(kWindow, kWindowSize), &vram_[size_t(bank_) * kWindowSize], kWindowSize);
}

const uint16_t* DosHost::screen() {
    if (vgaMode13_) {
        const uint8_t* p = mem_.ptr(kWindow, 320 * 200);
        for (int i = 0; i < 320 * 200; i++) {
            const uint8_t* c = &dac_[p[i] * 3];
            screen_[i] = uint16_t(((c[0] >> 1) << 10) | ((c[1] >> 1) << 5) | (c[2] >> 1));
        }
        return screen_.data();
    }
    std::memcpy(&vram_[size_t(bank_) * kWindowSize], mem_.ptr(kWindow, kWindowSize), kWindowSize);
    std::memcpy(screen_.data(), vram_.data(), screen_.size() * 2);
    return screen_.data();
}

bool DosHost::video(Regs& r) {
    const uint16_t ax = uint16_t(r.eax);
    auto buf = [&](uint32_t off) { return uint32_t(r.es) * 16 + (off & 0xFFFF); };
    auto ok = [&]() { r.eax = (r.eax & ~0xFFFFu) | 0x004F; return true; };
    switch (ax) {
        case 0x4F00: {
            const uint32_t a = buf(r.edi);
            std::memset(mem_.ptr(a, 256), 0, 256);
            mem_.write(a, "VESA", 4);
            mem_.w16(a + 4, 0x0102);
            mem_.w32(a + 6, 0);
            mem_.w32(a + 10, 0);
            mem_.w16(a + 14, uint16_t(kModeList & 0xF));
            mem_.w16(a + 16, uint16_t(kModeList >> 4));
            mem_.w16(a + 18, uint16_t(kVramSize >> 16));
            return ok();
        }
        case 0x4F01: {
            const uint32_t a = buf(r.edi);
            const int mode = int(r.ecx & 0x1FF);
            std::memset(mem_.ptr(a, 256), 0, 256);
            mem_.w16(a + 0, 0x9B);
            mem_.w8(a + 2, 7);
            mem_.w16(a + 4, 64);
            mem_.w16(a + 6, 64);
            mem_.w16(a + 8, 0xA000);
            mem_.w16(a + 16, 1280);
            mem_.w16(a + 18, 640);
            mem_.w16(a + 20, 480);
            mem_.w8(a + 22, 8);
            mem_.w8(a + 23, 16);
            mem_.w8(a + 24, 1);
            mem_.w8(a + 25, mode == 0x111 ? 16 : 15);
            mem_.w8(a + 26, 1);
            mem_.w8(a + 27, 6);
            mem_.w8(a + 29, 1);
            mem_.w8(a + 30, 1);
            const bool m16 = mode == 0x111;
            mem_.w8(a + 31, 5);
            mem_.w8(a + 32, m16 ? 11 : 10);
            mem_.w8(a + 33, m16 ? 6 : 5);
            mem_.w8(a + 34, 5);
            mem_.w8(a + 35, 5);
            mem_.w8(a + 36, 0);
            mem_.w8(a + 37, m16 ? 0 : 1);
            mem_.w8(a + 38, m16 ? 0 : 15);
            return ok();
        }
        case 0x4F02:
            vesaMode_ = int(r.ebx & 0x1FF);
            vgaMode13_ = false;
            note("vesa: modo %03X", vesaMode_);
            std::fill(vram_.begin(), vram_.end(), 0);
            std::memset(mem_.ptr(kWindow, kWindowSize), 0, kWindowSize);
            bank_ = 0;
            return ok();
        case 0x4F03: r.ebx = (r.ebx & ~0xFFFFu) | uint32_t(vesaMode_); return ok();
        case 0x4F05:
            if (((r.ebx >> 8) & 0xFF) == 0)
                setBank(int(r.edx & 0xFFFF));
            else
                r.edx = (r.edx & ~0xFFFFu) | uint32_t(bank_);
            return ok();
        case 0x4F06:
        case 0x4F07: return ok();
    }
    switch (ax >> 8) {
        case 0x00:
            vesaMode_ = 0;
            vgaMode13_ = (ax & 0x7F) == 0x13;
            note("video: modo BIOS %02X", ax & 0xFF);
            return true;
        case 0x0F: r.eax = (r.eax & ~0xFFFFu) | 0x5003; return true;
        case 0x01:
        case 0x02:
        case 0x03:
        case 0x10:
        case 0x11:
        case 0x12: return true;
    }
    note("video: int 10h AX=%04X non gestito", ax);
    return true;
}

bool DosHost::mouse(Regs& r) {
    auto set = [](uint32_t& reg, int v) { reg = (reg & ~0xFFFFu) | (uint32_t(v) & 0xFFFF); };
    switch (uint16_t(r.eax)) {
        case 0x00:
        case 0x21: set(r.eax, 0xFFFF); set(r.ebx, 2); return true;
        case 0x01:
        case 0x02: return true;
        case 0x03:
            set(r.ebx, mouseButtons_);
            set(r.ecx, mouseX_);
            set(r.edx, mouseY_);
            return true;
        case 0x04:
            mouseX_ = int(r.ecx & 0xFFFF);
            mouseY_ = int(r.edx & 0xFFFF);
            return true;
        case 0x07: mouseMinX_ = int16_t(r.ecx); mouseMaxX_ = int16_t(r.edx); return true;
        case 0x08: mouseMinY_ = int16_t(r.ecx); mouseMaxY_ = int16_t(r.edx); return true;
        case 0x0B: set(r.ecx, 0); set(r.edx, 0); return true;
        case 0x0C:
            mouseHandlerMask_ = r.ecx & 0xFFFF;
            mouseHandlerSel_ = r.es;
            mouseHandlerOff_ = r.edx;
            note("mouse: gestore eventi %04X:%08X maschera %02X", r.es, r.edx, mouseHandlerMask_);
            return true;
        case 0x0F:
        case 0x1A:
        case 0x1D: return true;
        case 0x24: set(r.ebx, 0x0626); set(r.ecx, 0x0400); return true;
    }
    note("mouse: int 33h AX=%04X non gestito", uint16_t(r.eax));
    return true;
}

void DosHost::mouseEvent(int sx, int sy, int buttons) {
    // screen pixels -> the range the game set with functions 07h/08h (Ark of Time uses 8x)
    const int w = screenW(), h = screenH();
    int x = mouseMinX_ + int(int64_t(std::clamp(sx, 0, w - 1)) * (mouseMaxX_ - mouseMinX_ + 1) / w);
    int y = mouseMinY_ + int(int64_t(std::clamp(sy, 0, h - 1)) * (mouseMaxY_ - mouseMinY_ + 1) / h);
    x = std::clamp(x, mouseMinX_, mouseMaxX_);
    y = std::clamp(y, mouseMinY_, mouseMaxY_);
    uint32_t cond = 0;
    if (x != inX_ || y != inY_) cond |= 1;
    const int changed = buttons ^ inButtons_;
    if (changed & 1) cond |= (buttons & 1) ? 2 : 4;
    if (changed & 2) cond |= (buttons & 2) ? 8 : 16;
    if (changed & 4) cond |= (buttons & 4) ? 32 : 64;
    inX_ = x;
    inY_ = y;
    inButtons_ = buttons;
    if (!cond) return;
    if (!mouseHandlerOff_) {  // no handler: polled with function 03h
        mouseX_ = x;
        mouseY_ = y;
        mouseButtons_ = buttons;
        return;
    }
    // consecutive moves are merged; button changes are kept apart
    if (cond == 1 && !mouseQueue_.empty() && mouseQueue_.back().cond == 1) {
        mouseQueue_.back().x = x;
        mouseQueue_.back().y = y;
        return;
    }
    if (mouseQueue_.size() < 64) mouseQueue_.push_back({cond, x, y, buttons});
}

void DosHost::saveForCallback() {
    cpu_.interrupt(kSelCode, kCallbackRet + 3);  // frame for the final iret
    const uint32_t sp = cpu_.r[ESP];
    for (int i : {EAX, ECX, EDX, EBX}) cpu_.push(cpu_.r[i]);
    cpu_.push(sp);
    for (int i : {EBP, ESI, EDI}) cpu_.push(cpu_.r[i]);
    cpu_.push(cpu_.sreg[Cpu::DS_]);
    cpu_.push(cpu_.sreg[Cpu::ES_]);
    cpu_.setSreg(Cpu::DS_, kSelData);
    cpu_.setSreg(Cpu::ES_, kSelData);
}

// Calls the int 33h/0Ch handler as the mouse driver would from its interrupt:
// the interrupted state is saved on the stack and restored by the stub at kCallbackRet.
bool DosHost::deliverMouse() {
    if (mouseQueue_.empty()) return false;
    const MouseEvent ev = mouseQueue_.front();
    mouseQueue_.pop_front();
    // function 03h reports the state of the last delivered event
    mouseX_ = ev.x;
    mouseY_ = ev.y;
    mouseButtons_ = ev.buttons;
    const uint32_t cond = ev.cond & mouseHandlerMask_;
    if (!cond || !mouseHandlerOff_) return false;
    saveForCallback();
    cpu_.push(kSelCode);
    cpu_.push(kCallbackRet);
    cpu_.r[EAX] = cond;
    cpu_.r[EBX] = uint32_t(mouseButtons_);
    cpu_.r[ECX] = uint32_t(mouseX_);
    cpu_.r[EDX] = uint32_t(mouseY_);
    cpu_.r[ESI] = cpu_.r[EDI] = 0;
    cpu_.setSreg(Cpu::DS_, kSelData);
    cpu_.setSreg(Cpu::ES_, kSelData);
    cpu_.setSreg(Cpu::CS_, mouseHandlerSel_);
    cpu_.eip = cpu_.selectorBase(mouseHandlerSel_) == 0 ? mouseHandlerOff_ : cpu_.selectorBase(mouseHandlerSel_) + mouseHandlerOff_;
    return true;
}

// ---------------------------------------------------------------- ports and timer

uint32_t DosHost::onIO(uint16_t port, int size, bool write, uint32_t v) {
    (void)size;
    switch (port) {
        case 0x43:
            if (write) {
                if ((v & 0x30) == 0) {  // latch counter 0: counts down from the divisor at 1.193182 MHz
                    const double div = pitDivisor_ ? pitDivisor_ : 65536.0;
                    const double counts = std::fmod(clockMs_ * 1193.182, div);
                    pitRead_ = uint16_t(uint32_t(div - counts) & 0xFFFF);
                    pitReadByte_ = 0;
                } else {
                    pitLatch_ = 0;
                }
            }
            return 0;
        case 0x40:
            if (write) {
                if (pitLatch_ == 0) {
                    pitDivisor_ = uint16_t((pitDivisor_ & 0xFF00) | (v & 0xFF));
                    pitLatch_ = 1;
                } else {
                    pitDivisor_ = uint16_t((pitDivisor_ & 0x00FF) | ((v & 0xFF) << 8));
                    pitLatch_ = 0;
                    const double div = pitDivisor_ ? pitDivisor_ : 65536.0;
                    timerPeriodMs_ = div * 1000.0 / 1193182.0;
                    note("timer: %.1f Hz", 1000.0 / timerPeriodMs_);
                }
                return 0;
            } else {
                const uint8_t b = pitReadByte_ ? uint8_t(pitRead_ >> 8) : uint8_t(pitRead_);
                pitReadByte_ ^= 1;
                return b;
            }
        case 0x60: return lastScan_;
        case 0x64: return 0x14;
        case 0x20:
        case 0x21:
        case 0xA0:
        case 0xA1:
        case 0x61: return 0;
        case 0x3DA: return (++vsyncToggle_ & 1) ? 0x09 : 0x00;
        case 0x3C7:
            if (write) dacRead_ = int(v & 0xFF) * 3;
            return 0;
        case 0x3C8:
            if (write) dacWrite_ = int(v & 0xFF) * 3;
            return 0;
        case 0x3C9:
            if (write) {
                dac_[dacWrite_ % 768] = uint8_t(v & 0x3F);
                dacWrite_ = (dacWrite_ + 1) % 768;
                return 0;
            } else {
                const uint8_t b = dac_[dacRead_ % 768];
                dacRead_ = (dacRead_ + 1) % 768;
                return b;
            }
    }
    if (verbose) note("porta %04X %s %X", port, write ? "scrittura" : "lettura", v);
    return write ? 0 : 0xFF;
}

void DosHost::advance(double ms) {
    const double before = clockMs_;
    clockMs_ += ms;
    // BIOS tick counter at 0040:006C
    const uint32_t t0 = uint32_t(before * 18.2065 / 1000.0), t1 = uint32_t(clockMs_ * 18.2065 / 1000.0);
    if (t1 != t0) mem_.w32(0x46C, t1);
    if (!cpu_.interruptsEnabled()) return;
    auto deliver = [&](int vec) {
        auto it = pmVectors_.find(vec);
        if (it == pmVectors_.end() || it->second.off == kStub) return false;
        cpu_.interrupt(it->second.sel, it->second.off);
        return true;
    };
    if (miles_) {
        miles_->advance(ms);
        uint32_t callback, user;
        if (miles_->dueTimer(callback, user)) {  // Miles timer: stdcall callback(user), near
            saveForCallback();
            cpu_.push(user);
            cpu_.push(kCallbackRet);
            cpu_.setSreg(Cpu::CS_, kSelCode);
            cpu_.eip = callback;
            return;
        }
    }
    if (!mouseQueue_.empty() && deliverMouse()) return;
    if (!keys_.empty() && pmVectors_.count(9)) {
        lastScan_ = keys_.front();
        keys_.pop_front();
        if (deliver(9)) return;
    }
    if (clockMs_ >= nextTimerMs_) {
        nextTimerMs_ = std::max(nextTimerMs_ + timerPeriodMs_, clockMs_ - 100);
        deliver(8);
    }
}

void DosHost::keyEvent(uint8_t scancode) { keys_.push_back(scancode); }

// ---------------------------------------------------------------- save states

namespace {
const char kStateMagic[8] = {'A', 'O', 'T', 'S', 'T', 'A', 'T', 'E'};

template <class K, class V>
void putMap(StateWriter& w, const std::map<K, V>& m) {
    w.put(uint32_t(m.size()));
    for (const auto& e : m) {
        w.put(e.first);
        w.put(e.second);
    }
}
template <class K, class V>
void getMap(StateReader& r, std::map<K, V>& m) {
    m.clear();
    const uint32_t n = r.get<uint32_t>();
    for (uint32_t i = 0; i < n && r.ok(); i++) {
        const K k = r.get<K>();
        m[k] = r.get<V>();
    }
}
}  // namespace

void DosHost::saveState(std::vector<uint8_t>& out) const {
    StateWriter w;
    w.bytes(kStateMagic, sizeof kStateMagic);
    w.put(kStateVersion);
    w.put(imageHash_);
    w.put(uint8_t(miles_ ? 1 : 0));
    cpu_.save(w);
    mem_.save(w);

    w.put(uint8_t(exited_));
    w.put(exitCode_);
    w.put(uint32_t(files_.size()));
    for (const auto& e : files_) {
        w.put(e.first);
        w.str(e.second.path);
        w.put(uint8_t(e.second.write));
        std::fflush(e.second.f);
        w.put(int64_t(std::ftell(e.second.f)));
    }
    putMap(w, heap_);
    w.put(dosTop_);
    w.put(nextSelector_);
    w.put(dta_);
    w.put(uint32_t(findList_.size()));
    for (const std::string& s : findList_) w.str(s);
    w.put(uint64_t(findPos_));
    putMap(w, pmVectors_);
    putMap(w, rmVectors_);

    w.put(clockMs_);
    w.put(nextTimerMs_);
    w.put(timerPeriodMs_);
    w.put(pitDivisor_);
    w.put(pitLatch_);
    w.put(pitRead_);
    w.put(pitReadByte_);
    w.put(lastScan_);
    w.put(mouseX_);
    w.put(mouseY_);
    w.put(mouseButtons_);
    w.put(mouseMinX_);
    w.put(mouseMaxX_);
    w.put(mouseMinY_);
    w.put(mouseMaxY_);
    w.put(vsyncToggle_);
    w.put(mouseHandlerSel_);
    w.put(mouseHandlerOff_);
    w.put(mouseHandlerMask_);

    w.put(uint8_t(vgaMode13_));
    w.bytes(dac_, sizeof dac_);
    w.put(dacWrite_);
    w.put(dacRead_);
    w.put(vesaMode_);
    w.put(vesaW_);
    w.put(vesaH_);
    w.put(bank_);
    w.vec(vram_);

    if (miles_) miles_->save(w);
    out.swap(w.buf);
}

bool DosHost::loadState(const std::vector<uint8_t>& in, std::string& err) {
    StateReader r(in.data(), in.size());
    // messages in the language of the texts: Italian, otherwise English
    const bool it = std::toupper(uint8_t(language)) == 'I';
    auto say = [&](const char* i, const char* e) { err = it ? i : e; };
    char magic[8] = {};
    r.bytes(magic, sizeof magic);
    if (!r.ok() || std::memcmp(magic, kStateMagic, sizeof magic) != 0) {
        say("non è un salvataggio di Ark of Time", "not an Ark of Time save");
        return false;
    }
    if (r.get<uint32_t>() != kStateVersion) {
        say("salvataggio di un'altra versione del programma", "saved by another version of the program");
        return false;
    }
    if (r.get<uint32_t>() != imageHash_) {
        say("salvataggio di un'altra versione di AOT.EX_", "saved with another version of AOT.EX_");
        return false;
    }
    if ((r.get<uint8_t>() != 0) != bool(miles_)) {
        if (miles_) say("salvataggio fatto senza audio (--nosound)", "saved without sound (--nosound)");
        else say("salvataggio fatto con l'audio: togli --nosound", "saved with sound: drop --nosound");
        return false;
    }
    // from here on the machine is overwritten
    if (!cpu_.load(r) || !mem_.load(r)) {
        say("salvataggio danneggiato (CPU/memoria)", "damaged save (CPU/memory)");
        return false;
    }
    exited_ = r.get<uint8_t>() != 0;
    r.get(exitCode_);
    for (auto& e : files_) std::fclose(e.second.f);
    files_.clear();
    const uint32_t nFiles = r.get<uint32_t>();
    for (uint32_t i = 0; i < nFiles && r.ok(); i++) {
        const int h = r.get<int>();
        OpenFile of{nullptr, r.str(), r.get<uint8_t>() != 0};
        const int64_t pos = r.get<int64_t>();
        of.f = std::fopen(of.path.c_str(), of.write ? "r+b" : "rb");
        if (!of.f) {
            note("stato: %s non si riapre", of.path.c_str());
            continue;
        }
        std::fseek(of.f, long(pos), SEEK_SET);
        files_[h] = of;
    }
    getMap(r, heap_);
    r.get(dosTop_);
    r.get(nextSelector_);
    r.get(dta_);
    findList_.resize(r.get<uint32_t>() & 0xFFFF);
    for (std::string& s : findList_) s = r.str();
    findPos_ = size_t(r.get<uint64_t>());
    getMap(r, pmVectors_);
    getMap(r, rmVectors_);

    r.get(clockMs_);
    r.get(nextTimerMs_);
    r.get(timerPeriodMs_);
    r.get(pitDivisor_);
    r.get(pitLatch_);
    r.get(pitRead_);
    r.get(pitReadByte_);
    r.get(lastScan_);
    r.get(mouseX_);
    r.get(mouseY_);
    r.get(mouseButtons_);
    r.get(mouseMinX_);
    r.get(mouseMaxX_);
    r.get(mouseMinY_);
    r.get(mouseMaxY_);
    r.get(vsyncToggle_);
    r.get(mouseHandlerSel_);
    r.get(mouseHandlerOff_);
    r.get(mouseHandlerMask_);
    keys_.clear();
    mouseQueue_.clear();
    // the host mouse keeps where it is now; the game learns it with the next movement
    inButtons_ = mouseButtons_;

    vgaMode13_ = r.get<uint8_t>() != 0;
    r.bytes(dac_, sizeof dac_);
    r.get(dacWrite_);
    r.get(dacRead_);
    r.get(vesaMode_);
    r.get(vesaW_);
    r.get(vesaH_);
    r.get(bank_);
    r.vec(vram_);

    if (miles_ && !miles_->load(r)) {
        say("salvataggio danneggiato (audio)", "damaged save (sound)");
        return false;
    }
    if (!r.ok() || !r.atEnd()) {
        say("salvataggio danneggiato", "damaged save");
        return false;
    }
    return true;
}
