#include "sprite.h"

bool SpriteReader::full(int w, int h, Sprite& s) {
    s = Sprite();
    const size_t n = size_t(w) * h;
    if (remaining() < n * 2) return false;
    s.w = w;
    s.h = h;
    s.px.resize(n);
    for (size_t i = 0; i < n; i++) s.px[i] = rd16(&d_[pos_ + 2 * i]);
    s.mask.assign(n, 1);
    pos_ += n * 2;
    return true;
}

bool SpriteReader::masked(int w, int h, Sprite& s) {
    s = Sprite();
    if (remaining() < 8) return false;
    const uint32_t n = rd32(&d_[pos_]);
    if (pos_ + 4 + size_t(n) * 2 + 4 > d_.size()) return false;
    const uint8_t* px = &d_[pos_ + 4];
    pos_ += 4 + size_t(n) * 2;
    const uint32_t m = rd32(&d_[pos_]);
    if (pos_ + 4 + m > d_.size()) return false;
    const uint8_t* runs = &d_[pos_ + 4];
    pos_ += 4 + (m / 2) * 2;
    if (n == 0 || w == 0) return true;

    std::vector<uint16_t> img;
    std::vector<uint8_t> msk;
    int rows = 0;
    size_t p = 0, i = 0;
    while (i < m && (rows < h || p < n)) {
        const size_t row = img.size();
        img.resize(row + w, 0);
        msk.resize(row + w, 0);
        int col = 0;
        bool draw = false;
        while (col < w && i < m) {
            const int k = runs[i++];
            if (draw) {
                if (col + k > w || p + k > n) return false;
                for (int j = 0; j < k; j++) {
                    img[row + col + j] = rd16(px + 2 * (p + j));
                    msk[row + col + j] = 1;
                }
                p += k;
            }
            col += k;
            draw = !draw;
        }
        if (col < w) {  // trailing padding, not a row
            img.resize(row);
            msk.resize(row);
            break;
        }
        if (col != w) return false;
        rows++;
    }
    if (p != n) return false;
    s.w = w;
    s.h = rows;
    s.px = std::move(img);
    s.mask = std::move(msk);
    return true;
}
