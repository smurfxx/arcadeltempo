// Ark of Time running on the x86 interpreter: the original AOT.EXE logic (read from the
// user's AOT.EX_ at runtime) with DOS, DOS/4GW, BIOS, VESA, mouse, keyboard and timer
// provided natively, shown in an SDL window.
//
//   aotplay [GAME_DIR] [--save DIR] [--scale N] [--fullscreen] [--lang E|I|F|G|S|J] [--subtitles on|off] [--nosound]
//           [--seconds S --screenshot FILE.bmp]
//
// --lang picks the language of the texts (default: the system's, if the game has it);
// the speech is the one on the CD. Movie subtitles start on when the texts are not in English
// (the language of the speech), --subtitles overrides; F1 toggles them during a movie. F11 or Alt+Enter switch between window and full screen.
// The window starts at the largest whole multiple of 640x480 that fits the screen.
//
// At start a window shows the disclaimer and the controls (F12 shows them again).
// Save states of the whole emulated machine: Ctrl+1..9 picks the slot, Ctrl+S saves,
// Ctrl+L loads; the files go to <save folder>/stati/slotN.aots.
//
// --seconds/--screenshot run without a window for S seconds of emulated time and
// save the last screen (for tests).
#include <SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <memory>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include <sys/stat.h>

#include "bytes.h"
#include "fsutil.h"
#include "overlay.h"
#include "vm/cpu.h"
#include "vm/dos.h"
#include "vm/le.h"

namespace {

// emulated CPU speed: instructions per millisecond of game time (a fast Pentium)
const double kInstrPerMs = 20000;
const double kSliceMs = 0.1;

bool readAll(const std::string& path, Bytes& out) {
    SDL_RWops* f = SDL_RWFromFile(path.c_str(), "rb");
    if (!f) return false;
    const Sint64 n = SDL_RWsize(f);
    out.resize(size_t(n > 0 ? n : 0));
    const bool ok = n > 0 && SDL_RWread(f, out.data(), 1, out.size()) == out.size();
    SDL_RWclose(f);
    return ok;
}

// SDL scancode -> PC/XT set 1 make code; 0x100 marks keys sent with the E0 prefix
int pcScancode(SDL_Scancode s) {
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) {
        static const uint8_t letters[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                            0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
        return letters[s - SDL_SCANCODE_A];
    }
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_9) return 0x02 + (s - SDL_SCANCODE_1);
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10) return 0x3B + (s - SDL_SCANCODE_F1);
    switch (s) {
        case SDL_SCANCODE_0: return 0x0B;
        case SDL_SCANCODE_MINUS: return 0x0C;
        case SDL_SCANCODE_EQUALS: return 0x0D;
        case SDL_SCANCODE_ESCAPE: return 0x01;
        case SDL_SCANCODE_BACKSPACE: return 0x0E;
        case SDL_SCANCODE_TAB: return 0x0F;
        case SDL_SCANCODE_LEFTBRACKET: return 0x1A;
        case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
        case SDL_SCANCODE_RETURN: return 0x1C;
        case SDL_SCANCODE_LCTRL: return 0x1D;
        case SDL_SCANCODE_SEMICOLON: return 0x27;
        case SDL_SCANCODE_APOSTROPHE: return 0x28;
        case SDL_SCANCODE_GRAVE: return 0x29;
        case SDL_SCANCODE_LSHIFT: return 0x2A;
        case SDL_SCANCODE_BACKSLASH: return 0x2B;
        case SDL_SCANCODE_COMMA: return 0x33;
        case SDL_SCANCODE_PERIOD: return 0x34;
        case SDL_SCANCODE_SLASH: return 0x35;
        case SDL_SCANCODE_RSHIFT: return 0x36;
        case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
        case SDL_SCANCODE_LALT: return 0x38;
        case SDL_SCANCODE_SPACE: return 0x39;
        case SDL_SCANCODE_CAPSLOCK: return 0x3A;
        case SDL_SCANCODE_F11: return 0x57;
        case SDL_SCANCODE_F12: return 0x58;
        case SDL_SCANCODE_KP_ENTER: return 0x11C;
        case SDL_SCANCODE_RCTRL: return 0x11D;
        case SDL_SCANCODE_RALT: return 0x138;
        case SDL_SCANCODE_HOME: return 0x147;
        case SDL_SCANCODE_UP: return 0x148;
        case SDL_SCANCODE_PAGEUP: return 0x149;
        case SDL_SCANCODE_LEFT: return 0x14B;
        case SDL_SCANCODE_RIGHT: return 0x14D;
        case SDL_SCANCODE_END: return 0x14F;
        case SDL_SCANCODE_DOWN: return 0x150;
        case SDL_SCANCODE_PAGEDOWN: return 0x151;
        case SDL_SCANCODE_INSERT: return 0x152;
        case SDL_SCANCODE_DELETE: return 0x153;
        default: return 0;
    }
}

// Text language from the system locale: Italian, French, German, Spanish, Japanese or English.
char systemLanguage() {
    char lang = 'E';
    if (SDL_Locale* loc = SDL_GetPreferredLocales()) {
        for (SDL_Locale* l = loc; l->language; l++) {
            const std::string code = l->language;
            const char found = code == "it" ? 'I' : code == "fr" ? 'F' : code == "de" ? 'G' : code == "es" ? 'S'
                             : code == "ja" ? 'J' : code == "en" ? 'E' : 0;
            if (found) {
                lang = found;
                break;
            }
        }
        SDL_free(loc);
    }
    return lang;
}

void saveBmp(const std::string& path, const uint16_t* px, int w, int h) {
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(const_cast<uint16_t*>(px), w, h, 16, w * 2, SDL_PIXELFORMAT_RGB555);
    if (!s) return;
    SDL_SaveBMP(s, path.c_str());
    SDL_FreeSurface(s);
}

// ---------------------------------------------------------------- texts of the player

const char* kDisclaimerIt =
    "Ark of Time - porting non ufficiale\n\n"
    "Questo programma è un progetto amatoriale, gratuito e non ufficiale, non affiliato né approvato dai "
    "titolari dei diritti del gioco. Non contiene alcun file del gioco: serve una copia originale di "
    "Ark of Time (1997). Il gioco, la grafica, i suoni e i testi appartengono ai rispettivi proprietari. "
    "Il programma è fornito così com'è, senza alcuna garanzia.\n\n";
const char* kDisclaimerEn =
    "Ark of Time - unofficial port\n\n"
    "This program is a free, unofficial fan project, not affiliated with or endorsed by the owners of the "
    "game. It contains none of the game's files: an original copy of Ark of Time (1997) is needed. The "
    "game, its graphics, sounds and texts belong to their owners. The program is provided as is, without "
    "any warranty.\n\n";

std::string helpText(bool it, int slot, const std::string& slots) {
    std::string s;
    if (it) {
        s = "COMANDI\n"
            "Mouse: muovi il puntatore, i nomi degli oggetti compaiono al passaggio\n"
            "Clic sinistro: cammina e scegli\n"
            "Clic destro: interagisci (per esempio parla con le persone)\n"
            "Esc: salta il filmato; durante il gioco chiede se uscire\n"
            "F1: sottotitoli nei filmati\n"
            "F11 o Alt+Invio: finestra / tutto schermo\n"
            "F12: questa guida\n"
            "Il puntatore si usa dopo il filmato iniziale (Esc lo salta) e il primo dialogo.\n\n"
            "SALVATAGGI ISTANTANEI\n"
            "Ctrl+1...9: scegli lo slot (ora " + std::to_string(slot) + ")\n"
            "Ctrl+S: salva nello slot\n"
            "Ctrl+L: carica dallo slot\n";
    } else {
        s = "CONTROLS\n"
            "Mouse: move the pointer, object names appear when you point at them\n"
            "Left click: walk and choose\n"
            "Right click: interact (for example talk to people)\n"
            "Esc: skip the movie; in the game asks whether to quit\n"
            "F1: subtitles in the movies\n"
            "F11 or Alt+Enter: window / full screen\n"
            "F12: this help\n"
            "The pointer works after the opening movie (Esc skips it) and the first dialogue.\n\n"
            "SAVE STATES\n"
            "Ctrl+1...9: choose the slot (now " + std::to_string(slot) + ")\n"
            "Ctrl+S: save to the slot\n"
            "Ctrl+L: load from the slot\n";
    }
    return s + slots;
}

// ---------------------------------------------------------------- save state slots

struct Slots {
    std::string dir;
    bool it = true;
    std::string path(int n) const { return (std::filesystem::path(dir) / ("slot" + std::to_string(n) + ".aots")).string(); }
    // "11/12 14:32", or empty when the slot is free
    std::string when(int n) const {
        struct stat st {};
        if (stat(path(n).c_str(), &st) != 0) return {};
        const std::time_t t = st.st_mtime;
        char buf[32];
        std::strftime(buf, sizeof buf, "%d/%m %H:%M", std::localtime(&t));
        return buf;
    }
    std::string list() const {
        std::string s;
        for (int n = 1; n <= 9; n++) {
            const std::string w = when(n);
            s += "  " + std::to_string(n) + ": " + (w.empty() ? (it ? "vuoto" : "empty") : w) + "\n";
        }
        return s;
    }
};

struct Game {
    Memory mem;
    LeImage img;
    Cpu cpu{mem};
    std::unique_ptr<DosHost> dos;
    double carryMs = 0;

    bool start(const std::string& root, const std::string& saveDir, bool sound, char language, bool subtitles) {
        Bytes exe;
        std::string err;
        if (!readAll(findFileNoCase(root, "AOT.EX_"), exe)) {
            std::fprintf(stderr, "AOT.EX_ non trovato in %s\n", root.c_str());
            return false;
        }
        if (!loadLE(exe, mem, img, err)) {
            std::fprintf(stderr, "AOT.EX_: %s\n", err.c_str());
            return false;
        }
        cpu.hook(img.code(0x4E968), [](Cpu&) {}, 4);  // __CHK stack probe: not needed
        dos = std::make_unique<DosHost>(cpu, img, root, saveDir);
        dos->log = [](const std::string& s) { std::printf("%s\n", s.c_str()); };
        dos->sound = sound;
        dos->language = language;
        dos->movieSubtitles = subtitles;
        dos->boot();
        return true;
    }

    // Runs the game for `ms` of emulated time.
    void run(double ms) {
        carryMs += ms;
        const int perSlice = int(kInstrPerMs * kSliceMs);
        while (carryMs >= kSliceMs && cpu.ok()) {
            for (int i = 0; i < perSlice && cpu.ok(); i++) cpu.step();
            dos->advance(kSliceMs);
            carryMs -= kSliceMs;
        }
    }

    // Save states (between instructions: run() always stops there).
    bool saveTo(const std::string& path, std::string& err) {
        std::vector<uint8_t> st;
        dos->saveState(st);
        std::error_code ec;
        std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
        const std::string tmp = path + ".tmp";
        FILE* f = std::fopen(tmp.c_str(), "wb");
        bool ok = f && std::fwrite(st.data(), 1, st.size(), f) == st.size();
        if (f) ok = std::fclose(f) == 0 && ok;
        if (ok) {  // replace the old one only once the new one is complete
            std::filesystem::remove(path, ec);
            std::filesystem::rename(tmp, path, ec);
            ok = !ec;
        }
        if (!ok) {
            std::filesystem::remove(tmp, ec);
            err = "scrittura di " + path + " non riuscita";
        }
        return ok;
    }
    // false and err empty: no such file
    bool loadFrom(const std::string& path, std::string& err) {
        Bytes st;
        if (!readAll(path, st)) return false;
        std::vector<uint8_t> before;
        dos->saveState(before);  // to go back if the file turns out damaged halfway
        if (!dos->loadState(st, err)) {
            std::string ignored;
            dos->loadState(before, ignored);
            if (err.empty()) err = "errore";
            return false;
        }
        carryMs = 0;
        return true;
    }

    bool failed() const { return !cpu.ok() && !dos->exited(); }
    void report() const {
        if (failed())
            std::fprintf(stderr, "arresto: %s (codice %08X)\n", cpu.error().c_str(), img.link(cpu.eip));
    }
};

}  // namespace

int main(int argc, char** argv) {
    std::string root = ".", saveDir, shot;
    int scale = 0;  // 0: as large as fits
    bool fullscreen = false;
    double seconds = 0;
    bool sound = true;
    char language = 0;
    int subtitles = -1;  // -1: on when the texts are not in English
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--save" && i + 1 < argc) saveDir = argv[++i];
        else if (a == "--scale" && i + 1 < argc) scale = std::max(1, std::atoi(argv[++i]));
        else if (a == "--seconds" && i + 1 < argc) seconds = std::atof(argv[++i]);
        else if (a == "--screenshot" && i + 1 < argc) shot = argv[++i];
        else if (a == "--nosound") sound = false;
        else if (a == "--fullscreen") fullscreen = true;
        else if (a == "--lang" && i + 1 < argc) language = argv[++i][0];
        else if (a == "--subtitles" && i + 1 < argc) subtitles = std::string(argv[++i]) == "on" ? 1 : 0;
        else root = a;
    }
    if (saveDir.empty()) {
        char* pref = SDL_GetPrefPath("Trecision", "ArkOfTime");
        saveDir = pref ? pref : "save";
        SDL_free(pref);
    }

    Game game;
    if (!language) language = systemLanguage();
    if (subtitles < 0) subtitles = std::toupper(uint8_t(language)) != 'E';
    if (!game.start(root, saveDir, sound, language, subtitles != 0)) return 1;

    if (seconds > 0) {  // headless test run
        game.run(seconds * 1000);
        game.report();
        if (!shot.empty() && game.dos->graphics())
            saveBmp(shot, game.dos->screen(), game.dos->screenW(), game.dos->screenH());
        return game.failed() ? 1 : 0;
    }

    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");  // real pixels, not a blurry stretch
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    const bool it = std::toupper(uint8_t(language)) == 'I';
    Slots slots;
    slots.dir = (std::filesystem::path(saveDir) / "stati").string();
    slots.it = it;
    int slot = 1;
    // start window: disclaimer and controls, until the player asks not to see it again
    const std::string seenMark = (std::filesystem::path(saveDir) / "avvertenze-lette").string();
    if (!std::filesystem::exists(seenMark)) {
        const std::string text = std::string(it ? kDisclaimerIt : kDisclaimerEn) + helpText(it, slot, "");
        const SDL_MessageBoxButtonData buttons[] = {
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 0, it ? "Gioca" : "Play"},
            {0, 1, it ? "Gioca, non mostrare più" : "Play, don't show again"},
            {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 2, it ? "Esci" : "Quit"},
        };
        const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION, nullptr, "Ark of Time", text.c_str(), 3, buttons, nullptr};
        int choice = 0;
        if (SDL_ShowMessageBox(&box, &choice) == 0) {  // no message box (e.g. no display): play
            if (choice == 2) {
                SDL_Quit();
                return 0;
            }
            if (choice == 1)
                if (FILE* f = std::fopen(seenMark.c_str(), "wb")) std::fclose(f);
        }
    }

    if (scale <= 0) {
        SDL_Rect usable{0, 0, 1280, 960};
        SDL_GetDisplayUsableBounds(0, &usable);
        scale = std::max(1, std::min(usable.w / 640, (usable.h - 40) / 480));  // 40: title bar
    }
    SDL_Window* win = SDL_CreateWindow("Ark of Time", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 640 * scale,
                                       480 * scale,
                                       SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI |
                                           (fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!win || !ren) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    SDL_ShowCursor(SDL_DISABLE);  // the game draws its own pointer

    // audio: the mixed output of the emulated Miles API, queued as it is produced
    SDL_AudioDeviceID audioDev = 0;
    if (sound) {
        SDL_AudioSpec want{}, have{};
        want.freq = Miles::kOutRate;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        audioDev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
        if (!audioDev) std::fprintf(stderr, "audio: %s\n", SDL_GetError());
        else SDL_PauseAudioDevice(audioDev, 0);
    }
    std::vector<int16_t> audio;
    SDL_Texture* tex = nullptr;
    int texW = 0, texH = 0;

    int buttons = 0, mx = 0, my = 0;
    // every motion and button change goes to the game: a quick click is a press and a release
    // (window coordinates are already screen pixels thanks to the logical size)
    auto sendMouse = [&]() {
        const int sh = game.dos->screenH();
        game.dos->mouseEvent(mx, sh == 200 ? my * 200 / 240 : my, buttons);
    };
    // message shown over the game for a moment (save states)
    std::string toast;
    Uint32 toastUntil = 0;
    auto say = [&](const std::string& m) {
        toast = m;
        toastUntil = SDL_GetTicks() + 2500;
        SDL_SetWindowTitle(win, ("Ark of Time - " + m).c_str());
    };
    auto slotName = [&](int n) { return std::string(it ? "SLOT " : "SLOT ") + std::to_string(n); };
    auto saveSlot = [&](int n) {
        std::string err;
        if (game.saveTo(slots.path(n), err)) say(slotName(n) + (it ? " SALVATO" : " SAVED"));
        else {
            say(slotName(n) + (it ? " ERRORE" : " ERROR"));
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ark of Time", err.c_str(), win);
        }
    };
    bool resync = false;  // after a load the game must learn where the mouse is
    auto loadSlot = [&](int n) {
        std::string err;
        if (game.loadFrom(slots.path(n), err)) {
            say(slotName(n) + (it ? " CARICATO" : " LOADED"));
            if (audioDev) SDL_ClearQueuedAudio(audioDev);
            resync = true;
        } else if (err.empty()) {
            say(slotName(n) + (it ? " VUOTO" : " EMPTY"));
        } else {
            say(slotName(n) + (it ? " ERRORE" : " ERROR"));
            const std::string m = (it ? "Impossibile caricare lo slot " : "Cannot load slot ") + std::to_string(n) + ": " + err;
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ark of Time", m.c_str(), win);
        }
    };
    auto showHelp = [&]() {
        if (audioDev) SDL_PauseAudioDevice(audioDev, 1);
        if (fullscreen) SDL_SetWindowFullscreen(win, 0);  // a message box over full screen can hide behind it
        const std::string text = helpText(it, slot, slots.list());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, it ? "Ark of Time - guida" : "Ark of Time - help", text.c_str(), win);
        if (fullscreen) SDL_SetWindowFullscreen(win, SDL_WINDOW_FULLSCREEN_DESKTOP);
        if (audioDev) {
            SDL_ClearQueuedAudio(audioDev);
            SDL_PauseAudioDevice(audioDev, 0);
        }
    };

    // AOTPLAY_EVENTS (tests): "seconds:what[:x:y]" separated by commas, what = m (move),
    // l / L (left down / up), r / R (right), k<hex> (key, SDL scancode), s (save aotplay-N.bmp), q (quit),
    // v / c (save / load the state slot given as x), p (save the whole window, overlay included, as aotplay-win-N.bmp);
    // x, y are window coordinates. The events go through SDL like real ones.
    struct Scripted {
        double t;
        std::string what;
        int x, y;
    };
    std::vector<Scripted> script;
    if (const char* ev = std::getenv("AOTPLAY_EVENTS")) {
        std::string all = ev;
        size_t pos = 0;
        while (pos < all.size()) {
            const size_t comma = all.find(',', pos);
            std::string item = all.substr(pos, comma == std::string::npos ? std::string::npos : comma - pos);
            pos = comma == std::string::npos ? all.size() : comma + 1;
            Scripted sc{0, "", 0, 0};
            char what[16] = {};
            if (std::sscanf(item.c_str(), "%lf:%15[^:]:%d:%d", &sc.t, what, &sc.x, &sc.y) >= 2) {
                sc.what = what;
                script.push_back(sc);
            }
        }
    }
    size_t nextScripted = 0;
    bool wantWindowShot = false;
    int shots = 0;
    const Uint64 start = SDL_GetPerformanceCounter();

    Uint64 last = SDL_GetPerformanceCounter();
    bool quit = false;
    while (!quit && game.cpu.ok()) {
        const double elapsed = double(SDL_GetPerformanceCounter() - start) / double(SDL_GetPerformanceFrequency());
        while (nextScripted < script.size() && script[nextScripted].t <= elapsed) {
            const Scripted& sc = script[nextScripted++];
            SDL_Event ev{};
            const char w = sc.what[0];
            if (w == 'm') {
                ev.type = SDL_MOUSEMOTION;
                ev.motion.windowID = SDL_GetWindowID(win);
                ev.motion.x = sc.x;
                ev.motion.y = sc.y;
            } else if (w == 'l' || w == 'L' || w == 'r' || w == 'R') {
                ev.type = (w == 'l' || w == 'r') ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                ev.button.windowID = SDL_GetWindowID(win);
                ev.button.button = (w == 'l' || w == 'L') ? SDL_BUTTON_LEFT : SDL_BUTTON_RIGHT;
                ev.button.x = sc.x;
                ev.button.y = sc.y;
            } else if (w == 'k') {
                const int code = int(std::strtol(sc.what.c_str() + 1, nullptr, 16));
                for (Uint32 type : {Uint32(SDL_KEYDOWN), Uint32(SDL_KEYUP)}) {
                    SDL_Event k{};
                    k.type = type;
                    k.key.windowID = SDL_GetWindowID(win);
                    k.key.keysym.scancode = SDL_Scancode(code);
                    SDL_PushEvent(&k);
                }
                continue;
            } else if (w == 's') {
                if (game.dos->graphics())
                    saveBmp("aotplay-" + std::to_string(shots++) + ".bmp", game.dos->screen(), game.dos->screenW(),
                            game.dos->screenH());
                continue;
            } else if (w == 'q') {
                quit = true;
                continue;
            } else if (w == 'p') {
                wantWindowShot = true;
                continue;
            } else if (w == 'v' || w == 'c') {
                if (w == 'v') saveSlot(sc.x);
                else loadSlot(sc.x);
                continue;
            }
            SDL_PushEvent(&ev);
        }
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_QUIT: quit = true; break;
                case SDL_KEYDOWN:
                case SDL_KEYUP: {
                    if (e.key.repeat) break;
                    // F11 / Alt+Enter: window <-> full screen (not passed to the game)
                    const bool toggle = e.key.keysym.scancode == SDL_SCANCODE_F11 ||
                                        (e.key.keysym.scancode == SDL_SCANCODE_RETURN && (e.key.keysym.mod & KMOD_ALT));
                    if (toggle) {
                        if (e.type == SDL_KEYDOWN) {
                            fullscreen = !fullscreen;
                            SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
                        }
                        break;
                    }
                    // player keys (not passed to the game): F12 help, Ctrl+1..9 slot, Ctrl+S save, Ctrl+L load
                    const SDL_Scancode sk = e.key.keysym.scancode;
                    const bool ctrl = (e.key.keysym.mod & KMOD_CTRL) != 0;
                    const bool digit = sk >= SDL_SCANCODE_1 && sk <= SDL_SCANCODE_9;
                    if (sk == SDL_SCANCODE_F12 || (ctrl && (digit || sk == SDL_SCANCODE_S || sk == SDL_SCANCODE_L))) {
                        if (e.type != SDL_KEYDOWN) break;
                        if (sk == SDL_SCANCODE_F12) showHelp();
                        else if (digit) {
                            slot = 1 + (sk - SDL_SCANCODE_1);
                            const std::string w = slots.when(slot);
                            say(slotName(slot) + (w.empty() ? (it ? " - VUOTO" : " - EMPTY") : " - " + w));
                        } else if (sk == SDL_SCANCODE_S) saveSlot(slot);
                        else loadSlot(slot);
                        last = SDL_GetPerformanceCounter();  // no catch-up for the time spent here
                        break;
                    }
                    const int code = pcScancode(sk);
                    if (!code) break;
                    if (code & 0x100) game.dos->keyEvent(0xE0);
                    game.dos->keyEvent(uint8_t((code & 0x7F) | (e.type == SDL_KEYUP ? 0x80 : 0)));
                    break;
                }
                case SDL_MOUSEMOTION:
                    mx = e.motion.x;
                    my = e.motion.y;
                    sendMouse();
                    break;
                case SDL_MOUSEBUTTONDOWN:
                case SDL_MOUSEBUTTONUP: {
                    const int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 4;
                    buttons = e.type == SDL_MOUSEBUTTONDOWN ? (buttons | bit) : (buttons & ~bit);
                    mx = e.button.x;
                    my = e.button.y;
                    sendMouse();
                    break;
                }
            }
        }

        if (resync) {
            resync = false;
            sendMouse();
        }
        const Uint64 now = SDL_GetPerformanceCounter();
        double ms = double(now - last) * 1000.0 / double(SDL_GetPerformanceFrequency());
        last = now;
        game.run(std::min(ms, 50.0));
        audio.clear();
        game.dos->takeAudio(audio);
        if (audioDev && !audio.empty()) {
            // keep the latency low: if the queue grows (emulation ahead), drop
            const Uint32 queued = SDL_GetQueuedAudioSize(audioDev);
            if (queued == 0) {  // ran dry (start, or a slow frame): a little cushion against crackles
                const std::vector<int16_t> cushion(size_t(Miles::kOutRate) * 2 * 60 / 1000, 0);
                SDL_QueueAudio(audioDev, cushion.data(), Uint32(cushion.size() * 2));
            }
            if (queued < Uint32(Miles::kOutRate * 4 / 4))  // under 250 ms
                SDL_QueueAudio(audioDev, audio.data(), Uint32(audio.size() * 2));
        }

        if (game.dos->graphics()) {
            const int w = game.dos->screenW(), h = game.dos->screenH();
            if (w != texW || h != texH) {
                if (tex) SDL_DestroyTexture(tex);
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB555, SDL_TEXTUREACCESS_STREAMING, w, h);
                SDL_RenderSetLogicalSize(ren, w, h * (w == 320 ? 6 : 5) / 5);  // mode 13h: 4:3 aspect
                texW = w;
                texH = h;
            }
            SDL_UpdateTexture(tex, nullptr, game.dos->screen(), w * 2);
            SDL_RenderClear(ren);
            SDL_RenderCopy(ren, tex, nullptr, nullptr);
            if (!toast.empty() && SDL_TICKS_PASSED(SDL_GetTicks(), toastUntil)) {
                toast.clear();
                SDL_SetWindowTitle(win, "Ark of Time");
            }
            if (!toast.empty()) overlay::drawMessage(ren, w, toast);
        } else {
            SDL_RenderClear(ren);
        }
        if (wantWindowShot) {  // tests: what the player sees, before it is presented
            wantWindowShot = false;
            int ow = 0, oh = 0;
            SDL_GetRendererOutputSize(ren, &ow, &oh);
            if (SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormat(0, ow, oh, 32, SDL_PIXELFORMAT_ARGB8888)) {
                if (SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, sf->pixels, sf->pitch) == 0)
                    SDL_SaveBMP(sf, ("aotplay-win-" + std::to_string(shots++) + ".bmp").c_str());
                SDL_FreeSurface(sf);
            }
        }
        SDL_RenderPresent(ren);
    }
    game.report();
    if (audioDev) SDL_CloseAudioDevice(audioDev);
    if (tex) SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return game.failed() ? 1 : 0;
}
