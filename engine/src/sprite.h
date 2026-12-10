// RGB555 sprites of room objects (xxyOB) and room animations (xxyAN).
#pragma once

#include "bytes.h"

struct Sprite {
    int x = 0, y = 0, w = 0, h = 0;
    std::vector<uint16_t> px;   // RGB555, w*h
    std::vector<uint8_t> mask;  // 1 = opaque
    bool empty() const { return w == 0 || h == 0; }
};

// Sequential reader over an OB/AN blob.
class SpriteReader {
public:
    explicit SpriteReader(const Bytes& data) : d_(data) {}
    size_t remaining() const { return d_.size() - pos_; }
    // w*h pixels, all opaque.
    bool full(int w, int h, Sprite& s);
    // u32 n, n pixels, u32 m, m bytes of skip/draw runs per row (starting with skip).
    // Decodes at least h rows, then more while pixels remain. Empty sprite if n == 0.
    bool masked(int w, int h, Sprite& s);

private:
    const Bytes& d_;
    size_t pos_ = 0;
};
