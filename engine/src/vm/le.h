// Loader for the LE executable AOT.EX_ (DOS/4GW, Watcom C/C++32).
#pragma once

#include <string>
#include <vector>

#include "../bytes.h"
#include "memory.h"

struct LeObject {
    uint32_t base, size;
    uint32_t link;  // address the object was linked at (0x10000 code, 0x70000 data)
};

struct LeImage {
    std::vector<LeObject> objects;  // 1: code (0x10000), 2: data + BSS (0x70000)
    uint32_t eip = 0, esp = 0;
    int fixups = 0;
    // Code addresses in FORMATS.md are link addresses (0x10000 + offset) and data
    // addresses are offsets inside the data object; these convert them.
    uint32_t code(uint32_t linkAddr) const { return objects[0].base + (linkAddr - objects[0].link); }
    uint32_t data(uint32_t offset) const { return objects[1].base + offset; }
    // inverse of code(), for messages
    uint32_t link(uint32_t va) const { return va - objects[0].base + objects[0].link; }
};

// Copies the objects to their link addresses + shift and applies every fixup.
// The game is loaded above the first megabyte (as DOS/4GW does), which stays
// free for video memory (0xA0000) and DOS buffers.
const uint32_t kLoadShift = 0x01000000;
bool loadLE(const Bytes& exe, Memory& mem, LeImage& img, std::string& err, uint32_t shift = kLoadShift);
