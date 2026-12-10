// Little-endian helpers shared by all loaders.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

using Bytes = std::vector<uint8_t>;

inline uint16_t rd16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
inline uint32_t rd32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline int16_t rds16(const uint8_t* p) { return int16_t(rd16(p)); }
inline int32_t rds32(const uint8_t* p) { return int32_t(rd32(p)); }
inline float rdf32(const uint8_t* p) {
    uint32_t v = rd32(p);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
