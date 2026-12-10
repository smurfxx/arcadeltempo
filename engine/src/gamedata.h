// Game database DATAx (AOTS.TAF, AOT.EXE 0x1EC90). Only the decoded tables.
#pragma once

#include <string>
#include <vector>

#include "bytes.h"

struct RoomInfo {
    int index;
    std::string name;  // resource prefix, e.g. "11A"
    std::vector<int> objects;
    std::vector<int> anims;
};

struct ObjInfo {
    int w = 0, h = 0, x = 0, y = 0, flags = 0;  // flags: 0x01 full rectangle, 0x02 masked
};

struct AnimInfo {
    int nframes = 0, flags = 0;  // flags & 0x02: masked frames
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
};

class GameData {
public:
    bool load(const Bytes& data);
    std::vector<RoomInfo> rooms() const;
    ObjInfo object(int i) const;
    AnimInfo anim(int i) const;
    Rect animFrame(int anim, int frame) const;

private:
    const uint8_t* rec(int table, int index, int size) const;
    Bytes data_;
    size_t off_[15] = {};
};
