// Game controllers (Steam Deck, Xbox, PlayStation, ...) for aotplay: the sticks and the d-pad
// move the game's pointer, the buttons become mouse buttons and the few keys the game needs.
//
//   A  left click (walk, choose)          B  right click (interact, talk)
//   X  N (no)                             Y  Y (yes: "Are you sure you want to quit (y/n)?")
//   LB F1 (movie subtitles)               RB quick save
//   Start  player menu (F12)              Back / View  Esc (skip the movie, quit)
//   left / right stick  pointer           d-pad  pointer, slow
//   left trigger held   pointer slower, for small objects
//
// In the player menu: d-pad or left stick move the focus, A chooses, B or Start close.
// On the Steam Deck, Steam Input shows the built-in controls as such a controller; its right
// trackpad and the touch screen arrive as an ordinary mouse and work as well.
#pragma once

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <map>

namespace pad {

enum class Action { None, LeftClick, RightClick, Menu, Escape, Yes, No, Subtitles, QuickSave };

inline Action actionFor(Uint8 button) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_A: return Action::LeftClick;
        case SDL_CONTROLLER_BUTTON_B: return Action::RightClick;
        case SDL_CONTROLLER_BUTTON_START: return Action::Menu;
        case SDL_CONTROLLER_BUTTON_BACK: return Action::Escape;
        case SDL_CONTROLLER_BUTTON_Y: return Action::Yes;
        case SDL_CONTROLLER_BUTTON_X: return Action::No;
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return Action::Subtitles;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return Action::QuickSave;
        default: return Action::None;
    }
}

// the key a button stands for in the player menu, or SDL_SCANCODE_UNKNOWN
inline SDL_Scancode menuKey(Uint8 button) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_A: return SDL_SCANCODE_RETURN;
        case SDL_CONTROLLER_BUTTON_B:
        case SDL_CONTROLLER_BUTTON_BACK: return SDL_SCANCODE_ESCAPE;
        case SDL_CONTROLLER_BUTTON_START: return SDL_SCANCODE_F12;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: return SDL_SCANCODE_UP;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return SDL_SCANCODE_DOWN;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return SDL_SCANCODE_LEFT;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return SDL_SCANCODE_RIGHT;
        default: return SDL_SCANCODE_UNKNOWN;
    }
}

class Pads {
public:
    ~Pads() {
        for (auto& [id, c] : open_) SDL_GameControllerClose(c);
    }

    // SDL_CONTROLLERDEVICEADDED (also sent at start for those already connected)
    void add(int deviceIndex) {
        if (SDL_GameController* c = SDL_GameControllerOpen(deviceIndex)) {
            const SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
            if (open_.count(id)) SDL_GameControllerClose(c);
            else open_[id] = c;
        }
    }
    // SDL_CONTROLLERDEVICEREMOVED
    void remove(SDL_JoystickID id) {
        auto f = open_.find(id);
        if (f == open_.end()) return;
        SDL_GameControllerClose(f->second);
        open_.erase(f);
    }
    bool any() const { return !open_.empty(); }

    // Pointer speed from the sticks and the d-pad, in game screen widths / heights per second.
    void velocity(float& vx, float& vy) const {
        vx = vy = 0;
        float best = 0, slow = 0;
        for (const auto& [id, c] : open_) {
            for (const auto& [ax, ay] : {std::pair{SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY},
                                         std::pair{SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY}}) {
                float x = 0, y = 0;
                const float m = stick(c, ax, ay, x, y);
                if (m > best) {
                    best = m;
                    vx = x * kStickSpeed;
                    vy = y * kStickSpeed * 4 / 3;  // same speed on the 4:3 screen both ways
                }
            }
            if (best == 0) {
                const int dx = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) -
                               SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
                const int dy = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN) -
                               SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP);
                if (dx || dy) {
                    vx = dx * kDpadSpeed;
                    vy = dy * kDpadSpeed * 4 / 3;
                }
            }
            slow = std::max(slow, SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0f);
        }
        if (slow > 0.5f) {
            vx *= kSlowFactor;
            vy *= kSlowFactor;
        }
    }

    // Left stick or d-pad as arrow keys for the menu, repeated while held: the key to send now,
    // or SDL_SCANCODE_UNKNOWN. (D-pad presses themselves come as button events; this adds the repeat.)
    SDL_Scancode menuRepeat(Uint32 now) {
        int dir = 0;
        for (const auto& [id, c] : open_) {
            float x = 0, y = 0;
            if (stick(c, SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, x, y) > 0.5f)
                dir = std::fabs(x) > std::fabs(y) ? (x < 0 ? 3 : 4) : (y < 0 ? 1 : 2);
            else if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP)) dir = -1;
            else if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) dir = -2;
            else if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) dir = -3;
            else if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) dir = -4;
            if (dir) break;
        }
        if (dir != held_) {  // a new direction: the stick sends it at once, the d-pad already did
            held_ = dir;
            nextRepeat_ = now + 400;
            return dir > 0 ? arrow(dir) : SDL_SCANCODE_UNKNOWN;
        }
        if (dir && SDL_TICKS_PASSED(now, nextRepeat_)) {
            nextRepeat_ = now + 120;
            return arrow(std::abs(dir));
        }
        return SDL_SCANCODE_UNKNOWN;
    }

private:
    static constexpr float kDeadZone = 0.2f;
    static constexpr float kStickSpeed = 0.9f;  // full tilt: nearly a screen width per second
    static constexpr float kDpadSpeed = 0.12f;
    static constexpr float kSlowFactor = 0.3f;

    // Stick direction with a radial dead zone and a quadratic curve (fine control near the centre);
    // returns the strength 0..1.
    static float stick(SDL_GameController* c, SDL_GameControllerAxis ax, SDL_GameControllerAxis ay, float& x, float& y) {
        const float rx = SDL_GameControllerGetAxis(c, ax) / 32767.0f, ry = SDL_GameControllerGetAxis(c, ay) / 32767.0f;
        const float len = std::sqrt(rx * rx + ry * ry);
        if (len <= kDeadZone) {
            x = y = 0;
            return 0;
        }
        const float m = std::min(1.0f, (len - kDeadZone) / (1 - kDeadZone));
        x = rx / len * m * m;
        y = ry / len * m * m;
        return m;
    }
    static SDL_Scancode arrow(int dir) {
        switch (dir) {
            case 1: return SDL_SCANCODE_UP;
            case 2: return SDL_SCANCODE_DOWN;
            case 3: return SDL_SCANCODE_LEFT;
            default: return SDL_SCANCODE_RIGHT;
        }
    }

    std::map<SDL_JoystickID, SDL_GameController*> open_;
    int held_ = 0;  // >0 stick direction, <0 d-pad direction
    Uint32 nextRepeat_ = 0;
};

// Running on a Steam Deck (Steam sets SteamDeck=1) or inside Steam's big picture / gaming mode.
inline bool handheld() {
    const char* deck = SDL_getenv("SteamDeck");
    const char* gamepadUi = SDL_getenv("SteamGamepadUI");
    return (deck && deck[0] == '1') || (gamepadUi && gamepadUi[0] == '1');
}

}  // namespace pad
