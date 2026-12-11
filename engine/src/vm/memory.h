// Flat 32-bit memory of the emulated game code (DOS/4GW flat model).
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "state.h"

class Memory {
public:
    explicit Memory(uint32_t size = 64u << 20) : ram_(size, 0) {}
    uint32_t size() const { return uint32_t(ram_.size()); }
    bool fault() const { return fault_; }
    uint32_t faultAddress() const { return faultAddr_; }
    void clearFault() { fault_ = false; }

    uint8_t* ptr(uint32_t a, uint32_t n) {
        if (uint64_t(a) + n > ram_.size()) {
            setFault(a);
            return nullptr;
        }
        return &ram_[a];
    }
    uint8_t r8(uint32_t a) { return check(a, 1) ? ram_[a] : 0; }
    uint16_t r16(uint32_t a) { return check(a, 2) ? uint16_t(ram_[a] | (ram_[a + 1] << 8)) : 0; }
    uint32_t r32(uint32_t a) {
        if (!check(a, 4)) return 0;
        uint32_t v;
        std::memcpy(&v, &ram_[a], 4);  // the emulator only targets little-endian hosts
        return v;
    }
    uint64_t r64(uint32_t a) { return uint64_t(r32(a)) | (uint64_t(r32(a + 4)) << 32); }
    void w8(uint32_t a, uint8_t v) {
        if (check(a, 1)) ram_[a] = v;
    }
    void w16(uint32_t a, uint16_t v) {
        if (check(a, 2)) {
            ram_[a] = uint8_t(v);
            ram_[a + 1] = uint8_t(v >> 8);
        }
    }
    void w32(uint32_t a, uint32_t v) {
        if (check(a, 4)) std::memcpy(&ram_[a], &v, 4);
    }
    void w64(uint32_t a, uint64_t v) {
        w32(a, uint32_t(v));
        w32(a + 4, uint32_t(v >> 32));
    }
    void write(uint32_t a, const void* src, uint32_t n) {
        if (uint8_t* p = ptr(a, n)) std::memcpy(p, src, n);
    }
    void read(uint32_t a, void* dst, uint32_t n) {
        if (uint8_t* p = ptr(a, n)) std::memcpy(dst, p, n);
    }
    std::string cstr(uint32_t a, size_t max = 4096) {
        std::string s;
        while (s.size() < max) {
            const uint8_t c = r8(a++);
            if (!c || fault_) break;
            s += char(c);
        }
        return s;
    }

    // Save states: 4 KB pages, the empty ones (most of the 64 MB) as one byte.
    void save(StateWriter& w) const {
        const uint32_t kPage = 4096;
        static const uint8_t zero[kPage] = {};
        w.put(size());
        for (uint32_t a = 0; a < size(); a += kPage) {
            const bool empty = std::memcmp(&ram_[a], zero, kPage) == 0;
            w.put(uint8_t(empty ? 0 : 1));
            if (!empty) w.bytes(&ram_[a], kPage);
        }
    }
    bool load(StateReader& r) {
        const uint32_t kPage = 4096;
        if (r.get<uint32_t>() != size()) return false;
        for (uint32_t a = 0; a < size() && r.ok(); a += kPage) {
            if (r.get<uint8_t>()) r.bytes(&ram_[a], kPage);
            else std::memset(&ram_[a], 0, kPage);
        }
        fault_ = false;
        return r.ok();
    }

private:
    bool check(uint32_t a, uint32_t n) {
        // the interrupt vector table is never touched by the game: catches null pointers
        if (a < 0x400 || uint64_t(a) + n > ram_.size()) {
            setFault(a);
            return false;
        }
        return true;
    }
    void setFault(uint32_t a) {
        if (!fault_) faultAddr_ = a;
        fault_ = true;
    }
    std::vector<uint8_t> ram_;
    bool fault_ = false;
    uint32_t faultAddr_ = 0;
};
