#include "ui/menu.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {

const SDL_Color kPanel{20, 22, 30, 247};
const SDL_Color kBorder{255, 255, 255, 26};
const SDL_Color kText{238, 234, 224, 255};
const SDL_Color kMuted{174, 170, 162, 255};
const SDL_Color kDim{128, 126, 120, 255};
const SDL_Color kAccent{228, 178, 94, 255};
const SDL_Color kHover{255, 255, 255, 20};
const SDL_Color kDanger{226, 104, 88, 255};

SDL_Color alpha(SDL_Color c, float a) { return {c.r, c.g, c.b, Uint8(std::clamp(float(c.a) * a, 0.0f, 255.0f))}; }

bool inside(int x, int y, const SDL_Rect& r) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

const char* kDisclaimerIt =
    "Progetto amatoriale, gratuito e non ufficiale, non affiliato né approvato dai titolari dei diritti del "
    "gioco. Non contiene alcun file del gioco: serve una copia originale di Ark of Time (1997), i cui "
    "contenuti appartengono ai rispettivi proprietari. Il programma è fornito così com'è, senza garanzie.";
const char* kDisclaimerEn =
    "A free, unofficial fan project, not affiliated with or endorsed by the owners of the game. It contains "
    "none of the game's files: an original copy of Ark of Time (1997) is needed, whose contents belong to "
    "their owners. The program is provided as is, without any warranty.";

}  // namespace

Menu::~Menu() {
    for (auto& [r, t] : corners_)
        if (t) SDL_DestroyTexture(t);
}

void Menu::open(Screen s) {
    screen_ = s;
    focus_ = -1;
    armed_ = 0;
    keyboard_ = false;
    if (s == Screen::Welcome) dontShowAgain_ = false;
    if (s == Screen::Pause) page_ = kSave;
    toast_.clear();
}

void Menu::mouseMove(int x, int y) {
    mx_ = x;
    my_ = y;
    moved_ = true;
    keyboard_ = false;
}

void Menu::mouseDown(int x, int y) {
    mouseMove(x, y);
    clicked_ = true;
    clickX_ = x;
    clickY_ = y;
}

void Menu::key(SDL_Scancode k) {
    switch (k) {
        case SDL_SCANCODE_UP: nav_ = 1; break;
        case SDL_SCANCODE_DOWN:
        case SDL_SCANCODE_TAB: nav_ = 2; break;
        case SDL_SCANCODE_LEFT: nav_ = 3; break;
        case SDL_SCANCODE_RIGHT: nav_ = 4; break;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER:
        case SDL_SCANCODE_SPACE:
            enter_ = true;
            if (focus_ < 0) focus_ = defaultFocus_;
            break;
        case SDL_SCANCODE_ESCAPE:
        case SDL_SCANCODE_F12:
            if (screen_ == Screen::Pause) close();
            return;
        default: return;
    }
    keyboard_ = true;
}

// ---------------------------------------------------------------- widgets

Menu::Hit Menu::button(const SDL_Rect& r) {
    Hit h;
    if (!paint_) return h;
    const int id = nextId_++;
    items_.push_back(r);
    h.hot = !keyboard_ && inside(mx_, my_, r);
    if (h.hot && moved_) focus_ = id;
    h.focus = keyboard_ && focus_ == id;
    if ((clicked_ && inside(clickX_, clickY_, r)) || (enter_ && focus_ == id)) {
        h.pressed = true;
        clicked_ = enter_ = false;  // one action per click or key
        focus_ = id;
    }
    return h;
}

void Menu::endFrame() {
    navved_ = false;
    if (nav_ && !items_.empty()) {
        if (focus_ < 0 || focus_ >= int(items_.size())) {
            focus_ = std::clamp(defaultFocus_, 0, int(items_.size()) - 1);
        } else {  // the nearest item in that direction
            const SDL_Rect& f = items_[size_t(focus_)];
            const float fx = f.x + f.w / 2.0f, fy = f.y + f.h / 2.0f;
            int best = -1;
            float bestScore = 1e30f;
            for (int i = 0; i < int(items_.size()); i++) {
                if (i == focus_) continue;
                const SDL_Rect& c = items_[size_t(i)];
                const float dx = c.x + c.w / 2.0f - fx, dy = c.y + c.h / 2.0f - fy;
                const bool vertical = nav_ <= 2;
                const float along = vertical ? (nav_ == 1 ? -dy : dy) : (nav_ == 3 ? -dx : dx);
                if (along <= 1) continue;
                const float score = along + 2.5f * std::fabs(vertical ? dx : dy);
                if (score < bestScore) {
                    bestScore = score;
                    best = i;
                }
            }
            if (best >= 0) focus_ = best;
        }
        navved_ = true;
    }
    moved_ = clicked_ = enter_ = false;
    nav_ = 0;
}

// ---------------------------------------------------------------- drawing

void Menu::fill(const SDL_Rect& r, SDL_Color c) {
    if (!paint_ || r.w <= 0 || r.h <= 0) return;
    SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r_, &r);
}

SDL_Texture* Menu::corner(int radius) {
    auto f = corners_.find(radius);
    if (f != corners_.end()) return f->second;
    std::vector<uint32_t> px(size_t(radius) * radius);
    for (int y = 0; y < radius; y++)
        for (int x = 0; x < radius; x++) {
            const float d = std::hypot(radius - (x + 0.5f), radius - (y + 0.5f));
            const float a = std::clamp(radius - d + 0.5f, 0.0f, 1.0f);
            px[size_t(y) * radius + x] = uint32_t(a * 255.0f + 0.5f) << 24 | 0xFFFFFF;
        }
    SDL_Texture* t = SDL_CreateTexture(r_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, radius, radius);
    if (t) {
        SDL_UpdateTexture(t, nullptr, px.data(), radius * 4);
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    }
    corners_[radius] = t;
    return t;
}

void Menu::round(const SDL_Rect& r, int radius, SDL_Color c) {
    if (!paint_ || r.w <= 0 || r.h <= 0 || c.a == 0) return;
    radius = std::min(radius, std::min(r.w, r.h) / 2);
    if (radius <= 1) {
        fill(r, c);
        return;
    }
    fill({r.x, r.y + radius, r.w, r.h - 2 * radius}, c);
    fill({r.x + radius, r.y, r.w - 2 * radius, radius}, c);
    fill({r.x + radius, r.y + r.h - radius, r.w - 2 * radius, radius}, c);
    SDL_Texture* t = corner(radius);
    if (!t) return;
    SDL_SetTextureColorMod(t, c.r, c.g, c.b);
    SDL_SetTextureAlphaMod(t, c.a);
    const SDL_Rect tl{r.x, r.y, radius, radius}, tr{r.x + r.w - radius, r.y, radius, radius},
        bl{r.x, r.y + r.h - radius, radius, radius}, br{r.x + r.w - radius, r.y + r.h - radius, radius, radius};
    SDL_RenderCopyEx(r_, t, nullptr, &tl, 0, nullptr, SDL_FLIP_NONE);
    SDL_RenderCopyEx(r_, t, nullptr, &tr, 0, nullptr, SDL_FLIP_HORIZONTAL);
    SDL_RenderCopyEx(r_, t, nullptr, &bl, 0, nullptr, SDL_FLIP_VERTICAL);
    SDL_RenderCopyEx(r_, t, nullptr, &br, 0, nullptr, SDL_RendererFlip(SDL_FLIP_HORIZONTAL | SDL_FLIP_VERTICAL));
}

void Menu::frame(const SDL_Rect& r, int radius, int width, SDL_Color c, SDL_Color in) {
    round(r, radius, c);
    round({r.x + width, r.y + width, r.w - 2 * width, r.h - 2 * width}, std::max(0, radius - width), in);
}

void Menu::gradient(const SDL_Rect& r, SDL_Color top, SDL_Color bottom) {
    if (!paint_) return;
#if SDL_VERSION_ATLEAST(2, 0, 18)
    const float x0 = float(r.x), y0 = float(r.y), x1 = float(r.x + r.w), y1 = float(r.y + r.h);
    const SDL_Vertex v[4] = {{{x0, y0}, top, {0, 0}},
                             {{x1, y0}, top, {0, 0}},
                             {{x0, y1}, bottom, {0, 0}},
                             {{x1, y1}, bottom, {0, 0}}};
    const int idx[6] = {0, 1, 2, 2, 1, 3};
    if (SDL_RenderGeometry(r_, nullptr, v, 4, idx, 6) == 0) return;
#endif
    fill(r, bottom);
}

void Menu::shadow(const SDL_Rect& r, int radius, float a) {
    const int k = std::max(1, px(1.6f));
    for (int i = 1; i <= 5; i++)
        round({r.x - i * k, r.y - i * k + px(3), r.w + 2 * i * k, r.h + 2 * i * k}, radius + i * k,
              alpha({0, 0, 0, 16}, a));
}

void Menu::text(int x, int y, const std::string& s, float size, SDL_Color c, bool bold) {
    if (paint_) text_.draw(x, y, s, size * u_, c, bold);
}

int Menu::textW(const std::string& s, float size, bool bold) { return text_.width(s, size * u_, bold); }

int Menu::paragraph(int x, int y, int w, const std::string& s, float size, SDL_Color c, bool bold) {
    const std::vector<std::string> lines = text_.wrap(s, size * u_, w, bold);
    const int lh = lineH(size);
    for (size_t i = 0; i < lines.size(); i++) text(x, y + int(i) * lh, lines[i], size, c, bold);
    return int(lines.size()) * lh;
}

int Menu::keycap(int x, int y, const std::string& label) {
    const float size = 10.5f;
    const int h = px(19), w = std::max(h, textW(label, size, true) + px(12));
    const SDL_Rect cap{x, y, w, h};
    round(cap, px(4), {78, 80, 92, 255});
    round({cap.x, cap.y, cap.w, cap.h - std::max(1, px(2))}, px(4), {56, 58, 68, 255});
    text(x + (w - textW(label, size, true)) / 2, y + (h - std::max(1, px(2)) - lineH(size)) / 2, label, size, kText,
         true);
    return w;
}

int Menu::keys(int x, int y, const std::string& combo) {
    int cx = x;
    size_t p = 0;
    while (p < combo.size()) {
        size_t sp = combo.find(" / ", p);
        if (sp == std::string::npos) sp = combo.size();
        const std::string token = combo.substr(p, sp - p);
        p = sp + 3;
        if (token.empty()) continue;
        if (cx > x) {  // alternatives: "F11 / Alt+Enter"
            text(cx + px(1), y + (px(19) - lineH(11)) / 2, "/", 11, kDim);
            cx += textW("/", 11) + px(6);
        }
        size_t q = 0;
        for (;;) {
            size_t plus = token.find('+', q);
            if (plus == q) plus = token.find('+', q + 1);  // a key named "+"
            const std::string k = token.substr(q, plus == std::string::npos ? std::string::npos : plus - q);
            cx += keycap(cx, y, k);
            if (plus == std::string::npos) break;
            text(cx + px(2), y + (px(19) - lineH(10)) / 2, "+", 10, kDim);
            cx += textW("+", 10) + px(4);
            q = plus + 1;
        }
        cx += px(4);
    }
    return std::max(0, cx - x - px(4));
}

int Menu::keysWidth(const std::string& combo) {
    const bool p = paint_;
    paint_ = false;
    const int w = keys(0, 0, combo);
    paint_ = p;
    return w;
}

bool Menu::pushButton(const SDL_Rect& r, const std::string& label, int style) {
    const Hit h = button(r);
    const bool lit = h.hot || h.focus;
    SDL_Color bg, fg;
    if (style == 1) {
        bg = lit ? SDL_Color{240, 196, 118, 255} : kAccent;
        fg = {30, 24, 14, 255};
    } else if (style == 2) {
        bg = lit ? SDL_Color{238, 124, 108, 255} : SDL_Color{198, 84, 70, 255};
        fg = {255, 246, 240, 255};
    } else {
        bg = lit ? SDL_Color{78, 80, 94, 255} : SDL_Color{56, 58, 70, 255};
        fg = kText;
    }
    const int radius = px(8);
    if (h.focus) round({r.x - px(3), r.y - px(3), r.w + px(6), r.h + px(6)}, radius + px(3), alpha(kAccent, 0.55f));
    round(r, radius, bg);
    const float size = 12.5f;
    text(r.x + (r.w - textW(label, size, true)) / 2, r.y + (r.h - lineH(size)) / 2, label, size, fg, true);
    return h.pressed;
}

bool Menu::toggle(const SDL_Rect& r, bool on) {
    const Hit h = button(r);
    if (h.focus) round({r.x - px(3), r.y - px(3), r.w + px(6), r.h + px(6)}, r.h / 2 + px(3), alpha(kAccent, 0.55f));
    SDL_Color track = on ? kAccent : SDL_Color{255, 255, 255, 46};
    if (h.hot) track = on ? SDL_Color{240, 196, 118, 255} : SDL_Color{255, 255, 255, 70};
    round(r, r.h / 2, track);
    const int d = r.h - px(4);
    const SDL_Rect knob{on ? r.x + r.w - px(2) - d : r.x + px(2), r.y + px(2), d, d};
    round(knob, d / 2, {250, 248, 244, 255});
    return h.pressed;
}

// ---------------------------------------------------------------- screens

void Menu::draw(const SDL_Rect& area, bool game) {
    if (!isOpen()) return;
    u_ = area.h / 480.0f;
    nextId_ = 0;
    items_.clear();
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    if (screen_ == Screen::Welcome) {
        if (game) fill(area, {4, 4, 8, 170});
        else gradient(area, {34, 28, 36, 255}, {8, 8, 12, 255});
        drawWelcome(area);
    } else {
        fill(area, {6, 7, 10, 178});
        drawPause(area);
    }
    endFrame();
    // arrows over the menu on the left choose the page as they pass
    if (screen_ == Screen::Pause && navved_ && focus_ >= 1 && focus_ <= kPages) {
        page_ = Page(focus_ - 1);
        armed_ = 0;
    }
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
}

int Menu::welcomeBody(int x, int y, int w) {
    const int y0 = y;
    text(x, y, "ARK OF TIME", 30, kAccent, true);
    y += lineH(30) - px(4);
    text(x, y, tr("Porting non ufficiale per i sistemi di oggi", "Unofficial port for today's systems"), 13, kMuted);
    y += lineH(13) + px(10);
    fill({x, y, w, std::max(1, px(1))}, kBorder);
    y += px(12);
    y += paragraph(x, y, w, tr(kDisclaimerIt, kDisclaimerEn), 11.5f, kMuted) + px(14);

    text(x, y, tr("COMANDI", "CONTROLS"), 10.5f, kAccent, true);
    y += lineH(10.5f) + px(4);
    struct Row {
        const char* keys;
        const char* it;
        const char* en;
    };
    const Row keyRows[] = {
        {"Mouse", "Muovi il puntatore", "Move the pointer"},
        {host_.italian ? "Clic sinistro" : "Left click", "Cammina, scegli", "Walk, choose"},
        {host_.italian ? "Clic destro" : "Right click", "Interagisci, parla", "Interact, talk"},
        {"Esc", "Salta il filmato", "Skip the movie"},
        {"F1", "Sottotitoli", "Subtitles"},
        {"F11", "Schermo intero", "Full screen"},
        {"F12", "Menu e salvataggi", "Menu and saves"},
        {"Ctrl+S", "Salvataggio rapido", "Quick save"},
    };
    const Row padRows[] = {
        {host_.italian ? "Levette" : "Sticks", "Muovi il puntatore", "Move the pointer"},
        {"A", "Cammina, scegli", "Walk, choose"},
        {"B", "Interagisci, parla", "Interact, talk"},
        {padBack(), "Salta il filmato", "Skip the movie"},
        {"LB", "Sottotitoli", "Subtitles"},
        {"LT", "Puntatore lento", "Slow pointer"},
        {padStart(), "Menu e salvataggi", "Menu and saves"},
        {"RB", "Salvataggio rapido", "Quick save"},
    };
    const Row* rows = host_.gamepad && host_.gamepad() ? padRows : keyRows;
    const int colW = (w - px(16)) / 2, keyW = px(92), rowH = px(26);
    for (int i = 0; i < 8; i++) {
        const int cx = x + (i % 2) * (colW + px(16)), cy = y + (i / 2) * rowH;
        keys(cx, cy, rows[i].keys);
        text(cx + keyW, cy + (px(19) - lineH(11.5f)) / 2, tr(rows[i].it, rows[i].en), 11.5f, kText);
    }
    y += 4 * rowH + px(2);
    y += paragraph(x, y, w,
                   rows == padRows
                       ? (host_.italian ? std::string("Il puntatore compare dopo il filmato iniziale (") + padBack() +
                                              " lo salta) e il primo dialogo."
                                        : std::string("The pointer appears after the opening movie (") + padBack() +
                                              " skips it) and the first dialogue.")
                       : tr("Il puntatore compare dopo il filmato iniziale (Esc lo salta) e il primo dialogo.",
                            "The pointer appears after the opening movie (Esc skips it) and the first dialogue."),
                   10.5f, kDim) +
         px(16);

    // bottom row: "don't show again" on the left, the buttons on the right
    const int bh = px(32);
    const std::string check = tr("Non mostrare più all'avvio", "Don't show at start again");
    const int box = px(16);
    const SDL_Rect checkRect{x - px(4), y + (bh - box) / 2 - px(4), box + px(16) + textW(check, 11.5f), box + px(8)};
    const Hit c = button(checkRect);
    if (c.hot || c.focus) round(checkRect, px(6), kHover);
    const SDL_Rect boxRect{x, y + (bh - box) / 2, box, box};
    if (dontShowAgain_) {
        round(boxRect, px(4), kAccent);
        // check mark: two short strokes
        const int s = std::max(1, px(2));
        for (int i = 0; i < px(4); i++) fill({boxRect.x + px(3) + i, boxRect.y + px(7) + i, s, s}, {30, 24, 14, 255});
        for (int i = 0; i < px(7); i++)
            fill({boxRect.x + px(7) + i, boxRect.y + px(10) - i, s, s}, {30, 24, 14, 255});
    } else {
        frame(boxRect, px(4), std::max(1, px(1.5f)), {255, 255, 255, 110}, {36, 38, 48, 255});
    }
    text(x + box + px(8), y + (bh - lineH(11.5f)) / 2, check, 11.5f, kMuted);
    if (c.pressed) dontShowAgain_ = !dontShowAgain_;

    const std::string play = tr("Gioca", "Play"), quit = tr("Esci", "Quit");
    const int playW = textW(play, 12.5f, true) + px(44), quitW = textW(quit, 12.5f, true) + px(32);
    const SDL_Rect playR{x + w - playW, y, playW, bh}, quitR{playR.x - px(10) - quitW, y, quitW, bh};
    if (pushButton(quitR, quit, 0) && host_.quit) host_.quit();
    if (paint_) defaultFocus_ = nextId_;
    if (pushButton(playR, play, 1)) {
        if (dontShowAgain_ && host_.setWelcomeAtStart) host_.setWelcomeAtStart(false);
        close();
        toast(std::string(menuKeyName()) + tr(": menu, salvataggi e comandi", ": menu, saves and controls"), 5000);
    }
    y += bh;
    return y - y0;
}

void Menu::drawWelcome(const SDL_Rect& area) {
    const int pad = px(26);
    const int cardW = std::min(area.w - px(24), px(520));
    const int w = cardW - 2 * pad;
    paint_ = false;
    const int h = welcomeBody(0, 0, w);
    paint_ = true;
    const SDL_Rect card{area.x + (area.w - cardW) / 2, area.y + std::max(px(8), (area.h - h - 2 * pad) / 2), cardW,
                        h + 2 * pad};
    shadow(card, px(16));
    frame(card, px(16), std::max(1, px(1)), kBorder, kPanel);
    welcomeBody(card.x + pad, card.y + pad, w);
}

void Menu::drawPause(const SDL_Rect& area) {
    const int m = px(22);
    const SDL_Rect side{area.x + m, area.y + m, px(152), area.h - 2 * m};
    const int cx = side.x + side.w + px(12);
    const SDL_Rect content{cx, side.y, area.x + area.w - m - cx, side.h};
    for (const SDL_Rect& p : {side, content}) {
        shadow(p, px(14));
        frame(p, px(14), std::max(1, px(1)), kBorder, kPanel);
    }

    int x = side.x + px(16), y = side.y + px(16);
    text(x, y, "ARK OF TIME", 10, kAccent, true);
    y += lineH(10);
    text(x, y, tr("Pausa", "Paused"), 22, kText, true);
    y += lineH(22) + px(10);
    const char* labels[] = {tr("Riprendi", "Resume"),       tr("Salva partita", "Save game"),
                            tr("Carica partita", "Load game"), tr("Comandi", "Controls"),
                            tr("Opzioni", "Options"),       tr("Informazioni", "About"),
                            tr("Esci dal gioco", "Quit game")};
    defaultFocus_ = 0;
    for (int i = 0; i <= kPages; i++) {
        if (i == kPages) y += px(8);
        const SDL_Rect it{side.x + px(8), y, side.w - px(16), px(30)};
        const Hit h = button(it);
        const bool sel = i > 0 && page_ == i - 1;
        if (h.hot || h.focus) round(it, px(8), kHover);  // also on the open page: the focus must show
        if (sel) round(it, px(8), alpha(kAccent, 0.16f));
        if (h.focus || sel) round({it.x + px(3), it.y + px(8), std::max(2, px(3)), it.h - px(16)}, px(2), kAccent);
        const SDL_Color c = sel ? kAccent : i == kPages ? kDanger : kText;
        text(it.x + px(14), it.y + (it.h - lineH(13)) / 2, labels[i], 13, c, sel);
        if (h.pressed) {
            if (i == 0) {
                close();
                return;
            }
            page_ = Page(i - 1);
            armed_ = 0;
        }
        y += px(32);
    }
    const int fy = side.y + side.h - px(14) - px(19);
    const bool pad = host_.gamepad && host_.gamepad();
    const int kw = keys(x, fy, pad ? "B" : "F12");
    text(x + kw + px(4), fy + (px(19) - lineH(10.5f)) / 2, tr("torna al gioco", "back to the game"), 10.5f, kDim);

    switch (page_) {
        case kSave: pageSlots(content, true); break;
        case kLoad: pageSlots(content, false); break;
        case kControls: pageControls(content); break;
        case kOptions: pageOptions(content); break;
        case kInfo: pageInfo(content); break;
        default: pageQuit(content); break;
    }
}

void Menu::pageSlots(const SDL_Rect& r, bool saving) {
    const int x = r.x + px(20), w = r.w - px(40);
    int y = r.y + px(16);
    text(x, y, saving ? tr("Salva partita", "Save game") : tr("Carica partita", "Load game"), 20, kText, true);
    y += lineH(20);
    text(x, y,
         saving ? tr("Si salva tutto, anche a metà di un filmato o di un dialogo.",
                     "Everything is saved, even in the middle of a movie or a dialogue.")
                : tr("Scegli il punto da cui riprendere.", "Choose where to resume."),
         11, kMuted);
    y += lineH(11) + px(10);

    const int gap = px(10), cardW = (w - 2 * gap) / 3;
    const int labelH = lineH(11) + px(6);
    const int avail = r.y + r.h - px(16) - y;
    int thumbH = (cardW - px(12)) * 3 / 4;
    thumbH = std::min(thumbH, (avail - 2 * gap) / 3 - px(12) - labelH);
    const int thumbW = thumbH * 4 / 3;
    const int cardH = px(6) + thumbH + px(6) + labelH;
    const int quick = host_.quickSlot ? host_.quickSlot() : 0;
    for (int n = 1; n <= 9; n++) {
        const SDL_Rect card{x + ((n - 1) % 3) * (cardW + gap), y + ((n - 1) / 3) * (cardH + gap), cardW, cardH};
        const Hit h = button(card);
        const std::string when = host_.slotWhen ? host_.slotWhen(n) : std::string();
        const bool used = !when.empty(), usable = saving || used;
        const bool lit = usable && (h.hot || h.focus);
        if (lit || h.focus) frame(card, px(10), std::max(2, px(2)), alpha(kAccent, 0.9f), {34, 36, 46, 255});
        else round(card, px(10), {255, 255, 255, 10});

        const SDL_Rect th{card.x + (cardW - thumbW) / 2, card.y + px(6), thumbW, thumbH};
        SDL_Texture* t = used && host_.slotThumb ? host_.slotThumb(n) : nullptr;
        if (t && paint_) {
            SDL_SetTextureAlphaMod(t, usable ? 255 : 120);
            SDL_RenderCopy(r_, t, nullptr, &th);
        } else {
            round(th, px(6), {0, 0, 0, 80});
            const std::string e = used ? "—" : tr("Vuoto", "Empty");
            text(th.x + (th.w - textW(e, 11)) / 2, th.y + (th.h - lineH(11)) / 2, e, 11, kDim);
        }
        if (n == quick) {
            const std::string q = tr("Rapido", "Quick");
            const SDL_Rect pill{th.x + px(5), th.y + px(5), textW(q, 9, true) + px(12), lineH(9) + px(2)};
            round(pill, pill.h / 2, alpha(kAccent, 0.92f));
            text(pill.x + px(6), pill.y + px(1), q, 9, {30, 24, 14, 255}, true);
        }
        if (saving && armed_ == n) {
            fill(th, {0, 0, 0, 175});
            const std::string a = tr("Clic di nuovo per sovrascrivere", "Click again to overwrite");
            const std::vector<std::string> lines = text_.wrap(a, 10.5f * u_, th.w - px(12), true);
            int ly = th.y + (th.h - int(lines.size()) * lineH(10.5f)) / 2;
            for (const std::string& l : lines) {
                text(th.x + (th.w - textW(l, 10.5f, true)) / 2, ly, l, 10.5f, kAccent, true);
                ly += lineH(10.5f);
            }
        }
        const int ly = th.y + th.h + px(5);
        text(card.x + px(8), ly, "Slot " + std::to_string(n), 11, used ? kText : kDim, true);
        if (used) text(card.x + card.w - px(8) - textW(when, 10), ly + px(1), when, 10, kMuted);

        if (h.pressed) {
            if (saving) {
                if (used && armed_ != n) armed_ = n;
                else {
                    armed_ = 0;
                    if (host_.save) host_.save(n);
                }
            } else if (used && host_.load && host_.load(n)) {
                close();
                return;
            }
        } else if (armed_ == n && !h.hot && !h.focus && paint_) {
            armed_ = 0;
        }
    }
}

void Menu::pageControls(const SDL_Rect& r) {
    const int x = r.x + px(20), w = r.w - px(40);
    const bool it = host_.italian;
    int keyW = 0;
    for (const char* k : {it ? "F11 / Alt+Invio" : "F11 / Alt+Enter", it ? "Clic sinistro" : "Left click", "Ctrl+1…9",
                          it ? "Croce direzionale" : "D-pad"})
        keyW = std::max(keyW, keysWidth(k) + px(16));
    int y = r.y + px(16);
    text(x, y, tr("Comandi", "Controls"), 20, kText, true);
    y += lineH(20) + px(4);
    struct Row {
        const char* keys;
        const char* it;
        const char* en;
    };
    auto section = [&](const char* title, const std::vector<Row>& rows) {
        text(x, y, title, 10, kAccent, true);
        y += lineH(10) + px(3);
        for (const Row& row : rows) {
            keys(x, y, row.keys);
            const int h = paragraph(x + keyW, y + (px(19) - lineH(11.5f)) / 2, w - keyW, tr(row.it, row.en), 11.5f, kText);
            y += std::max(px(19), h) + px(6);
        }
        y += px(6);
    };
    if (host_.gamepad && host_.gamepad()) {  // a controller: its buttons (keyboard and mouse work as well)
        section(tr("CONTROLLER", "CONTROLLER"),
                {{it ? "Levette" : "Sticks", "Muovi il puntatore: i nomi degli oggetti compaiono al passaggio",
                  "Move the pointer: object names appear as you pass over them"},
                 {it ? "Croce direzionale" : "D-pad", "Puntatore lento; LT tenuto premuto lo rallenta ancora",
                  "Slow pointer; holding LT slows it down further"},
                 {"A", "Cammina e scegli (clic sinistro)", "Walk and choose (left click)"},
                 {"B", "Interagisci, per esempio parla con le persone (clic destro)",
                  "Interact, for example talk to people (right click)"},
                 {padBack(), "Salta il filmato; durante il gioco chiede se uscire",
                  "Skip the movie; in the game asks to quit"},
                 {"Y / X", "Sì / No alla domanda di uscita", "Yes / No to the quit question"},
                 {"LB", "Sottotitoli durante i filmati", "Subtitles during the movies"},
                 {"RB", "Salva nello slot rapido", "Save to the quick slot"},
                 {padStart(), "Questo menu: il gioco resta in pausa; B lo chiude",
                  "This menu: the game stays paused; B closes it"}});
        return;
    }
    section(tr("NEL GIOCO", "IN THE GAME"),
            {{"Mouse", "Muovi il puntatore: i nomi degli oggetti compaiono al passaggio",
              "Move the pointer: object names appear as you pass over them"},
             {it ? "Clic sinistro" : "Left click", "Cammina e scegli", "Walk and choose"},
             {it ? "Clic destro" : "Right click", "Interagisci, per esempio parla con le persone",
              "Interact, for example talk to people"},
             {"Esc", "Salta il filmato; durante il gioco chiede se uscire", "Skip the movie; in the game asks to quit"},
             {"F1", "Sottotitoli durante i filmati", "Subtitles during the movies"}});
    section(tr("FINESTRA E MENU", "WINDOW AND MENU"),
            {{it ? "F11 / Alt+Invio" : "F11 / Alt+Enter", "Finestra o schermo intero", "Window or full screen"},
             {"F12", "Questo menu: il gioco resta in pausa", "This menu: the game stays paused"}});
    section(tr("SALVATAGGI RAPIDI", "QUICK SAVES"),
            {{"Ctrl+1…9", "Scegli lo slot rapido", "Choose the quick slot"},
             {"Ctrl+S", "Salva nello slot rapido", "Save to the quick slot"},
             {"Ctrl+L", "Carica dallo slot rapido", "Load from the quick slot"}});
}

void Menu::pageOptions(const SDL_Rect& r) {
    const int x = r.x + px(20), w = r.w - px(40);
    int y = r.y + px(16);
    text(x, y, tr("Opzioni", "Options"), 20, kText, true);
    y += lineH(20) + px(8);
    const int rowH = px(54);
    auto row = [&](const char* title, const char* sub) {
        fill({x, y, w, std::max(1, px(1))}, kBorder);
        const int ty = y + (rowH - lineH(13) - lineH(10.5f)) / 2;
        text(x, ty, title, 13, kText, true);
        text(x, ty + lineH(13), sub, 10.5f, kMuted);
    };
    const int right = x + w;
    const int tw = px(40), th = px(22);

    row(tr("Schermo intero", "Full screen"), tr("Anche con F11 o Alt+Invio", "Also with F11 or Alt+Enter"));
    if (toggle({right - tw, y + (rowH - th) / 2, tw, th}, host_.fullscreen && host_.fullscreen()) &&
        host_.toggleFullscreen)
        host_.toggleFullscreen();
    y += rowH;

    row(tr("Volume", "Volume"), tr("Musica, voci ed effetti", "Music, voices and effects"));
    {
        const int vol = host_.volume ? host_.volume() : 100;
        const int bs = px(26), barW = px(96), cy = y + (rowH - bs) / 2;
        const std::string pct = std::to_string(vol) + "%";
        const SDL_Rect plus{right - bs, cy, bs, bs};
        const SDL_Rect bar{plus.x - px(10) - barW, cy + bs / 2 - px(3), barW, px(6)};
        const SDL_Rect minus{bar.x - px(10) - bs, cy, bs, bs};
        text(minus.x - px(10) - textW("100%", 12, true) + (textW("100%", 12, true) - textW(pct, 12, true)),
             cy + (bs - lineH(12)) / 2, pct, 12, kText, true);
        if (pushButton(minus, "−", 0) && host_.setVolume) host_.setVolume(std::max(0, vol - 10));
        round(bar, bar.h / 2, {255, 255, 255, 40});
        round({bar.x, bar.y, bar.w * vol / 100, bar.h}, bar.h / 2, kAccent);
        if (pushButton(plus, "+", 0) && host_.setVolume) host_.setVolume(std::min(100, vol + 10));
    }
    y += rowH;

    row(tr("Schermata iniziale", "Start screen"),
        tr("Avvertenze e comandi a ogni avvio", "Disclaimer and controls at every start"));
    if (toggle({right - tw, y + (rowH - th) / 2, tw, th}, host_.welcomeAtStart && host_.welcomeAtStart()) &&
        host_.setWelcomeAtStart)
        host_.setWelcomeAtStart(!host_.welcomeAtStart());
    y += rowH;

    row(tr("Sottotitoli dei filmati", "Movie subtitles"),
        tr("Si accendono e spengono durante il filmato", "Turned on and off during the movie"));
    keys(right - textW("F1", 10.5f, true) - px(12) - px(2), y + (rowH - px(19)) / 2, "F1");
    y += rowH;
    fill({x, y, w, std::max(1, px(1))}, kBorder);
}

void Menu::pageInfo(const SDL_Rect& r) {
    const int x = r.x + px(20), w = r.w - px(40);
    int y = r.y + px(16);
    text(x, y, tr("Informazioni", "About"), 20, kText, true);
    y += lineH(20) + px(6);
    y += paragraph(x, y, w, tr(kDisclaimerIt, kDisclaimerEn), 11.5f, kMuted) + px(14);
    text(x, y, tr("COME FUNZIONA", "HOW IT WORKS"), 10, kAccent, true);
    y += lineH(10) + px(2);
    y += paragraph(x, y, w,
                   tr("La logica originale gira su un interprete x86 a partire dal tuo AOT.EX_; DOS, grafica, "
                      "audio Miles, mouse e tastiera sono ricostruiti per i sistemi di oggi con SDL2.",
                      "The original logic runs on an x86 interpreter from your AOT.EX_; DOS, graphics, Miles "
                      "audio, mouse and keyboard are rebuilt for today's systems with SDL2."),
                   11.5f, kText) +
         px(14);
    text(x, y, tr("SOFTWARE LIBERO", "FREE SOFTWARE"), 10, kAccent, true);
    y += lineH(10) + px(2);
    y += paragraph(x, y, w,
                   tr("arcadeltempo è distribuito con licenza GPL-3.0: github.com/smurfxx/arcadeltempo",
                      "arcadeltempo is released under the GPL-3.0 licence: github.com/smurfxx/arcadeltempo"),
                   11.5f, kText) +
         px(14);
    text(x, y, tr("SALVATAGGI", "SAVES"), 10, kAccent, true);
    y += lineH(10) + px(2);
    paragraph(x, y, w, host_.saveFolder, 10.5f, kMuted);
}

void Menu::pageQuit(const SDL_Rect& r) {
    const int x = r.x + px(20), w = r.w - px(40);
    int y = r.y + r.h / 2 - px(70);
    text(x, y, tr("Uscire dal gioco?", "Quit the game?"), 20, kText, true);
    y += lineH(20) + px(4);
    y += paragraph(x, y, w,
                   tr("I progressi non salvati andranno persi. Puoi salvare prima da “Salva partita”.",
                      "Unsaved progress will be lost. You can save first from “Save game”."),
                   11.5f, kMuted) +
         px(18);
    const std::string back = tr("Torna al gioco", "Back to the game"), quit = tr("Esci", "Quit");
    const int bh = px(32), backW = textW(back, 12.5f, true) + px(32), quitW = textW(quit, 12.5f, true) + px(44);
    if (pushButton({x, y, backW, bh}, back, 0)) {
        close();
        return;
    }
    if (pushButton({x + backW + px(10), y, quitW, bh}, quit, 2) && host_.quit) host_.quit();
}

// ---------------------------------------------------------------- messages

void Menu::toast(const std::string& m, Uint32 ms) {
    toast_ = m;
    toastStart_ = SDL_GetTicks();
    toastMs_ = ms;
}

void Menu::drawToast(const SDL_Rect& area) {
    if (toast_.empty()) return;
    const Uint32 t = SDL_GetTicks() - toastStart_;
    if (t >= toastMs_) {
        toast_.clear();
        return;
    }
    u_ = area.h / 480.0f;
    const float a = std::min(1.0f, t / 150.0f) * std::min(1.0f, (toastMs_ - t) / 400.0f);
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    const float size = 13;
    const int h = px(34), dot = px(8);
    const int w = textW(toast_, size, true) + px(40) + dot;
    const SDL_Rect box = isOpen() ? SDL_Rect{area.x + area.w - px(42) - w, area.y + px(28), w, h}
                                  : SDL_Rect{area.x + (area.w - w) / 2, area.y + area.h - px(26) - h, w, h};
    shadow(box, h / 2, a);
    frame(box, h / 2, std::max(1, px(1)), alpha(kBorder, a), alpha(kPanel, a));
    round({box.x + px(16), box.y + (h - dot) / 2, dot, dot}, dot / 2, alpha(kAccent, a));
    text(box.x + px(16) + dot + px(10), box.y + (h - lineH(size)) / 2, toast_, size, alpha(kText, a), true);
    SDL_SetRenderDrawColor(r_, 0, 0, 0, 255);
}

}  // namespace ui
