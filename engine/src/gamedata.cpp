#include "gamedata.h"

#include <cctype>

// sizes of the 14 tables, in file order
static const size_t kTableSize[14] = {0x3960, 0x7C2E, 0x3D0, 0x1950, 0x17C64, 0x951, 0x1770,
                                      0x258,  0x320,  0x1AF4, 0x12C, 0x1100, 0x32A, 0xF4};
enum { T_ROOMS = 0, T_OBJECTS = 1, T_ANIMS = 3, T_FRAMES = 4, T_ANIM_FIRST = 12 };
enum { ROOM_REC = 0xD8, OBJ_REC = 0x22, ANIM_REC = 0x10, FRAME_REC = 0x0C };

bool GameData::load(const Bytes& data) {
    size_t pos = 0;
    for (int i = 0; i < 14; i++) {
        off_[i] = pos;
        pos += kTableSize[i];
    }
    off_[14] = pos;
    if (data.size() != pos) return false;
    data_ = data;
    return true;
}

const uint8_t* GameData::rec(int table, int index, int size) const {
    if (index < 0 || size_t(index + 1) * size > kTableSize[table]) return nullptr;
    return data_.data() + off_[table] + size_t(index) * size;
}

std::vector<RoomInfo> GameData::rooms() const {
    std::vector<RoomInfo> out;
    for (int i = 0; size_t(i + 1) * ROOM_REC <= kTableSize[T_ROOMS]; i++) {
        const uint8_t* r = rec(T_ROOMS, i, ROOM_REC);
        RoomInfo ri;
        ri.index = i;
        for (int k = 0; k < 4 && r[k]; k++) ri.name += char(std::toupper(r[k]));
        if (ri.name.empty()) continue;
        for (int k = 0; k < 52; k++) {
            const int v = rd16(r + 4 + 2 * k);
            if (!v) break;
            ri.objects.push_back(v);
        }
        for (int k = 0; k < 23; k++) {
            const int v = rd16(r + 0x6C + 2 * k);
            if (!v) break;
            ri.anims.push_back(v);
        }
        out.push_back(std::move(ri));
    }
    return out;
}

ObjInfo GameData::object(int i) const {
    ObjInfo o;
    if (const uint8_t* r = rec(T_OBJECTS, i, OBJ_REC)) {
        o.w = rd16(r);
        o.h = rd16(r + 2);
        o.x = rd16(r + 4);
        o.y = rd16(r + 6);
        o.flags = r[0x1F];
    }
    return o;
}

AnimInfo GameData::anim(int i) const {
    AnimInfo a;
    if (const uint8_t* r = rec(T_ANIMS, i, ANIM_REC)) {
        a.nframes = r[5];
        a.flags = r[0x0C];
    }
    return a;
}

Rect GameData::animFrame(int anim, int frame) const {
    Rect f;
    const uint8_t* first = rec(T_ANIM_FIRST, anim, 2);
    if (!first) return f;
    // entry first+0 is the bounding box, frames start at first+1
    if (const uint8_t* r = rec(T_FRAMES, rd16(first) + frame + 1, FRAME_REC)) {
        f.x = rd16(r);
        f.y = rd16(r + 2);
        f.w = rd16(r + 4);
        f.h = rd16(r + 6);
    }
    return f;
}
