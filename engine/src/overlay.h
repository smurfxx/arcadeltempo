// Built-in 5x7 capitals, digits and a few signs: the letters of the overlay (ui/font) when the
// system has no TrueType font it can use. drawMessage is a plain message box drawn with them.
#pragma once

#include <SDL.h>

#include <cctype>
#include <string>

namespace overlay {

// 7 rows of 5 columns, '#' = pixel
inline const char* glyph(char c) {
    switch (std::toupper(static_cast<unsigned char>(c))) {
        case 'A': return " ### #   ##   #######   ##   ##   #";
        case 'B': return "#### #   ##   ##### #   ##   ##### ";
        case 'C': return " ### #   ##    #    #    #   # ### ";
        case 'D': return "#### #   ##   ##   ##   ##   ##### ";
        case 'E': return "######    #    #### #    #    #####";
        case 'F': return "######    #    #### #    #    #    ";
        case 'G': return " ### #   ##    # ####   ##   # ####";
        case 'H': return "#   ##   ##   #######   ##   ##   #";
        case 'I': return " ###   #    #    #    #    #   ### ";
        case 'J': return "  ###   #    #    #    # #  #  ##  ";
        case 'K': return "#   ##  # # #  ##   # #  #  # #   #";
        case 'L': return "#    #    #    #    #    #    #####";
        case 'M': return "#   ### ### # ## # ##   ##   ##   #";
        case 'N': return "#   ###  ## # ##  ###   ##   ##   #";
        case 'O': return " ### #   ##   ##   ##   ##   # ### ";
        case 'P': return "#### #   ##   ##### #    #    #    ";
        case 'Q': return " ### #   ##   ##   ## # ##  #  ## #";
        case 'R': return "#### #   ##   ##### # #  #  # #   #";
        case 'S': return " #####    #     ###     #    ##### ";
        case 'T': return "#####  #    #    #    #    #    #  ";
        case 'U': return "#   ##   ##   ##   ##   ##   # ### ";
        case 'V': return "#   ##   ##   ##   ##   # # #   #  ";
        case 'W': return "#   ##   ##   ## # ## # ## # # # # ";
        case 'X': return "#   ##   # # #   #   # # #   ##   #";
        case 'Y': return "#   ##   # # #   #    #    #    #  ";
        case 'Z': return "#####    #   #   #   #   #    #####";
        case '0': return " ### #   ##  ### # ###  ##   # ### ";
        case '1': return "  #   ##    #    #    #    #   ### ";
        case '2': return " ### #   #    #   #   #   #   #####";
        case '3': return "#####   #   #     #     ##   # ### ";
        case '4': return "   #   ##  # # #  # #####   #    # ";
        case '5': return "######    ####     #    ##   # ### ";
        case '6': return "  ##  #   #    #### #   ##   # ### ";
        case '7': return "#####    #   #   #   #    #    #   ";
        case '8': return " ### #   ##   # ### #   ##   # ### ";
        case '9': return " ### #   ##   # ####    #   #  ##  ";
        case ':': return "       #    #         #    #       ";
        case '-': return "               #####               ";
        case '/': return "    #    #   #   #   #   #    #    ";
        case '.': return "                              #    ";
        case '!': return "  #    #    #    #    #         #  ";
        default: return nullptr;
    }
}

inline int textWidth(const std::string& s, int scale) { return int(s.size()) * 6 * scale - scale; }

inline void drawText(SDL_Renderer* r, int x, int y, int scale, const std::string& s) {
    for (size_t i = 0; i < s.size(); i++) {
        const char* g = glyph(s[i]);
        if (!g) continue;
        for (int row = 0; row < 7; row++)
            for (int col = 0; col < 5; col++)
                if (g[row * 5 + col] == '#') {
                    const SDL_Rect px{x + (int(i) * 6 + col) * scale, y + row * scale, scale, scale};
                    SDL_RenderFillRect(r, &px);
                }
    }
}

// A message in a dark box at the top of the screen (w: logical width).
inline void drawMessage(SDL_Renderer* r, int w, const std::string& s) {
    const int scale = w >= 640 ? 2 : 1;
    const int tw = textWidth(s, scale), pad = 4 * scale;
    const SDL_Rect box{(w - tw) / 2 - pad, 6 * scale, tw + 2 * pad, 7 * scale + 2 * pad};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 190);
    SDL_RenderFillRect(r, &box);
    SDL_SetRenderDrawColor(r, 255, 230, 120, 255);
    drawText(r, box.x + pad, box.y + pad, scale, s);
    SDL_SetRenderDrawColor(r, 0, 0, 0, 255);
}

}  // namespace overlay
