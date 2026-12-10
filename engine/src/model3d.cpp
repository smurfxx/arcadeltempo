#include "model3d.h"

#include <algorithm>
#include <cmath>

static const TexInfo kHommoTextures[] = {
    {1, 120, 57, 0, 5, 0},      // head (cylindrical, 6 frames)
    {5, 82, 51, 0, 3, 41040},   //
    {7, 80, 63, 0, 3, 45222},   //
    {0, 52, 57, 0, 9, 50262},   //
    {8, 51, 127, 0, 3, 53226},  //
    {4, 93, 92, 0, 5, 59703},   //
    {11, 42, 19, 0, 3, 68259},  //
};

const TexInfo* hommoTexture(int mat) {
    for (const auto& t : kHommoTextures)
        if (t.mat == mat) return &t;
    return nullptr;
}

bool loadModel(const Bytes& d, Model& m) {
    m = Model();
    if (d.size() < 8) return false;
    m.nverts = int(rd32(d.data()));
    const uint32_t nframes = rd32(d.data() + 4);
    size_t pos = 8;
    for (uint32_t f = 0; f < nframes; f++) {
        if (pos + 4 > d.size()) return false;
        const uint32_t n = rd32(&d[pos]);
        if (pos + 4 + size_t(n) * 12 > d.size()) return false;
        std::vector<Vertex> vs(n);
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t* p = &d[pos + 4 + i * 12];
            vs[i] = {rds16(p), rds16(p + 2), rds16(p + 4), rds16(p + 6), rds16(p + 8), rds16(p + 10)};
        }
        m.frames.push_back(std::move(vs));
        pos += 4 + size_t(n) * 12;
    }
    if (pos + 4 > d.size()) return false;
    const uint32_t nf = rd32(&d[pos]);
    if (pos + 4 + size_t(nf) * 8 > d.size()) return false;
    for (uint32_t i = 0; i < nf; i++) {
        const uint8_t* p = &d[pos + 4 + i * 8];
        Face f{rd16(p), rd16(p + 2), rd16(p + 4), rd16(p + 6)};
        if (f.a >= m.nverts || f.b >= m.nverts || f.c >= m.nverts) return false;
        m.faces.push_back(f);
    }
    return !m.frames.empty();
}

void computeUVs(Model& m) {
    const float kTwoPi = 6.2831853f;
    m.uv.assign(m.faces.size(), {});
    const auto& v0 = m.frames[0];
    for (const auto& t : kHommoTextures) {
        float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
        bool any = false;
        for (const auto& f : m.faces) {
            if (f.mat != t.mat) continue;
            any = true;
            for (int idx : {f.a, f.b, f.c}) {
                const float p[3] = {float(v0[idx].x), float(v0[idx].y), float(v0[idx].z)};
                for (int k = 0; k < 3; k++) {
                    mn[k] = std::min(mn[k], p[k]);
                    mx[k] = std::max(mx[k], p[k]);
                }
            }
        }
        if (!any) continue;
        const int mode = t.flags & 0xFE;
        for (size_t fi = 0; fi < m.faces.size(); fi++) {
            const Face& f = m.faces[fi];
            if (f.mat != t.mat) continue;
            auto& uv = m.uv[fi];
            const int ids[3] = {f.a, f.b, f.c};
            for (int k = 0; k < 3; k++) {
                const float x = v0[ids[k]].x, y = v0[ids[k]].y, z = v0[ids[k]].z;
                float u;
                const float v = (t.h - 1) * (mx[1] - y) / std::max(mx[1] - mn[1], 1.f);
                if (mode == 4) {
                    float a = std::atan2(x, z) + t.angle * kTwoPi / 360.f;
                    a = std::fmod(a, kTwoPi);
                    if (a < 0) a += kTwoPi;
                    u = (t.w - 1) * a / kTwoPi;
                } else if (mode == 2) {
                    u = (t.w - 1) * (mx[0] - x) / std::max(mx[0] - mn[0], 1.f);
                } else {
                    u = (t.w - 1) * (mx[2] - z) / std::max(mx[2] - mn[2], 1.f);
                }
                uv[k * 2] = u;
                uv[k * 2 + 1] = v;
            }
            if (mode == 4) {  // triangle across the seam: keep it on one side
                const float lo = std::min({uv[0], uv[2], uv[4]}), hi = std::max({uv[0], uv[2], uv[4]});
                if (hi - lo > t.w / 2.f)
                    for (int k = 0; k < 3; k++)
                        if (uv[k * 2] < t.w / 2.f) uv[k * 2] += t.w - 1;
            }
        }
    }
    m.textured = true;
}

// Action frames run to the end of the file; returns their count or -1.
static int parseFrames(const Bytes& d, size_t pos, uint32_t base) {
    int count = 0;
    while (pos < d.size()) {
        if (pos + 4 > d.size()) return -1;
        const uint32_t n = rd32(&d[pos]);
        size_t size = 4 + size_t(n) * 12;
        if (n != base) {  // pose with a prop: extra faces follow
            if (n > 4096 || pos + size + 4 > d.size()) return -1;
            size += 4 + size_t(rd32(&d[pos + size])) * 8;
        }
        pos += size;
        count++;
    }
    return pos == d.size() ? count : -1;
}

bool parseRoom3D(const Bytes& d, Room3D& r) {
    r = Room3D();
    if (d.size() < 0x34 + 4) return false;
    for (int i = 0; i < 3; i++) r.pos[i] = rds32(&d[i * 4]) / 65536.f;
    for (int i = 0; i < 9; i++) r.rot[i] = rds32(&d[12 + i * 4]) / 512.f;
    r.focal = rds32(&d[48]) / 65536.f;
    size_t pos = 0x34;
    const uint32_t nl = rd32(&d[pos]);
    pos += 4;
    if (pos + size_t(nl) * 28 + 24 + 4 > d.size()) return false;
    for (uint32_t i = 0; i < nl; i++) {
        const uint8_t* p = &d[pos + i * 28];
        Light l;
        for (int k = 0; k < 3; k++) {
            l.pos[k] = rds32(p + k * 4) / 65536.f;
            l.dir[k] = rds32(p + 12 + k * 4) / 16384.f;
        }
        l.value = rds32(p + 24) / 65536.f;
        r.lights.push_back(l);
    }
    pos += size_t(nl) * 28;
    for (int i = 0; i < 6; i++) r.bounds[i] = rdf32(&d[pos + i * 4]);
    pos += 24;
    const uint32_t np = rd32(&d[pos]);
    pos += 4;
    if (pos + size_t(np) * 40 > d.size()) return false;
    for (uint32_t i = 0; i < np; i++) {
        const uint8_t* p = &d[pos + i * 40];
        Panel pn;
        for (int k = 0; k < 4; k++) {
            pn.x[k] = rdf32(p + k * 8);
            pn.z[k] = rdf32(p + k * 8 + 4);
        }
        pn.ymin = rdf32(p + 32);
        pn.ymax = rdf32(p + 36);
        r.panels.push_back(pn);
    }
    pos += size_t(np) * 40;
    const size_t flatBytes = kFlatMats * kFlatLevels * 2, shadeBytes = 256 * kShadeLevels * 2;
    if (pos + flatBytes <= d.size()) {
        r.flat.resize(kFlatMats * kFlatLevels);
        for (size_t i = 0; i < r.flat.size(); i++) r.flat[i] = rd16(&d[pos + 2 * i]);
        pos += flatBytes;
    }
    if (pos + shadeBytes <= d.size()) {
        r.shade.resize(256 * kShadeLevels);
        for (size_t i = 0; i < r.shade.size(); i++) r.shade[i] = rd16(&d[pos + 2 * i]);
        pos += shadeBytes;
    }
    for (uint32_t base : {330u, 365u}) {
        const int n = parseFrames(d, pos, base);
        if (n >= 0) {
            r.modelVerts = int(base);
            r.actionFrames = n;
            return true;
        }
    }
    return false;
}
