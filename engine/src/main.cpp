// Ark of Time - new engine, first milestone: a room viewer that reads the original files.
//
//   aot [GAME_DIR] [ROOM]
//
// Keys: PgUp/PgDn room, arrows scroll, click = put Simon there, Q/E or wheel rotate him,
// +/- pose, Space play poses, T head frame, O objects, A animations, P panels, F1 help, Esc quit.
#include <SDL.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "archive.h"
#include "fsutil.h"
#include "gamedata.h"
#include "model3d.h"
#include "render.h"
#include "room.h"

namespace {

const int kScreenW = 640, kScreenH = 480;

const char* kHelp =
    "PagSu/PagGiu  stanza precedente/successiva\n"
    "Frecce        scorri le stanze larghe\n"
    "Clic sinistro metti Simon in quel punto del pavimento\n"
    "Q/E, rotella  ruota Simon\n"
    "+/-           posa precedente/successiva\n"
    "Spazio        riproduci le pose\n"
    "T             fotogramma del viso\n"
    "S             mostra/nascondi Simon\n"
    "O             oggetti: nessuno / mascherati / tutti\n"
    "A             animazioni on/off\n"
    "P             pannelli (verde pavimento, rosso ostacoli)\n"
    "F1            questo aiuto\n"
    "Esc           esci\n";

bool fileExists(const std::string& path) {
    SDL_RWops* rw = SDL_RWFromFile(path.c_str(), "rb");
    if (!rw) return false;
    SDL_RWclose(rw);
    return true;
}

struct Viewer {
    Resources res;
    GameData gd;
    Model hommo, palomb;
    Bytes textures;
    std::vector<RoomInfo> rooms;
    int roomIndex = 0;
    Room room;
    Canvas canvas;
    int scroll = 0;
    int objectsMode = 1;  // 0 none, 1 masked, 2 all
    bool anims = true, panels = false, showSimon = true, playing = false;
    Placement simon;
    int pose = 0, head = 0;
    double poseClock = 0, animClock = 0;

    bool init(const std::string& root, std::string& err) {
        if (!res.open(root, err)) return false;
        Bytes data;
        bool gotData = false;
        for (const char* l : {"I", "E", "F", "G", "S", "J"}) {
            if (res.get("AOTS", std::string("DATA") + l, data) && gd.load(data)) {
                gotData = true;
                break;
            }
        }
        if (!gotData) {
            err = "database DATAx non leggibile";
            return false;
        }
        Bytes b;
        if (res.get("AOT0", "HOMMO", b) && loadModel(b, hommo)) computeUVs(hommo);
        if (res.get("AOT0", "PALOMB", b)) loadModel(b, palomb);
        res.get("AOT0", "TEXTURES", textures);
        for (const RoomInfo& ri : gd.rooms()) {
            const TafArchive* found = nullptr;
            for (const auto& a : kRoomArchives)
                if (const TafArchive* t = res.archive(a); t && t->has(ri.name + "RO")) found = t;
            if (found) rooms.push_back(ri);
        }
        if (rooms.empty()) {
            err = "nessuna stanza trovata";
            return false;
        }
        return true;
    }

    const Model& model() const { return room.r3d.modelVerts == 365 ? palomb : hommo; }

    void load(int index) {
        roomIndex = (index % int(rooms.size()) + int(rooms.size())) % int(rooms.size());
        std::string err;
        if (!loadRoom(res, gd, rooms[roomIndex], room, err)) std::printf("! %s\n", err.c_str());
        canvas.resize(std::max(room.w, 1), std::max(room.h, 1));
        scroll = std::max(0, (room.w - kScreenW) / 2);
        pose = 0;
        // start on the first floor panel
        simon = Placement();
        if (room.has3d && !room.r3d.panels.empty()) {
            const Panel& p = room.r3d.panels[0];
            for (int k = 0; k < 4; k++) {
                simon.pos[0] += p.x[k] / 4;
                simon.pos[2] += p.z[k] / 4;
            }
            simon.pos[1] = p.ymin;
        }
        std::printf("stanza %s: %dx%d, %zu oggetti, %zu animazioni%s, 3D: %s\n", room.name.c_str(), room.w, room.h,
                    room.objects.size(), room.anims.size(), room.animsComplete ? "" : " (parziali)",
                    room.has3d ? (std::to_string(room.r3d.panels.size()) + " pannelli, " +
                                  std::to_string(room.r3d.actionFrames) + " pose d'azione")
                                     .c_str()
                               : "no");
    }

    void update(double dt) {
        animClock += dt;
        if (playing) {
            poseClock += dt;
            while (poseClock > 1 / 12.0) {
                poseClock -= 1 / 12.0;
                pose = (pose + 1) % int(std::max<size_t>(model().frames.size(), 1));
            }
        }
    }

    void draw() {
        std::copy(room.bg.begin(), room.bg.end(), canvas.px.begin());
        canvas.clearZ();
        for (const RoomObject& o : room.objects)
            if (objectsMode == 2 || (objectsMode == 1 && !o.full)) blit(canvas, o.sprite);
        if (anims) {
            const int tick = int(animClock * 12);  // original speed not known yet
            for (const RoomAnim& a : room.anims)
                if (!a.frames.empty()) {
                    const Sprite& s = a.frames[size_t(tick) % a.frames.size()];
                    if (!s.empty()) blit(canvas, s);
                }
        }
        if (showSimon && room.has3d) drawModel(canvas, room.r3d, model(), textures, pose, simon, head);
        if (panels && room.has3d) drawPanels(canvas, room.r3d);
    }

    void compose(std::vector<uint16_t>& screen) const {
        std::fill(screen.begin(), screen.end(), 0);
        const int h = std::min(room.h, kScreenH), w = std::min(room.w, kScreenW);
        for (int y = 0; y < h; y++)
            std::copy_n(&canvas.px[size_t(y) * canvas.w + scroll], w, &screen[size_t(y) * kScreenW]);
    }

    void click(int sx, int sy) {
        if (!room.has3d) return;
        float p[3];
        if (pickFloor(room.r3d, canvas, float(sx + scroll), float(sy), p)) {
            std::copy(p, p + 3, simon.pos);
            std::printf("Simon in (%.0f, %.0f, %.0f)\n", p[0], p[1], p[2]);
        } else {
            std::printf("nessun pannello sotto il cursore\n");
        }
    }

    std::string title() const {
        char buf[200];
        std::snprintf(buf, sizeof buf, "Ark of Time - stanza %s (%d/%zu) - posa %d - F1 aiuto", room.name.c_str(),
                      roomIndex + 1, rooms.size(), pose);
        return buf;
    }
};

}  // namespace

int main(int argc, char* argv[]) {
    std::string root = argc > 1 ? argv[1] : "";
    if (root.empty()) root = fileExists(findFileNoCase(".", "AOTS.TAF")) ? "." : "..";

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        std::fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    Viewer v;
    std::string err;
    if (!v.init(root, err)) {
        std::fprintf(stderr, "%s\n", err.c_str());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ark of Time", err.c_str(), nullptr);
        SDL_Quit();
        return 1;
    }
    int start = 0;
    const std::string want = argc > 2 ? argv[2] : "11A";
    for (size_t i = 0; i < v.rooms.size(); i++)
        if (v.rooms[i].name == want) start = int(i);
    std::printf("%s", kHelp);
    v.load(start);

    SDL_Window* win = SDL_CreateWindow("Ark of Time", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kScreenW * 2,
                                       kScreenH * 2, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    SDL_RenderSetLogicalSize(ren, kScreenW, kScreenH);
    SDL_Texture* tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB555, SDL_TEXTUREACCESS_STREAMING, kScreenW, kScreenH);
    std::vector<uint16_t> screen(size_t(kScreenW) * kScreenH);

    // --screenshot FILE: render one frame to a BMP and exit (for tests)
    std::string shot;
    for (int i = 1; i < argc; i++) {
        if (std::string(argv[i]) == "--screenshot" && i + 1 < argc) shot = argv[i + 1];
        if (std::string(argv[i]) == "--panels") v.panels = true;
    }

    Uint64 last = SDL_GetPerformanceCounter();
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN) {
                switch (e.key.keysym.sym) {
                    case SDLK_ESCAPE: running = false; break;
                    case SDLK_PAGEDOWN: v.load(v.roomIndex + 1); break;
                    case SDLK_PAGEUP: v.load(v.roomIndex - 1); break;
                    case SDLK_LEFT: v.scroll -= 32; break;
                    case SDLK_RIGHT: v.scroll += 32; break;
                    case SDLK_q: v.simon.yaw -= 0.2f; break;
                    case SDLK_e: v.simon.yaw += 0.2f; break;
                    case SDLK_PLUS: case SDLK_KP_PLUS: case SDLK_EQUALS: v.pose++; break;
                    case SDLK_MINUS: case SDLK_KP_MINUS: v.pose = std::max(0, v.pose - 1); break;
                    case SDLK_SPACE: v.playing = !v.playing; break;
                    case SDLK_t: v.head = (v.head + 1) % kHeadFrames; break;
                    case SDLK_s: v.showSimon = !v.showSimon; break;
                    case SDLK_o: v.objectsMode = (v.objectsMode + 1) % 3; break;
                    case SDLK_a: v.anims = !v.anims; break;
                    case SDLK_p: v.panels = !v.panels; break;
                    case SDLK_F1: std::printf("%s", kHelp); break;
                    default: break;
                }
                v.scroll = std::clamp(v.scroll, 0, std::max(0, v.room.w - kScreenW));
                if (!v.model().frames.empty()) v.pose %= int(v.model().frames.size());
            }
            if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) v.click(e.button.x, e.button.y);
            if (e.type == SDL_MOUSEWHEEL) v.simon.yaw += 0.2f * e.wheel.y;
        }
        const Uint64 now = SDL_GetPerformanceCounter();
        v.update(double(now - last) / SDL_GetPerformanceFrequency());
        last = now;

        v.draw();
        v.compose(screen);
        SDL_UpdateTexture(tex, nullptr, screen.data(), kScreenW * 2);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
        SDL_SetWindowTitle(win, v.title().c_str());

        if (!shot.empty()) {
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(screen.data(), kScreenW, kScreenH, 16, kScreenW * 2,
                                                                SDL_PIXELFORMAT_RGB555);
            SDL_SaveBMP(s, shot.c_str());
            SDL_FreeSurface(s);
            running = false;
        }
    }
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
