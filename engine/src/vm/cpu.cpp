#include "cpu.h"

#include <cmath>
#include <cstdio>
#include <cstring>

enum { CF = 0, PF = 2, AF = 4, ZF = 6, SF = 7, DF = 10, OF = 11 };

static inline uint32_t maskOf(int sz) { return sz == 32 ? 0xFFFFFFFFu : (1u << sz) - 1; }
static inline uint32_t signOf(int sz) { return 1u << (sz - 1); }
static inline int32_t sext(uint32_t v, int sz) {
    return sz == 8 ? int32_t(int8_t(v)) : sz == 16 ? int32_t(int16_t(v)) : int32_t(v);
}
static inline bool parity(uint32_t v) {
    v &= 0xFF;
    v ^= v >> 4;
    v ^= v >> 2;
    v ^= v >> 1;
    return !(v & 1);
}

Cpu::Cpu(Memory& m) : mem(m), hookBits_(m.size(), false) {}

void Cpu::hook(uint32_t addr, Hook fn, int popBytes) {
    if (addr >= hookBits_.size()) return;
    hookBits_[addr] = true;
    hooks_[addr] = {std::move(fn), popBytes};
}

void Cpu::setSelector(uint16_t sel, uint32_t base) {
    selectors_[sel] = base;
    for (int i = 0; i < 6; i++) segBase_[i] = selectorBase(sreg[i]);
}

uint32_t Cpu::selectorBase(uint16_t sel) const {
    auto it = selectors_.find(sel);
    return it == selectors_.end() ? 0 : it->second;
}

void Cpu::setSreg(int i, uint16_t v) {
    sreg[i] = v;
    segBase_[i] = selectorBase(v);
}

void Cpu::fail(const std::string& msg) {
    if (!error_.empty()) return;
    char buf[64];
    std::snprintf(buf, sizeof buf, " (eip %08X)", insnStart_);
    error_ = msg + buf;
}

uint8_t Cpu::fetch8() { return mem.r8(eip++); }
uint16_t Cpu::fetch16() {
    const uint16_t v = mem.r16(eip);
    eip += 2;
    return v;
}
uint32_t Cpu::fetch32() {
    const uint32_t v = mem.r32(eip);
    eip += 4;
    return v;
}

void Cpu::push(uint32_t v) {
    r[ESP] -= 4;
    mem.w32(r[ESP], v);
}
uint32_t Cpu::pop() {
    const uint32_t v = mem.r32(r[ESP]);
    r[ESP] += 4;
    return v;
}

Cpu::Modrm Cpu::modrm() {
    Modrm m;
    const uint8_t b = fetch8();
    m.mod = b >> 6;
    m.reg = (b >> 3) & 7;
    m.rm = b & 7;
    m.isReg = m.mod == 3;
    m.addr = m.off = 0;
    if (m.isReg) return m;
    uint32_t a;
    int seg = DS_;
    if (m.rm == 4) {
        const uint8_t sib = fetch8();
        const int scale = sib >> 6, index = (sib >> 3) & 7, base = sib & 7;
        if (base == 5 && m.mod == 0) {
            a = fetch32();
        } else {
            a = r[base];
            if (base == ESP || base == EBP) seg = SS_;
        }
        if (index != 4) a += r[index] << scale;
    } else if (m.rm == 5 && m.mod == 0) {
        a = fetch32();
    } else {
        a = r[m.rm];
        if (m.rm == EBP) seg = SS_;
    }
    if (m.mod == 1)
        a += uint32_t(int32_t(int8_t(fetch8())));
    else if (m.mod == 2)
        a += fetch32();
    m.off = a;
    m.addr = a + segBase(segOverride_ >= 0 ? segOverride_ : seg);
    return m;
}

uint32_t Cpu::getReg(int i, int sz) const {
    if (sz == 8) return i < 4 ? r[i] & 0xFF : (r[i - 4] >> 8) & 0xFF;
    if (sz == 16) return r[i] & 0xFFFF;
    return r[i];
}

void Cpu::setReg(int i, int sz, uint32_t v) {
    if (sz == 8) {
        if (i < 4)
            r[i] = (r[i] & ~0xFFu) | (v & 0xFF);
        else
            r[i - 4] = (r[i - 4] & ~0xFF00u) | ((v & 0xFF) << 8);
    } else if (sz == 16) {
        r[i] = (r[i] & ~0xFFFFu) | (v & 0xFFFF);
    } else {
        r[i] = v;
    }
}

uint32_t Cpu::load(uint32_t a, int sz) { return sz == 8 ? mem.r8(a) : sz == 16 ? mem.r16(a) : mem.r32(a); }
void Cpu::store(uint32_t a, int sz, uint32_t v) {
    if (sz == 8)
        mem.w8(a, uint8_t(v));
    else if (sz == 16)
        mem.w16(a, uint16_t(v));
    else
        mem.w32(a, v);
}
uint32_t Cpu::rdm(const Modrm& m, int sz) { return m.isReg ? getReg(m.rm, sz) : load(m.addr, sz); }
void Cpu::wrm(const Modrm& m, int sz, uint32_t v) {
    if (m.isReg)
        setReg(m.rm, sz, v);
    else
        store(m.addr, sz, v);
}

void Cpu::setSZP(uint32_t v, int sz) {
    v &= maskOf(sz);
    setFlag(ZF, v == 0);
    setFlag(SF, (v & signOf(sz)) != 0);
    setFlag(PF, parity(v));
}

// 0 add, 1 or, 2 adc, 3 sbb, 4 and, 5 sub, 6 xor, 7 cmp
uint32_t Cpu::alu(int op, uint32_t a, uint32_t b, int sz) {
    const uint32_t m = maskOf(sz), sb = signOf(sz);
    a &= m;
    b &= m;
    uint32_t res = 0;
    switch (op) {
        case 0:
        case 2: {
            const uint32_t c = op == 2 ? flag(CF) : 0;
            const uint64_t full = uint64_t(a) + b + c;
            res = uint32_t(full) & m;
            setFlag(CF, full > m);
            setFlag(OF, ((a ^ res) & (b ^ res) & sb) != 0);
            setFlag(AF, ((a ^ b ^ res) & 0x10) != 0);
            break;
        }
        case 3:
        case 5:
        case 7: {
            const uint32_t c = op == 3 ? flag(CF) : 0;
            res = (a - b - c) & m;
            setFlag(CF, uint64_t(b) + c > a);
            setFlag(OF, ((a ^ b) & (a ^ res) & sb) != 0);
            setFlag(AF, ((a ^ b ^ res) & 0x10) != 0);
            break;
        }
        case 1: res = a | b; break;
        case 4: res = a & b; break;
        case 6: res = a ^ b; break;
    }
    if (op == 1 || op == 4 || op == 6) {
        setFlag(CF, false);
        setFlag(OF, false);
        setFlag(AF, false);
    }
    setSZP(res, sz);
    return res;
}

// 0 rol, 1 ror, 2 rcl, 3 rcr, 4 shl, 5 shr, 6 sal, 7 sar
uint32_t Cpu::shift(int op, uint32_t v, uint32_t count, int sz) {
    const uint32_t m = maskOf(sz), sb = signOf(sz);
    v &= m;
    count &= 0x1F;
    if (!count) return v;
    uint32_t res = v;
    switch (op) {
        case 0:
            for (uint32_t i = 0; i < count; i++) res = ((res << 1) | ((res & sb) ? 1 : 0)) & m;
            setFlag(CF, res & 1);
            if (count == 1) setFlag(OF, ((res & sb) != 0) != flag(CF));
            return res;
        case 1:
            for (uint32_t i = 0; i < count; i++) res = (res >> 1) | ((res & 1) ? sb : 0);
            setFlag(CF, (res & sb) != 0);
            if (count == 1) setFlag(OF, ((res & sb) != 0) != ((res & (sb >> 1)) != 0));
            return res;
        case 2:
            for (uint32_t i = 0; i < count; i++) {
                const bool c = (res & sb) != 0;
                res = ((res << 1) | flag(CF)) & m;
                setFlag(CF, c);
            }
            if (count == 1) setFlag(OF, ((res & sb) != 0) != flag(CF));
            return res;
        case 3:
            for (uint32_t i = 0; i < count; i++) {
                const bool c = res & 1;
                if (i == 0 && count == 1) setFlag(OF, ((res & sb) != 0) != flag(CF));
                res = (res >> 1) | (flag(CF) ? sb : 0);
                setFlag(CF, c);
            }
            return res;
        case 4:
        case 6:
            setFlag(CF, count <= uint32_t(sz) ? ((uint64_t(v) << count) >> sz) & 1 : 0);
            res = count < 32 ? (v << count) & m : 0;
            setFlag(OF, ((res & sb) != 0) != flag(CF));
            break;
        case 5:
            setFlag(CF, count <= uint32_t(sz) ? (v >> (count - 1)) & 1 : 0);
            res = count < 32 ? v >> count : 0;
            setFlag(OF, (v & sb) != 0);
            break;
        case 7: {
            const int32_t s = sext(v, sz);
            const uint32_t c = count < uint32_t(sz) ? count : uint32_t(sz) - 1;
            setFlag(CF, (s >> (count < uint32_t(sz) ? count - 1 : sz - 1)) & 1);
            res = uint32_t(count < uint32_t(sz) ? (s >> c) : (s < 0 ? -1 : 0)) & m;
            setFlag(OF, false);
            break;
        }
    }
    setSZP(res, sz);
    return res;
}

bool Cpu::cond(int cc) const {
    bool v;
    switch (cc >> 1) {
        case 0: v = flag(OF); break;
        case 1: v = flag(CF); break;
        case 2: v = flag(ZF); break;
        case 3: v = flag(CF) || flag(ZF); break;
        case 4: v = flag(SF); break;
        case 5: v = flag(PF); break;
        case 6: v = flag(SF) != flag(OF); break;
        default: v = flag(ZF) || (flag(SF) != flag(OF)); break;
    }
    return (cc & 1) ? !v : v;
}

void Cpu::group3(const Modrm& m, int sz) {
    const uint32_t mk = maskOf(sz);
    const uint32_t v = rdm(m, sz);
    switch (m.reg) {
        case 0:
        case 1: alu(4, v, sz == 8 ? fetch8() : sz == 16 ? fetch16() : fetch32(), sz); break;
        case 2: wrm(m, sz, ~v & mk); break;
        case 3: {
            const uint32_t res = alu(5, 0, v, sz);
            setFlag(CF, v != 0);
            wrm(m, sz, res);
            break;
        }
        case 4:
        case 5: {
            const bool sign = m.reg == 5;
            if (sz == 8) {
                const int32_t a = sign ? int8_t(getReg(EAX, 8)) : int32_t(getReg(EAX, 8));
                const int32_t b = sign ? int8_t(v) : int32_t(v);
                const int32_t p = a * b;
                setReg(EAX, 16, uint32_t(p));
                const bool over = sign ? p != int8_t(p) : (p >> 8) != 0;
                setFlag(CF, over);
                setFlag(OF, over);
            } else {
                const uint64_t a = getReg(EAX, sz), b = v;
                int64_t p;
                if (sign)
                    p = int64_t(sext(uint32_t(a), sz)) * sext(uint32_t(b), sz);
                else
                    p = int64_t(a * b);
                const uint64_t up = uint64_t(p);
                setReg(EAX, sz, uint32_t(up));
                setReg(EDX, sz, uint32_t(up >> sz));
                bool over;
                if (sign)
                    over = p != int64_t(sext(uint32_t(up) & mk, sz));
                else
                    over = (up >> sz) != 0;
                setFlag(CF, over);
                setFlag(OF, over);
            }
            break;
        }
        case 6:
        case 7: {
            if ((v & mk) == 0) {
                fail("divisione per zero");
                return;
            }
            const bool sign = m.reg == 7;
            if (sz == 8) {
                const uint32_t ax = getReg(EAX, 16);
                if (sign) {
                    const int32_t q = int16_t(ax) / int8_t(v), rem = int16_t(ax) % int8_t(v);
                    if (q != int8_t(q)) return fail("overflow di divisione");
                    setReg(EAX, 8, uint32_t(q));
                    setReg(4, 8, uint32_t(rem));  // ah
                } else {
                    const uint32_t q = ax / v, rem = ax % v;
                    if (q > 0xFF) return fail("overflow di divisione");
                    setReg(EAX, 8, q);
                    setReg(4, 8, rem);
                }
            } else {
                const uint64_t num = (uint64_t(getReg(EDX, sz)) << sz) | getReg(EAX, sz);
                if (sign) {
                    const int64_t n = sz == 32 ? int64_t(num) : int64_t(int32_t(uint32_t(num)));
                    const int64_t dv = sext(v, sz);
                    const int64_t q = n / dv, rem = n % dv;
                    if (q != int64_t(sext(uint32_t(q) & mk, sz))) return fail("overflow di divisione");
                    setReg(EAX, sz, uint32_t(q));
                    setReg(EDX, sz, uint32_t(rem));
                } else {
                    const uint64_t q = num / v, rem = num % v;
                    if (q > mk) return fail("overflow di divisione");
                    setReg(EAX, sz, uint32_t(q));
                    setReg(EDX, sz, uint32_t(rem));
                }
            }
            break;
        }
    }
}

bool Cpu::string(uint8_t op, int os, int rep) {
    const int sz = (op & 1) ? os : 8;
    const int step = (flag(DF) ? -1 : 1) * (sz / 8);
    const uint32_t sb = dataBase(), db = segBase(ES_);
    auto once = [&]() -> bool {  // returns false to stop a repe/repne
        switch (op) {
            case 0xA4:
            case 0xA5: store(db + r[EDI], sz, load(sb + r[ESI], sz)); r[ESI] += step; r[EDI] += step; return true;
            case 0xAA:
            case 0xAB: store(db + r[EDI], sz, getReg(EAX, sz)); r[EDI] += step; return true;
            case 0xAC:
            case 0xAD: setReg(EAX, sz, load(sb + r[ESI], sz)); r[ESI] += step; return true;
            case 0xA6:
            case 0xA7:
                alu(7, load(sb + r[ESI], sz), load(db + r[EDI], sz), sz);
                r[ESI] += step;
                r[EDI] += step;
                return rep == 0xF3 ? flag(ZF) : !flag(ZF);
            case 0xAE:
            case 0xAF:
                alu(7, getReg(EAX, sz), load(db + r[EDI], sz), sz);
                r[EDI] += step;
                return rep == 0xF3 ? flag(ZF) : !flag(ZF);
        }
        return false;
    };
    if (!rep) {
        once();
        return true;
    }
    while (r[ECX] && ok() && !mem.fault()) {
        r[ECX]--;
        if (!once()) break;
    }
    return true;
}

bool Cpu::twoByte(int os) {
    const uint8_t op = fetch8();
    if (op >= 0x80 && op <= 0x8F) {
        const int32_t rel = os == 16 ? int16_t(fetch16()) : int32_t(fetch32());
        if (cond(op & 0xF)) eip += rel;
        return true;
    }
    if (op >= 0x90 && op <= 0x9F) {
        const Modrm m = modrm();
        wrm(m, 8, cond(op & 0xF) ? 1 : 0);
        return true;
    }
    if (op >= 0xC8 && op <= 0xCF) {
        const uint32_t v = r[op - 0xC8];
        r[op - 0xC8] = (v >> 24) | ((v >> 8) & 0xFF00) | ((v << 8) & 0xFF0000) | (v << 24);
        return true;
    }
    switch (op) {
        case 0xB2: case 0xB4: case 0xB5: {  // lss / lfs / lgs
            const Modrm m = modrm();
            if (m.isReg) return fail("lxs con registro"), false;
            setReg(m.reg, os, load(m.addr, os));
            setSreg(op == 0xB2 ? SS_ : op == 0xB4 ? FS_ : GS_, mem.r16(m.addr + os / 8));
            return true;
        }
        case 0xA0: case 0xA8: push(sreg[op == 0xA0 ? 4 : 5]); return true;
        case 0xA1: case 0xA9: setSreg(op == 0xA1 ? FS_ : GS_, uint16_t(pop())); return true;
        case 0xB6: case 0xB7: case 0xBE: case 0xBF: {
            const Modrm m = modrm();
            const int ssz = (op & 1) ? 16 : 8;
            uint32_t v = rdm(m, ssz);
            if (op >= 0xBE) v = uint32_t(sext(v, ssz));
            setReg(m.reg, os, v);
            return true;
        }
        case 0xAF: {
            const Modrm m = modrm();
            const int64_t p = int64_t(sext(getReg(m.reg, os), os)) * sext(rdm(m, os), os);
            const uint32_t res = uint32_t(p) & maskOf(os);
            setReg(m.reg, os, res);
            const bool over = p != sext(res, os);
            setFlag(CF, over);
            setFlag(OF, over);
            return true;
        }
        case 0xA3: case 0xAB: case 0xB3: case 0xBB: case 0xBA: {
            const Modrm m = modrm();
            int kind;
            uint32_t bit;
            if (op == 0xBA) {
                kind = m.reg - 4;
                bit = fetch8();
            } else {
                kind = op == 0xA3 ? 0 : op == 0xAB ? 1 : op == 0xB3 ? 2 : 3;
                bit = getReg(m.reg, os);
            }
            Modrm t = m;
            if (!m.isReg && op != 0xBA) {  // bit offset may address beyond the operand
                t.addr += (int32_t(bit) >> 5) * 4;
            }
            bit &= os - 1;
            const uint32_t v = rdm(t, os);
            setFlag(CF, (v >> bit) & 1);
            if (kind == 1) wrm(t, os, v | (1u << bit));
            if (kind == 2) wrm(t, os, v & ~(1u << bit));
            if (kind == 3) wrm(t, os, v ^ (1u << bit));
            if (kind < 0) return fail("bt non valido"), false;
            return true;
        }
        case 0xBC: case 0xBD: {
            const Modrm m = modrm();
            const uint32_t v = rdm(m, os);
            setFlag(ZF, v == 0);
            if (v) {
                int i;
                if (op == 0xBC)
                    for (i = 0; !((v >> i) & 1); i++) {}
                else
                    for (i = os - 1; !((v >> i) & 1); i--) {}
                setReg(m.reg, os, uint32_t(i));
            }
            return true;
        }
        case 0xA4: case 0xA5: case 0xAC: case 0xAD: {
            const Modrm m = modrm();
            const uint32_t count = (op & 1 ? getReg(ECX, 8) : fetch8()) & 0x1F;
            if (!count) return true;
            const uint64_t dst = rdm(m, os), src = getReg(m.reg, os);
            uint32_t res;
            if (op <= 0xA5) {  // shld
                const uint64_t comb = (dst << os) | src;
                res = uint32_t((comb << count) >> os) & maskOf(os);
                setFlag(CF, (dst >> (os - count)) & 1);
            } else {  // shrd
                const uint64_t comb = (src << os) | dst;
                res = uint32_t(comb >> count) & maskOf(os);
                setFlag(CF, (dst >> (count - 1)) & 1);
            }
            setSZP(res, os);
            wrm(m, os, res);
            return true;
        }
    }
    char buf[48];
    std::snprintf(buf, sizeof buf, "istruzione non gestita 0F %02X", op);
    fail(buf);
    return false;
}

// ---------------------------------------------------------------- x87

void Cpu::fpush(double v) {
    top = (top - 1) & 7;
    st[top] = v;
}
double Cpu::fpop() {
    const double v = st[top];
    top = (top + 1) & 7;
    return v;
}
void Cpu::fcompare(double a, double b) {
    fpuStatus &= ~0x4500;
    if (std::isnan(a) || std::isnan(b))
        fpuStatus |= 0x4500;
    else if (a < b)
        fpuStatus |= 0x0100;
    else if (a == b)
        fpuStatus |= 0x4000;
}
double Cpu::fround(double v) const {
    switch ((fpuControl >> 10) & 3) {
        case 0: return std::nearbyint(v);  // host default: round to nearest even
        case 1: return std::floor(v);
        case 2: return std::ceil(v);
        default: return std::trunc(v);
    }
}

static double fromExtended(const uint8_t* p) {
    uint64_t mant;
    std::memcpy(&mant, p, 8);
    const uint16_t se = uint16_t(p[8] | (p[9] << 8));
    const int e = se & 0x7FFF;
    if (!e && !mant) return (se & 0x8000) ? -0.0 : 0.0;
    const double v = std::ldexp(double(mant), e - 16383 - 63);
    return (se & 0x8000) ? -v : v;
}
static void toExtended(double v, uint8_t* p) {
    std::memset(p, 0, 10);
    if (v == 0) {
        if (std::signbit(v)) p[9] = 0x80;
        return;
    }
    int e;
    const double m = std::frexp(std::fabs(v), &e);  // m in [0.5, 1)
    const uint64_t mant = uint64_t(std::ldexp(m, 64));
    std::memcpy(p, &mant, 8);
    const uint16_t se = uint16_t((e - 1 + 16383) | (v < 0 ? 0x8000 : 0));
    p[8] = uint8_t(se);
    p[9] = uint8_t(se >> 8);
}

bool Cpu::fpu(uint8_t op) {
    const Modrm m = modrm();
    const int grp = op - 0xD8;
    if (!m.isReg) {
        const uint32_t a = m.addr;
        auto arith = [&](double v) {
            double& s0 = ST(0);
            switch (m.reg) {
                case 0: s0 += v; break;
                case 1: s0 *= v; break;
                case 2: fcompare(s0, v); break;
                case 3: fcompare(s0, v); fpop(); break;
                case 4: s0 -= v; break;
                case 5: s0 = v - s0; break;
                case 6: s0 /= v; break;
                case 7: s0 = v / s0; break;
            }
        };
        auto f32 = [&]() { uint32_t b = mem.r32(a); float f; std::memcpy(&f, &b, 4); return double(f); };
        auto f64 = [&]() { uint64_t b = mem.r64(a); double f; std::memcpy(&f, &b, 8); return f; };
        auto s32 = [&](double v) { float f = float(v); uint32_t b; std::memcpy(&b, &f, 4); mem.w32(a, b); };
        auto s64 = [&](double v) { uint64_t b; std::memcpy(&b, &v, 8); mem.w64(a, b); };
        switch (grp) {
            case 0: arith(f32()); return true;
            case 2: arith(double(int32_t(mem.r32(a)))); return true;
            case 4: arith(f64()); return true;
            case 6: arith(double(int16_t(mem.r16(a)))); return true;
            case 1:
                switch (m.reg) {
                    case 0: fpush(f32()); return true;
                    case 2: s32(ST(0)); return true;
                    case 3: s32(fpop()); return true;
                    case 5: fpuControl = mem.r16(a); return true;
                    case 7: mem.w16(a, fpuControl); return true;
                }
                break;
            case 3:
                switch (m.reg) {
                    case 0: fpush(double(int32_t(mem.r32(a)))); return true;
                    case 2: mem.w32(a, uint32_t(int32_t(fround(ST(0))))); return true;
                    case 3: mem.w32(a, uint32_t(int32_t(fround(fpop())))); return true;
                    case 5: {
                        uint8_t b[10] = {};
                        mem.read(a, b, 10);
                        fpush(fromExtended(b));
                        return true;
                    }
                    case 7: {
                        uint8_t b[10];
                        toExtended(fpop(), b);
                        mem.write(a, b, 10);
                        return true;
                    }
                }
                break;
            case 5:
                switch (m.reg) {
                    case 0: fpush(f64()); return true;
                    case 2: s64(ST(0)); return true;
                    case 3: s64(fpop()); return true;
                    case 7: mem.w16(a, uint16_t((fpuStatus & ~0x3800) | (top << 11))); return true;
                }
                break;
            case 7:
                switch (m.reg) {
                    case 0: fpush(double(int16_t(mem.r16(a)))); return true;
                    case 2: mem.w16(a, uint16_t(int16_t(fround(ST(0))))); return true;
                    case 3: mem.w16(a, uint16_t(int16_t(fround(fpop())))); return true;
                    case 5: fpush(double(int64_t(mem.r64(a)))); return true;
                    case 7: mem.w64(a, uint64_t(int64_t(fround(fpop())))); return true;
                }
                break;
        }
    } else {
        const int i = m.rm;
        const uint8_t code = uint8_t(0xC0 | (m.reg << 3) | m.rm);
        switch (grp) {
            case 0: {  // st0 = st0 op st(i)
                double& s0 = ST(0);
                const double v = ST(i);
                switch (m.reg) {
                    case 0: s0 += v; return true;
                    case 1: s0 *= v; return true;
                    case 2: fcompare(s0, v); return true;
                    case 3: fcompare(s0, v); fpop(); return true;
                    case 4: s0 -= v; return true;
                    case 5: s0 = v - s0; return true;
                    case 6: s0 /= v; return true;
                    case 7: s0 = v / s0; return true;
                }
                break;
            }
            case 1:
                if (m.reg == 0) { const double v = ST(i); fpush(v); return true; }
                if (m.reg == 1) { std::swap(ST(0), ST(i)); return true; }
                switch (code) {
                    case 0xD0: return true;
                    case 0xE0: ST(0) = -ST(0); return true;
                    case 0xE1: ST(0) = std::fabs(ST(0)); return true;
                    case 0xE4: fcompare(ST(0), 0.0); return true;
                    case 0xE8: fpush(1.0); return true;
                    case 0xE9: fpush(std::log2(10.0)); return true;
                    case 0xEA: fpush(std::log2(std::exp(1.0))); return true;
                    case 0xEB: fpush(3.14159265358979323846); return true;
                    case 0xEC: fpush(std::log10(2.0)); return true;
                    case 0xED: fpush(std::log(2.0)); return true;
                    case 0xEE: fpush(0.0); return true;
                    case 0xF0: ST(0) = std::exp2(ST(0)) - 1; return true;
                    case 0xF1: { const double x = fpop(); ST(0) = ST(0) * std::log2(x); return true; }
                    case 0xF2: ST(0) = std::tan(ST(0)); fpush(1.0); fpuStatus &= ~0x0400; return true;
                    case 0xF3: { const double x = fpop(); ST(0) = std::atan2(ST(0), x); return true; }
                    case 0xF8: case 0xF5: {
                        const double q = ST(0) / ST(1);
                        ST(0) = ST(0) - ST(1) * (code == 0xF8 ? std::trunc(q) : std::nearbyint(q));
                        fpuStatus &= ~0x0400;
                        return true;
                    }
                    case 0xFA: ST(0) = std::sqrt(ST(0)); return true;
                    case 0xFB: { const double x = ST(0); ST(0) = std::sin(x); fpush(std::cos(x)); fpuStatus &= ~0x0400; return true; }
                    case 0xFC: ST(0) = fround(ST(0)); return true;
                    case 0xFD: ST(0) = std::ldexp(ST(0), int(std::trunc(ST(1)))); return true;
                    case 0xFE: ST(0) = std::sin(ST(0)); fpuStatus &= ~0x0400; return true;
                    case 0xFF: ST(0) = std::cos(ST(0)); fpuStatus &= ~0x0400; return true;
                }
                break;
            case 2:
                if (code == 0xE9) { fcompare(ST(0), ST(1)); fpop(); fpop(); return true; }
                break;
            case 3:
                if (code == 0xE2) { fpuStatus &= 0x7F00; return true; }
                if (code == 0xE3) { fpuStatus = 0; fpuControl = 0x37F; top = 0; return true; }
                break;
            case 4:
            case 6: {  // st(i) = st(i) op st0, DE pops
                double& d = ST(i);
                const double s = ST(0);
                switch (m.reg) {
                    case 0: d += s; break;
                    case 1: d *= s; break;
                    case 2: fcompare(s, d); break;
                    case 3: fcompare(s, d); if (grp == 6) fpop(); break;  // DE D9 = fcompp
                    case 4: d = s - d; break;  // fsubr
                    case 5: d -= s; break;     // fsub
                    case 6: d = s / d; break;  // fdivr
                    case 7: d /= s; break;     // fdiv
                }
                if (grp == 6) fpop();
                return true;
            }
            case 5:
                switch (m.reg) {
                    case 0: return true;  // ffree
                    case 2: ST(i) = ST(0); return true;
                    case 3: ST(i) = ST(0); fpop(); return true;
                    case 4: fcompare(ST(0), ST(i)); return true;
                    case 5: fcompare(ST(0), ST(i)); fpop(); return true;
                }
                break;
            case 7:
                if (code == 0xE0) { setReg(EAX, 16, uint32_t((fpuStatus & ~0x3800) | (top << 11))); return true; }
                break;
        }
    }
    char buf[48];
    std::snprintf(buf, sizeof buf, "x87 non gestita %02X /%d mod %d", op, m.reg, m.mod);
    fail(buf);
    return false;
}

// ---------------------------------------------------------------- main loop

bool Cpu::step() {
    insnStart_ = eip;
    if (eip < hookBits_.size() && hookBits_[eip]) {
        const HookEntry& h = hooks_[eip];
        h.fn(*this);
        if (!ok()) return false;
        eip = pop();
        r[ESP] += uint32_t(h.pop);
        return true;
    }
    if (trace) trace(*this);
    steps++;
    int os = 32, rep = 0;
    segOverride_ = -1;
    uint8_t op;
    for (;;) {
        op = fetch8();
        if (op == 0x66)
            os = 16;
        else if (op == 0xF2 || op == 0xF3)
            rep = op;
        else if (op == 0x26)
            segOverride_ = ES_;
        else if (op == 0x2E)
            segOverride_ = CS_;
        else if (op == 0x36)
            segOverride_ = SS_;
        else if (op == 0x3E)
            segOverride_ = DS_;
        else if (op == 0x64)
            segOverride_ = FS_;
        else if (op == 0x65)
            segOverride_ = GS_;
        else if (op == 0xF0)
            continue;
        else if (op == 0x67)
            return fail("prefisso di indirizzo a 16 bit non gestito"), false;
        else
            break;
    }

    if (op < 0x40 && (op & 7) < 6) {  // ALU
        const int aop = op >> 3;
        const int kind = op & 7;
        if (kind < 4) {
            const Modrm m = modrm();
            const int sz = (kind & 1) ? os : 8;
            if (kind < 2) {
                const uint32_t res = alu(aop, rdm(m, sz), getReg(m.reg, sz), sz);
                if (aop != 7) wrm(m, sz, res);
            } else {
                const uint32_t res = alu(aop, getReg(m.reg, sz), rdm(m, sz), sz);
                if (aop != 7) setReg(m.reg, sz, res);
            }
        } else {
            const int sz = kind == 4 ? 8 : os;
            const uint32_t imm = sz == 8 ? fetch8() : sz == 16 ? fetch16() : fetch32();
            const uint32_t res = alu(aop, getReg(EAX, sz), imm, sz);
            if (aop != 7) setReg(EAX, sz, res);
        }
        return ok() && !mem.fault();
    }

    switch (op) {
        case 0x06: push(sreg[0]); break;
        case 0x07: setSreg(ES_, uint16_t(pop())); break;
        case 0x0E: push(sreg[1]); break;
        case 0x16: push(sreg[2]); break;
        case 0x17: setSreg(SS_, uint16_t(pop())); break;
        case 0x1E: push(sreg[3]); break;
        case 0x1F: setSreg(DS_, uint16_t(pop())); break;
        case 0x0F: twoByte(os); break;
        case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45: case 0x46: case 0x47:
        case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x4D: case 0x4E: case 0x4F: {
            const int i = op & 7;
            const bool c = flag(CF);
            setReg(i, os, alu(op < 0x48 ? 0 : 5, getReg(i, os), 1, os));
            setFlag(CF, c);
            break;
        }
        case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57:
            if (os == 16) {
                r[ESP] -= 2;
                mem.w16(r[ESP], uint16_t(r[op & 7]));
            } else {
                push(r[op & 7]);
            }
            break;
        case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F:
            if (os == 16) {
                setReg(op & 7, 16, mem.r16(r[ESP]));
                r[ESP] += 2;
            } else {
                r[op & 7] = pop();
            }
            break;
        case 0x60: {
            const uint32_t sp = r[ESP];
            for (int i = 0; i < 8; i++) push(i == ESP ? sp : r[i]);
            break;
        }
        case 0x61:
            for (int i = 7; i >= 0; i--) {
                const uint32_t v = pop();
                if (i != ESP) r[i] = v;
            }
            break;
        case 0x68: push(os == 16 ? fetch16() : fetch32()); break;
        case 0x6A: push(uint32_t(int32_t(int8_t(fetch8())))); break;
        case 0x69: case 0x6B: {
            const Modrm m = modrm();
            const int32_t imm = op == 0x6B ? int8_t(fetch8()) : (os == 16 ? int16_t(fetch16()) : int32_t(fetch32()));
            const int64_t p = int64_t(sext(rdm(m, os), os)) * imm;
            const uint32_t res = uint32_t(p) & maskOf(os);
            setReg(m.reg, os, res);
            const bool over = p != sext(res, os);
            setFlag(CF, over);
            setFlag(OF, over);
            break;
        }
        case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
        case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
            const int8_t rel = int8_t(fetch8());
            if (cond(op & 0xF)) eip += rel;
            break;
        }
        case 0x80: case 0x81: case 0x82: case 0x83: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            uint32_t imm;
            if (op == 0x83)
                imm = uint32_t(int32_t(int8_t(fetch8())));
            else
                imm = sz == 8 ? fetch8() : sz == 16 ? fetch16() : fetch32();
            const uint32_t res = alu(m.reg, rdm(m, sz), imm, sz);
            if (m.reg != 7) wrm(m, sz, res);
            break;
        }
        case 0x84: case 0x85: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            alu(4, rdm(m, sz), getReg(m.reg, sz), sz);
            break;
        }
        case 0x86: case 0x87: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            const uint32_t a = rdm(m, sz), b = getReg(m.reg, sz);
            wrm(m, sz, b);
            setReg(m.reg, sz, a);
            break;
        }
        case 0x88: case 0x89: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            wrm(m, sz, getReg(m.reg, sz));
            break;
        }
        case 0x8A: case 0x8B: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            setReg(m.reg, sz, rdm(m, sz));
            break;
        }
        case 0x8C: {
            const Modrm m = modrm();
            wrm(m, m.isReg ? os : 16, sreg[m.reg % 6]);
            break;
        }
        case 0x8D: {
            const Modrm m = modrm();
            if (m.isReg) return fail("lea con registro"), false;
            setReg(m.reg, os, m.off);
            break;
        }
        case 0x8E: {
            const Modrm m = modrm();
            setSreg(m.reg % 6, uint16_t(rdm(m, 16)));
            break;
        }
        case 0x8F: {
            const uint32_t v = pop();
            const Modrm m = modrm();  // address computed after the pop
            wrm(m, os, v);
            break;
        }
        case 0x90: break;
        case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
            const uint32_t a = getReg(EAX, os), b = getReg(op & 7, os);
            setReg(EAX, os, b);
            setReg(op & 7, os, a);
            break;
        }
        case 0x98:
            if (os == 16)
                setReg(EAX, 16, uint32_t(int8_t(r[EAX])));
            else
                r[EAX] = uint32_t(int32_t(int16_t(r[EAX])));
            break;
        case 0x99:
            if (os == 16)
                setReg(EDX, 16, (r[EAX] & 0x8000) ? 0xFFFF : 0);
            else
                r[EDX] = (r[EAX] & 0x80000000u) ? 0xFFFFFFFFu : 0;
            break;
        case 0x9B: break;  // fwait
        case 0x9C: push(flags); break;
        case 0x9D: flags = (pop() & 0x00244FD5) | 0x2; break;
        case 0x9E: flags = (flags & ~0xD5u) | ((r[EAX] >> 8) & 0xD5) | 2; break;
        case 0x9F: setReg(4, 8, (flags & 0xD5) | 2); break;
        case 0xA0: case 0xA1: case 0xA2: case 0xA3: {
            const uint32_t a = fetch32() + dataBase();
            const int sz = (op & 1) ? os : 8;
            if (op < 0xA2)
                setReg(EAX, sz, load(a, sz));
            else
                store(a, sz, getReg(EAX, sz));
            break;
        }
        case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB:
        case 0xAC: case 0xAD: case 0xAE: case 0xAF:
            string(op, os, rep);
            break;
        case 0xA8: alu(4, getReg(EAX, 8), fetch8(), 8); break;
        case 0xA9: alu(4, getReg(EAX, os), os == 16 ? fetch16() : fetch32(), os); break;
        case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
            setReg(op & 7, 8, fetch8());
            break;
        case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF:
            setReg(op & 7, os, os == 16 ? fetch16() : fetch32());
            break;
        case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            const uint32_t count = op <= 0xC1 ? fetch8() : op <= 0xD1 ? 1 : getReg(ECX, 8);
            wrm(m, sz, shift(m.reg, rdm(m, sz), count, sz));
            break;
        }
        case 0xC2: {
            const uint16_t n = fetch16();
            eip = pop();
            r[ESP] += n;
            break;
        }
        case 0xC3: eip = pop(); break;
        case 0xC4: case 0xC5: {  // les / lds
            const Modrm m = modrm();
            if (m.isReg) return fail("les/lds con registro"), false;
            setReg(m.reg, os, load(m.addr, os));
            setSreg(op == 0xC4 ? ES_ : DS_, mem.r16(m.addr + os / 8));
            break;
        }
        case 0xC6: case 0xC7: {
            const Modrm m = modrm();
            const int sz = (op & 1) ? os : 8;
            wrm(m, sz, sz == 8 ? fetch8() : sz == 16 ? fetch16() : fetch32());
            break;
        }
        case 0xC8: {
            const uint16_t size = fetch16();
            const uint8_t level = fetch8();
            if (level) return fail("enter con livello non gestito"), false;
            push(r[EBP]);
            r[EBP] = r[ESP];
            r[ESP] -= size;
            break;
        }
        case 0xC9:
            r[ESP] = r[EBP];
            r[EBP] = pop();
            break;
        case 0xCA: case 0xCB: {
            const uint16_t n = op == 0xCA ? fetch16() : 0;
            eip = pop();
            setSreg(CS_, uint16_t(pop()));
            r[ESP] += n;
            break;
        }
        case 0xCF:
            eip = pop();
            setSreg(CS_, uint16_t(pop()));
            flags = (pop() & 0x00244FD5) | 0x2;
            break;
        case 0x9A: case 0xEA: {
            const uint32_t off = fetch32();
            const uint16_t sel = fetch16();
            if (op == 0x9A) {
                push(sreg[CS_]);
                push(eip);
            }
            setSreg(CS_, sel);
            eip = off;
            break;
        }
        case 0xCC: return fail("int3"), false;
        case 0xCD: {
            const int n = fetch8();
            if (!onInt || !onInt(*this, n)) {
                char buf[40];
                std::snprintf(buf, sizeof buf, "int %02Xh non gestito (ax=%04X)", n, r[EAX] & 0xFFFF);
                return fail(buf), false;
            }
            break;
        }
        case 0xD8: case 0xD9: case 0xDA: case 0xDB: case 0xDC: case 0xDD: case 0xDE: case 0xDF:
            fpu(op);
            break;
        case 0xE0: case 0xE1: case 0xE2: {
            const int8_t rel = int8_t(fetch8());
            r[ECX]--;
            const bool go = r[ECX] != 0 && (op == 0xE2 || (op == 0xE1 ? flag(ZF) : !flag(ZF)));
            if (go) eip += rel;
            break;
        }
        case 0xE3: {
            const int8_t rel = int8_t(fetch8());
            if (r[ECX] == 0) eip += rel;
            break;
        }
        case 0xE4: case 0xE5: case 0xE6: case 0xE7: case 0xEC: case 0xED: case 0xEE: case 0xEF: {
            const uint16_t port = op <= 0xE7 ? fetch8() : uint16_t(r[EDX]);
            const int sz = (op & 1) ? os : 8;
            const bool write = (op & 2) != 0;
            const uint32_t v = onIO ? onIO(*this, port, sz, write, getReg(EAX, sz)) : 0;
            if (!write) setReg(EAX, sz, v);
            break;
        }
        case 0xE8: {
            const int32_t rel = int32_t(fetch32());
            push(eip);
            eip += rel;
            break;
        }
        case 0xE9: eip += int32_t(fetch32()); break;
        case 0xEB: eip += int8_t(fetch8()); break;
        case 0xF4: return fail("hlt"), false;
        case 0xF5: setFlag(CF, !flag(CF)); break;
        case 0xF6: group3(modrm(), 8); break;
        case 0xF7: group3(modrm(), os); break;
        case 0xF8: setFlag(CF, false); break;
        case 0xF9: setFlag(CF, true); break;
        case 0xFA: setFlag(9, false); break;  // cli
        case 0xFB: setFlag(9, true); break;   // sti
        case 0xFC: setFlag(DF, false); break;
        case 0xFD: setFlag(DF, true); break;
        case 0xFE: case 0xFF: {
            const Modrm m = modrm();
            const int sz = op == 0xFE ? 8 : os;
            switch (m.reg) {
                case 0:
                case 1: {
                    const bool c = flag(CF);
                    wrm(m, sz, alu(m.reg == 0 ? 0 : 5, rdm(m, sz), 1, sz));
                    setFlag(CF, c);
                    break;
                }
                case 2: {
                    const uint32_t target = rdm(m, 32);
                    push(eip);
                    eip = target;
                    break;
                }
                case 4: eip = rdm(m, 32); break;
                case 6: push(rdm(m, os)); break;
                case 3:
                case 5: {  // far call / jmp through a 16:32 pointer (flat: the selector is kept only)
                    if (m.isReg) return fail("call/jmp far con registro"), false;
                    const uint32_t off = mem.r32(m.addr);
                    const uint16_t sel = mem.r16(m.addr + 4);
                    if (m.reg == 3) {
                        push(sreg[CS_]);
                        push(eip);
                    }
                    setSreg(CS_, sel);
                    eip = off;
                    break;
                }
                default: return fail("FF/7 non valido"), false;
            }
            break;
        }
        default: {
            char buf[48];
            std::snprintf(buf, sizeof buf, "istruzione non gestita %02X", op);
            return fail(buf), false;
        }
    }
    if (mem.fault()) {
        char buf[64];
        std::snprintf(buf, sizeof buf, "accesso a memoria non valida %08X", mem.faultAddress());
        fail(buf);
    }
    return ok();
}

void Cpu::interrupt(uint16_t sel, uint32_t handler) {
    push(flags);
    push(sreg[CS_]);
    push(eip);
    setFlag(9, false);  // IF
    setSreg(CS_, sel);
    eip = handler;
}

uint32_t Cpu::call(uint32_t addr, uint32_t a, uint32_t d, uint32_t b, uint32_t c) {
    r[EAX] = a;
    r[EDX] = d;
    r[EBX] = b;
    r[ECX] = c;
    push(kReturnMagic);
    eip = addr;
    const uint64_t limit = steps + maxSteps;
    while (eip != kReturnMagic && ok()) {
        if (!step()) break;
        if (steps > limit) fail("troppe istruzioni (ciclo infinito?)");
    }
    return r[EAX];
}

// ---------------------------------------------------------------- save states

void Cpu::save(StateWriter& w) const {
    w.bytes(r, sizeof r);
    w.put(eip);
    w.put(flags);
    w.bytes(sreg, sizeof sreg);
    w.bytes(st, sizeof st);
    w.put(top);
    w.put(fpuStatus);
    w.put(fpuControl);
    w.put(steps);
    w.put(uint32_t(selectors_.size()));
    for (const auto& s : selectors_) {
        w.put(s.first);
        w.put(s.second);
    }
}

bool Cpu::load(StateReader& rd) {
    rd.bytes(r, sizeof r);
    rd.get(eip);
    rd.get(flags);
    rd.bytes(sreg, sizeof sreg);
    rd.bytes(st, sizeof st);
    rd.get(top);
    rd.get(fpuStatus);
    rd.get(fpuControl);
    rd.get(steps);
    selectors_.clear();
    const uint32_t n = rd.get<uint32_t>();
    for (uint32_t i = 0; i < n && rd.ok(); i++) {
        const uint16_t sel = rd.get<uint16_t>();
        selectors_[sel] = rd.get<uint32_t>();
    }
    if (!rd.ok()) return false;
    for (int i = 0; i < 6; i++) segBase_[i] = selectorBase(sreg[i]);
    segOverride_ = -1;
    error_.clear();
    return true;
}
