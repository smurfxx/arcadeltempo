// A room: background, objects, animations and 3D data.
#pragma once

#include <string>
#include <vector>

#include "archive.h"
#include "gamedata.h"
#include "model3d.h"
#include "sprite.h"

struct RoomObject {
    int id;
    bool full;  // stored as a full rectangle (else masked)
    Sprite sprite;
};

struct RoomAnim {
    int id;
    int flags;
    std::vector<Sprite> frames;  // empty sprites are placeholders
};

struct Room {
    std::string name;
    int w = 0, h = 0;
    std::vector<uint16_t> bg;  // RGB555 w*h
    std::vector<RoomObject> objects;
    std::vector<RoomAnim> anims;
    bool animsComplete = true;  // false where the frame table does not match the data (5 rooms)
    bool has3d = false;
    Room3D r3d;
};

bool loadRoom(const Resources& res, const GameData& gd, const RoomInfo& info, Room& room, std::string& err);
