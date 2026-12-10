// Software renderer on a RGB555 canvas (the original runs in 640x480x15bit).
#pragma once

#include <vector>

#include "model3d.h"
#include "sprite.h"

struct Canvas {
    int w = 0, h = 0;
    std::vector<uint16_t> px;
    std::vector<float> z;
    void resize(int w_, int h_);
    void clearZ();
};

void blit(Canvas& c, const Sprite& s);
void drawLine(Canvas& c, int x0, int y0, int x1, int y1, uint16_t color);

struct Placement {
    float pos[3] = {};
    float yaw = 0;  // radians, around y
};

// Draws a model frame with the room camera. Projection centre = canvas centre.
void drawModel(Canvas& c, const Room3D& r, const Model& m, const Bytes& textures, int frame, const Placement& at,
               int headFrame);

bool project(const Room3D& r, const Canvas& c, const float p[3], float& sx, float& sy);
// World point on a floor panel under a screen point; false if no panel is hit.
bool pickFloor(const Room3D& r, const Canvas& c, float sx, float sy, float out[3]);
// Outlines of the walk/obstacle panels.
void drawPanels(Canvas& c, const Room3D& r);
