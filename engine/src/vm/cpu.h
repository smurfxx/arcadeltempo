// A small interpreter for the 32-bit x86 code of AOT.EXE (386 integer + x87).
//
// It runs the original game-logic functions. Calls to engine functions are
// intercepted with hooks and implemented natively; interrupts and port I/O go
// to callbacks.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "memory.h"

enum Reg { EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI };

class Cpu {
public:
    explicit Cpu(Memory& m);

    Memory& mem;
    uint32_t r[8] = {};
    uint32_t eip = 0;
    uint32_t flags = 0x202;
    uint16_t sreg[6] = {0x28, 0x20, 0x28, 0x28, 0x28, 0x28};  // es cs ss ds fs gs
    enum { ES_, CS_, SS_, DS_, FS_, GS_ };
    // Segment selectors: all flat (base 0) unless given a base here (PSP, environment...).
    void setSelector(uint16_t sel, uint32_t base);
    uint32_t selectorBase(uint16_t sel) const;
    void setSreg(int i, uint16_t v);

    // x87 (80-bit values are kept as double)
    double st[8] = {};
    int top = 0;
    uint16_t fpuStatus = 0, fpuControl = 0x37F;

    // A hook replaces the function at addr: it reads the arguments (eax, edx,
    // ebx, ecx, then stack), sets eax and the CPU returns to the caller,
    // removing popBytes of stack arguments (Watcom callee-pops).
    using Hook = std::function<void(Cpu&)>;
    void hook(uint32_t addr, Hook fn, int popBytes = 0);
    bool hooked(uint32_t addr) const { return addr < hookBits_.size() && hookBits_[addr]; }
    // Called before every instruction while set (tracing).
    std::function<void(Cpu&)> trace;

    std::function<bool(Cpu&, int)> onInt;  // false = unhandled
    std::function<uint32_t(Cpu&, uint16_t port, int size, bool write, uint32_t value)> onIO;

    // Calls a function with the Watcom register convention and runs it to its return.
    uint32_t call(uint32_t addr, uint32_t a = 0, uint32_t d = 0, uint32_t b = 0, uint32_t c = 0);
    bool step();
    // Delivers a hardware interrupt now: pushes an iret frame and jumps to the handler.
    void interrupt(uint16_t sel, uint32_t handler);
    bool interruptsEnabled() const { return (flags >> 9) & 1; }
    bool ok() const { return error_.empty(); }
    const std::string& error() const { return error_; }
    void fail(const std::string& msg);
    void clearError() { error_.clear(); }

    void push(uint32_t v);
    uint32_t pop();
    // i-th stack argument inside a hook (after the return address).
    uint32_t stackArg(int i) { return mem.r32(r[ESP] + 4 + 4 * i); }

    // Save states: registers, x87, selectors (hooks and callbacks are set up again by the host).
    void save(StateWriter& w) const;
    bool load(StateReader& r);

    uint64_t steps = 0;
    uint64_t maxSteps = 2000000000ull;
    static const uint32_t kReturnMagic = 0xFFFFF000u;

private:
    struct Modrm {
        int mod, reg, rm;
        bool isReg;
        uint32_t addr;  // linear address (segment base + offset)
        uint32_t off;   // offset only (lea)
    };
    struct HookEntry {
        Hook fn;
        int pop;
    };

    uint8_t fetch8();
    uint16_t fetch16();
    uint32_t fetch32();
    Modrm modrm();
    uint32_t getReg(int i, int sz) const;
    void setReg(int i, int sz, uint32_t v);
    uint32_t load(uint32_t a, int sz);
    void store(uint32_t a, int sz, uint32_t v);
    uint32_t rdm(const Modrm& m, int sz);
    void wrm(const Modrm& m, int sz, uint32_t v);

    bool flag(int bit) const { return (flags >> bit) & 1; }
    void setFlag(int bit, bool v) { flags = v ? (flags | (1u << bit)) : (flags & ~(1u << bit)); }
    void setSZP(uint32_t v, int sz);
    uint32_t alu(int op, uint32_t a, uint32_t b, int sz);
    uint32_t shift(int op, uint32_t v, uint32_t count, int sz);
    bool cond(int cc) const;
    void group3(const Modrm& m, int sz);
    bool string(uint8_t op, int os, int rep);
    bool twoByte(int os);
    bool fpu(uint8_t op);

    double& ST(int i) { return st[(top + i) & 7]; }
    void fpush(double v);
    double fpop();
    void fcompare(double a, double b);
    double fround(double v) const;

    uint32_t segBase(int s) const { return segBase_[s]; }
    uint32_t dataBase() const { return segBase_[segOverride_ >= 0 ? segOverride_ : DS_]; }

    std::unordered_map<uint16_t, uint32_t> selectors_;
    uint32_t segBase_[6] = {};
    int segOverride_ = -1;
    std::vector<bool> hookBits_;
    std::unordered_map<uint32_t, HookEntry> hooks_;
    std::string error_;
    uint32_t insnStart_ = 0;
};
