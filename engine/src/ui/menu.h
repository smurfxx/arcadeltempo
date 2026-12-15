// The overlay drawn inside the game picture: the welcome card at the first start (disclaimer
// and controls), the pause menu (F12: save states with thumbnails, controls, options,
// information, quit) and short messages. The game is stopped while a menu is open.
//
// Immediate-mode: every frame draw() lays the menu out again and acts on the click or key
// that arrived since the previous frame; mouse and arrow keys (spatial) both work.
#pragma once

#include <SDL.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "ui/font.h"

namespace ui {

// what the menu shows and can do, provided by the player
struct MenuHost {
    bool italian = true;
    std::string saveFolder;
    std::function<std::string(int)> slotWhen;    // "11/12 14:32", empty when free
    std::function<SDL_Texture*(int)> slotThumb;  // may be null
    std::function<int()> quickSlot;              // the slot of Ctrl+S / Ctrl+L
    std::function<bool(int)> save;
    std::function<bool(int)> load;
    std::function<void()> quit;
    std::function<bool()> fullscreen;
    std::function<void()> toggleFullscreen;
    std::function<int()> volume;  // 0..100
    std::function<void(int)> setVolume;
    std::function<bool()> gamepad;  // a controller is connected: show its buttons
    bool handheld = false;          // Steam Deck: its buttons are called Menu and View
    std::function<bool()> welcomeAtStart;
    std::function<void(bool)> setWelcomeAtStart;
};

class Menu {
public:
    enum class Screen { Closed, Welcome, Pause };

    Menu(SDL_Renderer* r, Text& text, MenuHost& host) : r_(r), text_(text), host_(host) {}
    ~Menu();

    void open(Screen s);
    void close() { screen_ = Screen::Closed; }
    bool isOpen() const { return screen_ != Screen::Closed; }
    Screen screen() const { return screen_; }

    // input while open, in renderer output pixels
    void mouseMove(int x, int y);
    void mouseDown(int x, int y);
    void key(SDL_Scancode k);

    // area: where the game picture is, in output pixels; game: whether a picture is there yet
    void draw(const SDL_Rect& area, bool game);
    // short message at the bottom of the picture, also with the menu closed
    void toast(const std::string& m, Uint32 ms = 2500);
    void drawToast(const SDL_Rect& area);

private:
    enum Page { kSave, kLoad, kControls, kOptions, kInfo, kQuit, kPages };
    struct Hit {
        bool hot = false, focus = false, pressed = false;
    };

    const char* tr(const char* it, const char* en) const { return host_.italian ? it : en; }
    // the controller's start / back buttons, as the Steam Deck or an ordinary pad calls them
    const char* padStart() const { return host_.handheld ? "Menu" : "Start"; }
    const char* padBack() const { return host_.handheld ? "View" : "Back"; }
    // the key that opens this menu: the controller's when one is connected
    const char* menuKeyName() const { return host_.gamepad && host_.gamepad() ? padStart() : "F12"; }
    int px(float v) const { return int(v * u_ + 0.5f); }

    // widgets
    Hit button(const SDL_Rect& r);
    void endFrame();

    // drawing
    void fill(const SDL_Rect& r, SDL_Color c);
    void round(const SDL_Rect& r, int radius, SDL_Color c);
    void frame(const SDL_Rect& r, int radius, int width, SDL_Color c, SDL_Color inside);
    void gradient(const SDL_Rect& r, SDL_Color top, SDL_Color bottom);
    void shadow(const SDL_Rect& r, int radius, float a = 1);
    void text(int x, int y, const std::string& s, float size, SDL_Color c, bool bold = false);
    int textW(const std::string& s, float size, bool bold = false);
    int lineH(float size) const { return text_.lineHeight(size * u_); }
    int paragraph(int x, int y, int w, const std::string& s, float size, SDL_Color c, bool bold = false);
    int keycap(int x, int y, const std::string& label);  // returns the width
    int keys(int x, int y, const std::string& combo);    // "Ctrl+S": caps joined by +
    int keysWidth(const std::string& combo);
    bool pushButton(const SDL_Rect& r, const std::string& label, int style);  // 0 plain, 1 primary, 2 danger
    bool toggle(const SDL_Rect& r, bool on);
    SDL_Texture* corner(int radius);

    // screens
    int welcomeBody(int x, int y, int w);
    void drawWelcome(const SDL_Rect& area);
    void drawPause(const SDL_Rect& area);
    void pageSlots(const SDL_Rect& r, bool saving);
    void pageControls(const SDL_Rect& r);
    void pageOptions(const SDL_Rect& r);
    void pageInfo(const SDL_Rect& r);
    void pageQuit(const SDL_Rect& r);

    SDL_Renderer* r_;
    Text& text_;
    MenuHost& host_;
    Screen screen_ = Screen::Closed;
    Page page_ = kSave;
    float u_ = 1;          // one unit of a 640x480 screen, in output pixels
    bool paint_ = true;    // false: only measuring

    int mx_ = -1, my_ = -1;
    bool moved_ = false, clicked_ = false, enter_ = false;
    bool keyboard_ = false;  // the last input was a key: show the focus
    bool navved_ = false;    // the focus moved by arrow this frame
    int clickX_ = 0, clickY_ = 0;
    int nav_ = 0;  // 1 up, 2 down, 3 left, 4 right
    int nextId_ = 0, focus_ = -1, defaultFocus_ = 0;
    std::vector<SDL_Rect> items_;
    bool dontShowAgain_ = false;
    int armed_ = 0;  // slot waiting for a second click to be overwritten

    std::string toast_;
    Uint32 toastStart_ = 0, toastMs_ = 0;
    std::map<int, SDL_Texture*> corners_;
};

}  // namespace ui
