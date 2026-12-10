// Loader for the LE executable AOT.EX_ (DOS/4GW, Watcom C/C++32).
#pragma once

#include <string>
#include <vector>

#include "../bytes.h"
#include "memory.h"

struct LeObject {
    uint32_t base, size;
};

struct LeImage {
    std::vector<LeObject> objects;  // 1: code (0x10000), 2: data + BSS (0x70000)
    uint32_t eip = 0, esp = 0;
    int fixups = 0;
    // Addresses in FORMATS.md are offsets inside the data object; this converts them.
    uint32_t data(uint32_t offset) const { return objects.size() > 1 ? objects[1].base + offset : offset; }
};

// Copies the objects to their link addresses and applies every fixup.
bool loadLE(const Bytes& exe, Memory& mem, LeImage& img, std::string& err);
