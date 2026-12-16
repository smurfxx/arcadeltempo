// Ark of Time running on the x86 interpreter: the original AOT.EXE logic (read from the
// user's AOT.EX_ at runtime) with DOS, DOS/4GW, BIOS, VESA, mouse, keyboard and timer
// provided natively, shown in an SDL window.
//
//   aotplay [GAME_DIR] [--save DIR] [--scale N] [--fullscreen] [--lang E|I|F|G|S|J] [--subtitles on|off] [--nosound]
//           [--seconds S --screenshot FILE.bmp]
//   aotplay --prepare --game=COPY --out FOLDER      (setup step for launchers: see prepare.h)
//
// Without GAME_DIR the game is looked for in the current folder and in "gioco" or "game" next to
// the program; when it is not there a window says what to do.
// --lang picks the language of the texts (default: the system's, if the game has it);
// the speech is the one on the CD. Movie subtitles start on when the texts are not in English
// (the language of the speech), --subtitles overrides; F1 toggles them during a movie. F11 or Alt+Enter switch between window and full screen.
// The window starts at the largest whole multiple of 640x480 that fits the screen.
//
// An overlay inside the game picture (ui/menu): at the first start a card with the disclaimer
// and the controls; F12 opens the pause menu (save states with pictures, controls, options,
// about, quit) and the game stands still while it is open.
// Save states of the whole emulated machine: Ctrl+1..9 picks the quick slot, Ctrl+S saves,
// Ctrl+L loads; the files go to <save folder>/stati/slotN.aots (+ slotN.bmp, the picture).
// Volume and full screen are remembered in <save folder>/aotplay.cfg.
// Game controllers work too (see pad.h): sticks for the pointer, A / B for the mouse buttons,
// Start for the menu. On a Steam Deck (or in Steam's gaming mode) the game starts in full screen.
//
// Under RecompLauncher (RECOMPLAUNCHER_DATA set) saves and settings go to that folder when --save is
// not given, and RECOMPLAUNCHER_MODE=bigpicture starts in full screen (not stored in the settings).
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
#include <map>
#include <string>
#include <vector>

#include <sys/stat.h>

#include "bytes.h"
#include "fsutil.h"
#include "pad.h"
#include "prepare.h"
#include "ui/font.h"
#include "ui/menu.h"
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

bool hasGame(const std::string& dir) {
    std::error_code ec;
    return std::filesystem::is_regular_file(findFileNoCase(dir, "AOT.EX_"), ec);
}

// Without GAME_DIR: the current folder, then "gioco" or "game" next to the program or in the
// current folder, then the program's own folder. Empty when none has the game.
std::string findGameDir() {
    std::vector<std::string> dirs{"."};
    std::string base;
    if (char* b = SDL_GetBasePath()) {
        base = b;
        SDL_free(b);
    }
    for (const char* sub : {"gioco", "game"}) {
        if (!base.empty()) dirs.push_back((std::filesystem::path(base) / sub).string());
        dirs.push_back(sub);
    }
    if (!base.empty()) dirs.push_back(base);
    for (const std::string& d : dirs)
        if (hasGame(d)) return d;
    return {};
}

// The folder for saves and settings. In earlier versions it was ".../Trecision/ArkOfTime": saves
// found there are moved to the new one the first time.
std::string defaultSaveDir() {
    namespace fs = std::filesystem;
    char* pref = SDL_GetPrefPath("arcadeltempo", "ArkOfTime");
    if (!pref) return "save";
    const std::string dir = pref;
    SDL_free(pref);
    std::error_code ec;
    const fs::path now = fs::path(dir).parent_path();  // the trailing separator makes an empty last part
    const fs::path old = now.parent_path().parent_path() / "Trecision" / "ArkOfTime";
    if (fs::is_directory(old, ec) && fs::is_empty(now, ec)) {
        bool all = true;
        for (const auto& e : fs::directory_iterator(old, ec)) {
            std::error_code mv;
            fs::rename(e.path(), now / e.path().filename(), mv);
            if (mv) {  // another drive: copy instead
                fs::copy(e.path(), now / e.path().filename(), fs::copy_options::recursive, mv);
                if (mv) all = false;
            }
        }
        std::printf("salvataggi spostati da %s a %s\n", old.string().c_str(), now.string().c_str());
        if (all) {
            fs::remove_all(old, ec);
            fs::remove(old.parent_path(), ec);  // only if empty
        }
    }
    return dir;
}

// ---------------------------------------------------------------- player settings

// <save folder>/aotplay.cfg: "name=value" lines
struct Settings {
    int volume = 100;
    bool fullscreen = false;
    std::string path;
    void load() {
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) return;
        char line[128];
        while (std::fgets(line, sizeof line, f)) {
            int v = 0;
            if (std::sscanf(line, "volume=%d", &v) == 1) volume = std::clamp(v, 0, 100);
            else if (std::sscanf(line, "fullscreen=%d", &v) == 1) fullscreen = v != 0;
        }
        std::fclose(f);
    }
    void save() const {
        if (FILE* f = std::fopen(path.c_str(), "wb")) {
            std::fprintf(f, "volume=%d\nfullscreen=%d\n", volume, fullscreen ? 1 : 0);
            std::fclose(f);
        }
    }
};

// 160x120 picture of the game screen (RGB555) for the save slot cards
bool saveThumb(const std::string& path, const uint16_t* px, int w, int h) {
    const int tw = 160, th = 120;
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, tw, th, 24, SDL_PIXELFORMAT_RGB24);
    if (!s) return false;
    for (int y = 0; y < th; y++) {
        const int y0 = y * h / th, y1 = std::max(y0 + 1, (y + 1) * h / th);
        uint8_t* row = static_cast<uint8_t*>(s->pixels) + y * s->pitch;
        for (int x = 0; x < tw; x++) {
            const int x0 = x * w / tw, x1 = std::max(x0 + 1, (x + 1) * w / tw);
            int r = 0, g = 0, b = 0, n = 0;
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++) {
                    const uint16_t p = px[sy * w + sx];
                    r += (p >> 10) & 31;
                    g += (p >> 5) & 31;
                    b += p & 31;
                    n++;
                }
            row[x * 3 + 0] = uint8_t(r * 255 / (31 * n));
            row[x * 3 + 1] = uint8_t(g * 255 / (31 * n));
            row[x * 3 + 2] = uint8_t(b * 255 / (31 * n));
        }
    }
    const bool ok = SDL_SaveBMP(s, path.c_str()) == 0;
    SDL_FreeSurface(s);
    return ok;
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
    std::string thumb(int n) const { return (std::filesystem::path(dir) / ("slot" + std::to_string(n) + ".bmp")).string(); }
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
            const bool it = std::toupper(uint8_t(dos->language)) == 'I';
            err = (it ? "impossibile scrivere " : "cannot write ") + path;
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
            if (err.empty()) err = std::toupper(uint8_t(dos->language)) == 'I' ? "errore" : "error";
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
    for (int i = 1; i < argc; i++)
        if (std::strcmp(argv[i], "--prepare") == 0) return runPrepare(argc, argv);
    std::string root, saveDir, shot;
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
    // RecompLauncher keeps everything the game writes in the game's own data folder
    const char* launcherData = std::getenv("RECOMPLAUNCHER_DATA");
    if (saveDir.empty() && launcherData && *launcherData) saveDir = launcherData;
    if (saveDir.empty()) saveDir = defaultSaveDir();
#ifdef _WIN32
    if (seconds <= 0) {  // no console on Windows: the messages go to <save folder>/aotplay.log
        std::error_code ec;
        std::filesystem::create_directories(saveDir, ec);
        const std::string log = (std::filesystem::path(saveDir) / "aotplay.log").string();
        if (std::freopen(log.c_str(), "w", stdout)) std::setvbuf(stdout, nullptr, _IOLBF, 1024);
        std::freopen(log.c_str(), "a", stderr);
    }
#endif

    Game game;
    if (!language) language = systemLanguage();
    if (subtitles < 0) subtitles = std::toupper(uint8_t(language)) != 'E';
    const bool askedDir = !root.empty();
    if (root.empty()) root = findGameDir();
    if (root.empty() || !hasGame(root)) {
        // nobody sees the terminal when the program is opened with a double click: say it in a window
        const bool itMsg = std::toupper(uint8_t(language)) == 'I';
        const std::string where = askedDir ? " in " + root : std::string();
        const std::string msg =
            itMsg ? "File di Ark of Time non trovati" + where +
                        ".\n\nCopia tutto il contenuto del CD originale (AOT.EX_, AOTS.TAF, ...) nella cartella "
                        "\"gioco\" accanto ad aotplay, oppure indica la cartella del gioco: aotplay CARTELLA."
                  : "Ark of Time game files not found" + where +
                        ".\n\nCopy all the contents of the original CD (AOT.EX_, AOTS.TAF, ...) into the folder "
                        "\"game\" next to aotplay, or give the game folder: aotplay FOLDER.";
        std::fprintf(stderr, "%s\n", msg.c_str());
        if (seconds <= 0) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ark of Time", msg.c_str(), nullptr);
        return 1;
    }
    if (!game.start(root, saveDir, sound, language, subtitles != 0)) return 1;

    if (seconds > 0) {  // headless test run
        game.run(seconds * 1000);
        game.report();
        if (!shot.empty() && game.dos->graphics())
            saveBmp(shot, game.dos->screen(), game.dos->screenW(), game.dos->screenH());
        return game.failed() ? 1 : 0;
    }

    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");  // real pixels, not a blurry stretch
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    const bool it = std::toupper(uint8_t(language)) == 'I';
    std::error_code fsErr;
    std::filesystem::create_directories(saveDir, fsErr);
    Slots slots;
    slots.dir = (std::filesystem::path(saveDir) / "stati").string();
    slots.it = it;
    int slot = 1;
    Settings settings;
    settings.path = (std::filesystem::path(saveDir) / "aotplay.cfg").string();
    settings.load();
    if (fullscreen) settings.fullscreen = true;
    else fullscreen = settings.fullscreen;
    const bool handheld = pad::handheld();
    if (handheld) fullscreen = true;  // Steam Deck: always the whole screen (not stored in the settings)
    const char* launcherMode = std::getenv("RECOMPLAUNCHER_MODE");
    if (launcherMode && std::strcmp(launcherMode, "bigpicture") == 0) fullscreen = true;  // played with a controller
    // once there, the start card is not shown any more
    const std::string seenMark = (std::filesystem::path(saveDir) / "avvertenze-lette").string();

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

    // where the 4:3 game picture goes, in renderer output pixels (they differ from window
    // coordinates on high-DPI screens)
    SDL_Rect area{0, 0, 640, 480};
    auto layout = [&]() {
        int ow = 640, oh = 480;
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        area.w = std::min(ow, oh * 4 / 3);
        area.h = area.w * 3 / 4;
        area.x = (ow - area.w) / 2;
        area.y = (oh - area.h) / 2;
    };
    auto toOutput = [&](int wx, int wy, int& ox, int& oy) {
        int ww = 0, wh = 0, ow = 0, oh = 0;
        SDL_GetWindowSize(win, &ww, &wh);
        SDL_GetRendererOutputSize(ren, &ow, &oh);
        ox = ww > 0 ? wx * ow / ww : wx;
        oy = wh > 0 ? wy * oh / wh : wy;
    };

    // ---- the overlay: start card, pause menu (F12), messages
    auto text = std::make_unique<ui::Text>(ren);
    if (!text->load()) std::fprintf(stderr, "nessun font di sistema trovato: il menu usa lettere semplici\n");
    ui::MenuHost host;
    auto menu = std::make_unique<ui::Menu>(ren, *text, host);
    std::map<int, SDL_Texture*> thumbs;  // slot pictures, loaded when the menu shows them
    auto dropThumb = [&](int n) {
        auto f = thumbs.find(n);
        if (f == thumbs.end()) return;
        if (f->second) SDL_DestroyTexture(f->second);
        thumbs.erase(f);
    };
    bool quit = false;
    auto setFullscreen = [&](bool on) {
        fullscreen = on;
        SDL_SetWindowFullscreen(win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        settings.fullscreen = on;
        settings.save();
    };
    const std::string slotWord = "Slot ";
    auto saveSlot = [&](int n) -> bool {
        std::string err;
        if (!game.saveTo(slots.path(n), err)) {
            menu->toast((it ? "Salvataggio non riuscito: " : "Save failed: ") + err, 6000);
            return false;
        }
        if (game.dos->graphics()) saveThumb(slots.thumb(n), game.dos->screen(), game.dos->screenW(), game.dos->screenH());
        else std::filesystem::remove(slots.thumb(n), fsErr);
        dropThumb(n);
        menu->toast(slotWord + std::to_string(n) + (it ? " salvato" : " saved"));
        return true;
    };
    bool resync = false;  // after a load the game must learn where the mouse is
    auto loadSlot = [&](int n) -> bool {
        std::string err;
        if (game.loadFrom(slots.path(n), err)) {
            menu->toast(slotWord + std::to_string(n) + (it ? " caricato" : " loaded"));
            if (audioDev) SDL_ClearQueuedAudio(audioDev);
            resync = true;
            return true;
        }
        if (err.empty()) menu->toast(slotWord + std::to_string(n) + (it ? " vuoto" : " empty"));
        else menu->toast((it ? "Impossibile caricare lo slot " : "Cannot load slot ") + std::to_string(n) + ": " + err, 6000);
        return false;
    };
    host.italian = it;
    host.saveFolder = slots.dir;
    host.slotWhen = [&](int n) { return slots.when(n); };
    host.slotThumb = [&](int n) -> SDL_Texture* {
        auto f = thumbs.find(n);
        if (f != thumbs.end()) return f->second;
        SDL_Texture* t = nullptr;
        if (SDL_Surface* s = SDL_LoadBMP(slots.thumb(n).c_str())) {
            t = SDL_CreateTextureFromSurface(ren, s);
            SDL_FreeSurface(s);
#if SDL_VERSION_ATLEAST(2, 0, 12)
            if (t) SDL_SetTextureScaleMode(t, SDL_ScaleModeLinear);
#endif
        }
        thumbs[n] = t;
        return t;
    };
    host.quickSlot = [&]() { return slot; };
    host.save = saveSlot;
    host.load = loadSlot;
    host.quit = [&]() { quit = true; };
    host.fullscreen = [&]() { return fullscreen; };
    host.toggleFullscreen = [&]() { setFullscreen(!fullscreen); };
    host.volume = [&]() { return settings.volume; };
    host.setVolume = [&](int v) {
        settings.volume = v;
        settings.save();
    };
    pad::Pads pads;
    host.gamepad = [&]() { return pads.any(); };
    host.handheld = handheld;
    host.welcomeAtStart = [&]() { return !std::filesystem::exists(seenMark, fsErr); };
    host.setWelcomeAtStart = [&](bool on) {
        if (on) std::filesystem::remove(seenMark, fsErr);
        else if (FILE* f = std::fopen(seenMark.c_str(), "wb")) std::fclose(f);
    };
    if (host.welcomeAtStart()) menu->open(ui::Menu::Screen::Welcome);
    else if (handheld) menu->toast(it ? "Start: menu, salvataggi e comandi" : "Start: menu, saves and controls", 4000);
    else menu->toast(it ? "F12: menu, salvataggi e comandi" : "F12: menu, saves and controls", 4000);

    int buttons = 0, mx = 0, my = 0;  // the mouse in game screen pixels
    float ptrX = 0.5f, ptrY = 0.5f;      // the same, 0..1 across the screen (moved by the controller)
    auto sendMouse = [&]() { game.dos->mouseEvent(mx, my, buttons); };
    auto screenSize = [&](int& sw, int& sh) {
        const bool g = game.dos->graphics();
        sw = g ? game.dos->screenW() : 640;
        sh = g ? game.dos->screenH() : 480;
    };
    auto gameMouse = [&](int wx, int wy) {
        int ox = 0, oy = 0;
        toOutput(wx, wy, ox, oy);
        int sw = 640, sh = 480;
        screenSize(sw, sh);
        mx = std::clamp((ox - area.x) * sw / std::max(1, area.w), 0, sw - 1);
        my = std::clamp((oy - area.y) * sh / std::max(1, area.h), 0, sh - 1);
        ptrX = (mx + 0.5f) / sw;
        ptrY = (my + 0.5f) / sh;
    };
    // controller buttons pressed in the menu: their release does not reach the game
    Uint32 padMenuButtons = 0;
    // keys and buttons pressed in the menu: their release does not reach the game
    std::vector<bool> menuKeys(SDL_NUM_SCANCODES, false);
    int menuButtons = 0;

    // AOTPLAY_EVENTS (tests): "seconds:what[:x:y]" separated by commas, what = m (move),
    // l / L (left down / up), r / R (right), k<hex> (key, SDL scancode), s (save aotplay-N.bmp), q (quit),
    // v / c (save / load the state slot given as x), p (save the whole window, overlay included, as aotplay-win-N.bmp),
    // j<N> / J<N> (virtual controller button N down / up, SDL_GameControllerButton), a:axis:value (its stick);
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
    // a virtual controller for the scripted j / J / a events, there from the start like a real one
    SDL_Joystick* virtualPad = nullptr;
#if SDL_VERSION_ATLEAST(2, 0, 14)
    for (const Scripted& sc : script)
        if (!virtualPad && (sc.what[0] == 'j' || sc.what[0] == 'J' || sc.what[0] == 'a')) {
            const int index = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX,
                                                        SDL_CONTROLLER_BUTTON_MAX, 0);
            if (index >= 0) virtualPad = SDL_JoystickOpen(index);
            if (!virtualPad) std::fprintf(stderr, "controller virtuale: %s\n", SDL_GetError());
        }
#endif
    size_t nextScripted = 0;
    bool wantWindowShot = false;
    int shots = 0;
    const Uint64 start = SDL_GetPerformanceCounter();

    Uint64 last = SDL_GetPerformanceCounter();
    bool wasOpen = false;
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
            } else if (w == 'j' || w == 'J' || w == 'a') {
#if SDL_VERSION_ATLEAST(2, 0, 14)
                if (virtualPad) {
                    if (w == 'a') SDL_JoystickSetVirtualAxis(virtualPad, sc.x, Sint16(sc.y));
                    else SDL_JoystickSetVirtualButton(virtualPad, std::atoi(sc.what.c_str() + 1), w == 'j');
                }
#endif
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
                    const SDL_Scancode sk = e.key.keysym.scancode;
                    const bool down = e.type == SDL_KEYDOWN;
                    if (e.key.repeat && !(down && menu->isOpen())) break;  // the menu takes repeated arrows
                    if (!down && sk < SDL_NUM_SCANCODES && menuKeys[sk]) {
                        menuKeys[sk] = false;
                        break;
                    }
                    // F11 / Alt+Enter: window <-> full screen (not passed to the game)
                    if (sk == SDL_SCANCODE_F11 || (sk == SDL_SCANCODE_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                        if (down && !e.key.repeat) setFullscreen(!fullscreen);
                        break;
                    }
                    if (menu->isOpen()) {
                        if (down) {
                            if (sk < SDL_NUM_SCANCODES) menuKeys[sk] = true;
                            menu->key(sk);
                        }
                        break;
                    }
                    // player keys (not passed to the game): F12 menu, Ctrl+1..9 slot, Ctrl+S save, Ctrl+L load
                    const bool ctrl = (e.key.keysym.mod & KMOD_CTRL) != 0;
                    const bool digit = sk >= SDL_SCANCODE_1 && sk <= SDL_SCANCODE_9;
                    if (sk == SDL_SCANCODE_F12 || (ctrl && (digit || sk == SDL_SCANCODE_S || sk == SDL_SCANCODE_L))) {
                        if (!down) break;
                        if (sk == SDL_SCANCODE_F12) {
                            menuKeys[sk] = true;
                            menu->open(ui::Menu::Screen::Pause);
                        } else if (digit) {
                            slot = 1 + (sk - SDL_SCANCODE_1);
                            const std::string w = slots.when(slot);
                            menu->toast((it ? "Slot rapido " : "Quick slot ") + std::to_string(slot) + " · " +
                                        (w.empty() ? (it ? "vuoto" : "empty") : w));
                        } else if (sk == SDL_SCANCODE_S) saveSlot(slot);
                        else loadSlot(slot);
                        last = SDL_GetPerformanceCounter();  // no catch-up for the time spent here
                        break;
                    }
                    const int code = pcScancode(sk);
                    if (!code) break;
                    if (code & 0x100) game.dos->keyEvent(0xE0);
                    game.dos->keyEvent(uint8_t((code & 0x7F) | (down ? 0 : 0x80)));
                    break;
                }
                case SDL_CONTROLLERDEVICEADDED: {
                    const bool first = !pads.any();
                    pads.add(e.cdevice.which);
                    if (first && pads.any() && !handheld && !menu->isOpen())
                        menu->toast(it ? "Controller collegato: Start apre il menu" : "Controller connected: Start opens the menu");
                    break;
                }
                case SDL_CONTROLLERDEVICEREMOVED: pads.remove(e.cdevice.which); break;
                case SDL_CONTROLLERBUTTONDOWN:
                case SDL_CONTROLLERBUTTONUP: {
                    const Uint8 b = e.cbutton.button;
                    const bool down = e.type == SDL_CONTROLLERBUTTONDOWN;
                    const Uint32 bbit = 1u << (b & 31);
                    if (!down && (padMenuButtons & bbit)) {
                        padMenuButtons &= ~bbit;
                        break;
                    }
                    if (menu->isOpen()) {
                        const SDL_Scancode k = pad::menuKey(b);
                        if (down && k != SDL_SCANCODE_UNKNOWN) {
                            padMenuButtons |= bbit;
                            menu->key(k);
                        }
                        break;
                    }
                    auto gameKey = [&](uint8_t code) { game.dos->keyEvent(uint8_t(code | (down ? 0 : 0x80))); };
                    switch (pad::actionFor(b)) {
                        case pad::Action::LeftClick:
                        case pad::Action::RightClick: {
                            const int bit = pad::actionFor(b) == pad::Action::LeftClick ? 1 : 2;
                            buttons = down ? (buttons | bit) : (buttons & ~bit);
                            sendMouse();
                            break;
                        }
                        case pad::Action::Menu:
                            if (down) {
                                padMenuButtons |= bbit;
                                menu->open(ui::Menu::Screen::Pause);
                            }
                            break;
                        case pad::Action::Escape: gameKey(0x01); break;
                        case pad::Action::Yes: gameKey(0x15); break;
                        case pad::Action::No: gameKey(0x31); break;
                        case pad::Action::Subtitles: gameKey(0x3B); break;
                        case pad::Action::QuickSave:
                            if (down) {
                                saveSlot(slot);
                                last = SDL_GetPerformanceCounter();
                            }
                            break;
                        case pad::Action::None: break;
                    }
                    break;
                }
                case SDL_MOUSEMOTION:
                    if (menu->isOpen()) {
                        int ox = 0, oy = 0;
                        toOutput(e.motion.x, e.motion.y, ox, oy);
                        menu->mouseMove(ox, oy);
                    } else {
                        gameMouse(e.motion.x, e.motion.y);
                        sendMouse();
                    }
                    break;
                case SDL_MOUSEBUTTONDOWN:
                case SDL_MOUSEBUTTONUP: {
                    const int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : 4;
                    const bool down = e.type == SDL_MOUSEBUTTONDOWN;
                    if (!down && (menuButtons & bit)) {
                        menuButtons &= ~bit;
                        break;
                    }
                    if (menu->isOpen()) {
                        if (down) {
                            menuButtons |= bit;
                            int ox = 0, oy = 0;
                            toOutput(e.button.x, e.button.y, ox, oy);
                            if (bit == 1) menu->mouseDown(ox, oy);
                            else menu->mouseMove(ox, oy);
                        }
                        break;
                    }
                    buttons = down ? (buttons | bit) : (buttons & ~bit);
                    gameMouse(e.button.x, e.button.y);
                    sendMouse();
                    break;
                }
            }
        }

        // the game stands still while a menu is open
        const bool open = menu->isOpen();
        if (open != wasOpen) {
            wasOpen = open;
            SDL_ShowCursor(open ? SDL_ENABLE : SDL_DISABLE);
            if (audioDev) {
                SDL_ClearQueuedAudio(audioDev);
                SDL_PauseAudioDevice(audioDev, open ? 1 : 0);
            }
            if (!open) {
                buttons = 0;
                resync = true;
            }
            last = SDL_GetPerformanceCounter();
        }
        if (resync && !open) {
            resync = false;
            sendMouse();
        }
        const Uint64 now = SDL_GetPerformanceCounter();
        double ms = double(now - last) * 1000.0 / double(SDL_GetPerformanceFrequency());
        last = now;
        if (open) {
            const SDL_Scancode k = pads.menuRepeat(SDL_GetTicks());
            if (k != SDL_SCANCODE_UNKNOWN) menu->key(k);
        } else if (pads.any()) {  // the controller moves the pointer
            float vx = 0, vy = 0;
            pads.velocity(vx, vy);
            if (vx != 0 || vy != 0) {
                const float dt = float(std::min(ms, 50.0) / 1000.0);
                ptrX = std::clamp(ptrX + vx * dt, 0.0f, 0.9999f);
                ptrY = std::clamp(ptrY + vy * dt, 0.0f, 0.9999f);
                int sw = 640, sh = 480;
                screenSize(sw, sh);
                const int nx = int(ptrX * sw), ny = int(ptrY * sh);
                if (nx != mx || ny != my) {
                    mx = nx;
                    my = ny;
                    sendMouse();
                }
            }
        }
        if (!open) {
            game.run(std::min(ms, 50.0));
            audio.clear();
            game.dos->takeAudio(audio);
            if (settings.volume < 100)
                for (int16_t& s : audio) s = int16_t(s * settings.volume / 100);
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
        }

        layout();
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        const bool picture = game.dos->graphics();
        if (picture) {
            const int w = game.dos->screenW(), h = game.dos->screenH();
            if (w != texW || h != texH) {
                if (tex) SDL_DestroyTexture(tex);
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB555, SDL_TEXTUREACCESS_STREAMING, w, h);
                texW = w;
                texH = h;
            }
#if SDL_VERSION_ATLEAST(2, 0, 12)
            const bool whole = area.w % w == 0 && area.h % h == 0;
            SDL_SetTextureScaleMode(tex, whole ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
#endif
            if (!open) SDL_UpdateTexture(tex, nullptr, game.dos->screen(), w * 2);
            SDL_RenderCopy(ren, tex, nullptr, &area);  // mode 13h (320x200) stretched to 4:3 as well
        }
        menu->draw(area, picture);
        menu->drawToast(area);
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
    for (auto& [n, t] : thumbs)
        if (t) SDL_DestroyTexture(t);
    menu.reset();  // their textures go before the renderer
    text.reset();
    if (tex) SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return game.failed() ? 1 : 0;
}
