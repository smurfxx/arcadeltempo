#include "unpack.h"

static const uint32_t kMagic = 0xFA57F00Du;

bool isPacked(const Bytes& data) { return data.size() >= 8 && rd32(data.data()) == kMagic; }

bool unpack(const Bytes& data, Bytes& out) {
    out.clear();
    if (!isPacked(data)) return false;
    const uint32_t outSize = rd32(data.data() + 4);
    const uint8_t* src = data.data() + 8;
    const size_t n = data.size() - 8;
    if (n >= outSize) {  // stored
        out.assign(src, src + outSize);
        return true;
    }
    out.reserve(outSize + 32);
    // literals are read forward from the start, 16-bit control words backwards from the end
    size_t pos = 0, end = n;
    int bits = 1;
    uint32_t flags = 0;
    while (pos < end) {
        if (--bits == 0) {
            if (end < 2) return false;
            end -= 2;
            flags = rd16(src + end);
            bits = 16;
        } else {
            flags = (flags << 1) & 0xFFFF;
        }
        if (flags & 0x8000) {
            if (end < 2) return false;
            end -= 2;
            const uint16_t w = rd16(src + end);
            const size_t dist = w >> 4, len = 18 - (w & 0xF);
            if (dist == 0 || dist > out.size()) return false;
            const size_t start = out.size() - dist;
            for (size_t i = 0; i < len; i++) {
                const uint8_t b = out[start + i];  // may overlap the bytes being written
                out.push_back(b);
            }
        } else {
            out.push_back(src[pos++]);
        }
    }
    // entries are padded to 4 bytes: the padding decodes as a few extra bytes
    if (out.size() < outSize) return false;
    out.resize(outSize);
    return true;
}
