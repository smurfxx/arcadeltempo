// Text for the in-game overlay. The letters come from a TrueType font already on the system
// (Segoe UI on Windows, DejaVu / Noto on Linux, Roboto on Android), rasterized here from its
// outlines: no font files ship with the program and no font library is needed. Without any
// such font the built-in 5x7 capitals of overlay.h are used.
#pragma once

#include <SDL.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ui {

// One TrueType (glyf outlines) font file: cmap format 4, simple and composite glyphs,
// no hinting, no kerning.
class TrueType {
public:
    bool load(const std::string& path);
    bool ok() const { return unitsPerEm_ > 0; }

    struct Bitmap {
        int w = 0, h = 0;       // coverage, 0..255
        int left = 0, top = 0;  // from the pen position (top: pixels above the baseline)
        std::vector<uint8_t> a;
    };
    Bitmap render(uint32_t codepoint, float px) const;
    float advance(uint32_t codepoint, float px) const;
    float ascent(float px) const { return ascent_ * px / unitsPerEm_; }
    float descent(float px) const { return -descent_ * px / unitsPerEm_; }  // positive
    bool has(uint32_t codepoint) const { return glyphIndex(codepoint) != 0; }

private:
    struct Point {
        float x, y;
        bool on;
    };
    uint16_t glyphIndex(uint32_t cp) const;
    // outline contours of a glyph, in font units
    void outline(uint16_t glyph, std::vector<std::vector<Point>>& contours, int depth = 0) const;
    uint32_t u32(size_t o) const;
    uint16_t u16(size_t o) const;
    int16_t s16(size_t o) const { return int16_t(u16(o)); }

    std::vector<uint8_t> d_;
    size_t glyf_ = 0, loca_ = 0, hmtx_ = 0, cmap4_ = 0;
    int unitsPerEm_ = 0, locaLong_ = 0, numHMetrics_ = 0, numGlyphs_ = 0;
    int ascent_ = 0, descent_ = 0;
};

// Draws strings (UTF-8) with a regular and a bold face; glyph textures are kept per size.
class Text {
public:
    explicit Text(SDL_Renderer* r) : r_(r) {}
    ~Text();
    // looks for the system fonts; false: only the built-in capitals
    bool load();
    bool hasFont() const { return regular_.ok(); }

    int width(const std::string& s, float px, bool bold = false);
    int lineHeight(float px) const { return int(px * 1.38f + 0.5f); }
    // y is the top of the line box (lineHeight tall)
    void draw(int x, int y, const std::string& s, float px, SDL_Color c, bool bold = false);
    std::vector<std::string> wrap(const std::string& s, float px, int maxW, bool bold = false);

private:
    struct Glyph {
        SDL_Texture* tex = nullptr;
        int w = 0, h = 0, left = 0, top = 0;
        float advance = 0;
    };
    const Glyph& glyph(uint32_t cp, int px, bool bold);
    const TrueType& face(bool bold) const { return bold && bold_.ok() ? bold_ : regular_; }

    SDL_Renderer* r_;
    TrueType regular_, bold_;
    std::map<uint64_t, Glyph> cache_;
};

// next code point of a UTF-8 string (invalid bytes come out as themselves)
uint32_t nextCodepoint(const std::string& s, size_t& i);

}  // namespace ui
