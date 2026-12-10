// 3D characters (HOMMO, PALOMB) and room 3D data (xxy3D). See FORMATS.md.
#pragma once

#include <array>
#include <vector>

#include "bytes.h"

struct Vertex {
    int16_t x, y, z;     // model units: 16 = 1 world unit, y up, feet at 0
    int16_t nx, ny, nz;  // unit normal * 16384
};

struct Face {
    uint16_t a, b, c, mat;
};

// Texture table hard coded in AOT.EXE (0x10A70), valid for HOMMO.
struct TexInfo {
    int mat, w, h, angle, flags, offset;  // flags & 0xFE: 4 cylindrical, 2 planar X, else planar Z
};
const TexInfo* hommoTexture(int mat);
const int kHeadFrames = 6;  // lip-sync frames of material 1, one after the other

struct Model {
    int nverts = 0;
    std::vector<std::vector<Vertex>> frames;
    std::vector<Face> faces;
    std::vector<std::array<float, 6>> uv;  // per face: u0 v0 u1 v1 u2 v2, in texels
    bool textured = false;
};

bool loadModel(const Bytes& data, Model& m);
// UVs as AOT.EXE 0x27D20 computes them at start-up, from frame 0.
void computeUVs(Model& m);

struct Light {
    float pos[3], dir[3], value;
};

struct Panel {  // floor / obstacle area: quadrilateral in x,z between ymin and ymax
    float x[4], z[4], ymin, ymax;
};

struct Room3D {
    float pos[3] = {};  // camera position
    float rot[9] = {};  // rows = camera axes
    float focal = 0;
    std::vector<Light> lights;
    float bounds[6] = {};  // xmin xmax ymin ymax zmin zmax
    std::vector<Panel> panels;
    std::vector<uint16_t> flat;   // [20][362] RGB555 ramps of untextured materials (bright -> dark)
    std::vector<uint16_t> shade;  // [256][91] texel index x light level
    int modelVerts = 0;           // 330 = HOMMO, 365 = PALOMB
    int actionFrames = 0;
};
enum { kFlatMats = 20, kFlatLevels = 362, kShadeLevels = 91 };

bool parseRoom3D(const Bytes& data, Room3D& r);
