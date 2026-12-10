#include "room.h"

bool loadRoom(const Resources& res, const GameData& gd, const RoomInfo& info, Room& room, std::string& err) {
    room = Room();
    room.name = info.name;

    Bytes bg;
    if (!res.find(info.name + "RO", kRoomArchives, bg) || bg.size() < 640 * 2) {
        err = "sfondo " + info.name + "RO mancante";
        return false;
    }
    // 384000 = 640x300, 614400 = 640x480, 768000 = 1280x300 (scrolling room)
    room.w = bg.size() == 768000 ? 1280 : 640;
    room.h = int(bg.size() / 2 / room.w);
    room.bg.resize(size_t(room.w) * room.h);
    for (size_t i = 0; i < room.bg.size(); i++) room.bg[i] = rd16(&bg[2 * i]);

    const Bytes ob = res.blob(info.name + "OB", kRoomArchives);
    if (!ob.empty()) {
        SpriteReader s(ob);
        for (int id : info.objects) {
            const ObjInfo o = gd.object(id);
            for (int kind = 0; kind < 2; kind++) {
                if (!(o.flags & (kind == 0 ? 0x01 : 0x02))) continue;
                RoomObject ro{id, kind == 0, {}};
                const bool ok = kind == 0 ? s.full(o.w, o.h, ro.sprite) : s.masked(o.w, o.h, ro.sprite);
                if (!ok) break;
                ro.sprite.x = o.x;
                ro.sprite.y = o.y;
                if (!ro.sprite.empty()) room.objects.push_back(std::move(ro));
            }
        }
    }

    const Bytes an = res.blob(info.name + "AN", kRoomArchives);
    if (!an.empty()) {
        SpriteReader s(an);
        for (int id : info.anims) {
            const AnimInfo a = gd.anim(id);
            RoomAnim ra{id, a.flags, {}};
            bool ok = true;
            for (int f = 0; f < a.nframes && ok; f++) {
                const Rect r = gd.animFrame(id, f);
                const int w = r.w <= 1280 ? r.w : 0;  // out-of-range rectangles are empty placeholders
                Sprite sp;
                ok = (a.flags & 0x02) ? s.masked(w, w ? r.h : 0, sp) : s.full(r.w, r.h, sp);
                sp.x = r.x;
                sp.y = r.y;
                if (ok) ra.frames.push_back(std::move(sp));
            }
            if (!ok) {
                room.animsComplete = false;
                break;
            }
            room.anims.push_back(std::move(ra));
        }
        if (s.remaining()) room.animsComplete = false;
    }

    const Bytes d3 = res.blob(info.name + "3D", kRoom3DArchives);
    room.has3d = !d3.empty() && parseRoom3D(d3, room.r3d);
    return true;
}
