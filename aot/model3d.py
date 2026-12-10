"""3D characters (HOMMO = Simon, PALOMB = Simon in diving suit) and room 3D data.

Reverse engineered from AOT.EXE: model loader 0x11550, texture setup 0x10A70,
UV generation 0x27D20, face renderer 0x2A100, room 3D loader 0x2BBB0.

Model (TAF entry, e.g. HOMMO):
    u32 nverts, u32 nframes
    nframes x { u32 n (= nverts); n x vertex }
    u32 nfaces; nfaces x { u16 a, b, c, material }
Vertex (12 bytes): i16 x, y, z (model units, 16 = 1 world unit, y up, feet at 0)
                   i16 nx, ny, nz (unit normal * 16384)

Room 3D (xxy3D[n] in AOT31..AOT34):
    camera   13 x i32: position (16.16), 3x3 rotation (/512, rows), focal (16.16)
    u32 nlights; nlights x 28 bytes (i32 x,y,z 16.16; i32 dx,dy,dz /16384; i32 ?)
    6 x f32  room bounds: xmin, xmax, ymin, ymax, zmin, zmax
    u32 npanels; npanels x { f32 x,z corners[4]; f32 ymin, ymax }  floor / obstacles
    optional u16 flat[20][362]   colour ramps (RGB555, bright -> dark) of untextured materials
    optional u16 shade[256][91]  texture palette: texel index x light level (RGB555)
    action frames until the end: { u32 n; n x vertex;
                                   if n != model nverts: u32 m; m x face }  (extra = prop)
Projection: c = R * (p - pos); screen = (W/2 + f*c.x/c.z, 150 + f*c.y/c.z).
"""
from __future__ import annotations

import math
import struct
from dataclasses import dataclass, field

import numpy as np

# Texture table hard coded in AOT.EXE (0x10A70) for HOMMO:
# material -> (width, height, angle offset in degrees, mapping flags, offset in TEXTURES)
# mapping flags & 0xFE: 4 = cylindrical around Y, 2 = planar along X, 8 = planar along Z
HOMMO_TEXTURES = {
    1: (120, 57, 0, 5, 0),  # head; 6 frames (lip sync) of 120x57 one after the other
    5: (82, 51, 0, 3, 41040),
    7: (80, 63, 0, 3, 45222),
    0: (52, 57, 0, 9, 50262),
    8: (51, 127, 0, 3, 53226),
    4: (93, 92, 0, 5, 59703),
    11: (42, 19, 0, 3, 68259),
}
HEAD_FRAMES = 6
MODEL_SCALE = 1 / 16
FLAT_LEVELS = 362
SHADE_LEVELS = 91


@dataclass
class Model:
    nverts: int
    frames: list[np.ndarray]  # each (nverts, 6) int16
    faces: np.ndarray  # (nfaces, 4) uint16


def parse_model(data: bytes) -> Model:
    nverts, nframes = struct.unpack_from("<II", data)
    pos = 8
    frames = []
    for _ in range(nframes):
        (n,) = struct.unpack_from("<I", data, pos)
        frames.append(np.frombuffer(data, "<i2", n * 6, pos + 4).reshape(n, 6))
        pos += 4 + n * 12
    (nfaces,) = struct.unpack_from("<I", data, pos)
    faces = np.frombuffer(data, "<u2", nfaces * 4, pos + 4).reshape(nfaces, 4)
    return Model(nverts, frames, faces)


def compute_uvs(model: Model, textures=HOMMO_TEXTURES) -> np.ndarray:
    """Per-face texture coordinates in texels, (nfaces, 3, 2), as AOT.EXE 0x27D20."""
    v0 = model.frames[0][:, :3].astype(float)
    faces = model.faces
    uv = np.zeros((len(faces), 3, 2))
    for mat, (w, h, angle, flags, _off) in textures.items():
        sel = np.where(faces[:, 3] == mat)[0]
        if not len(sel):
            continue
        pts = v0[faces[sel, :3].ravel()]
        mn, mx = pts.min(0), pts.max(0)
        mode = flags & 0xFE
        for fi in sel:
            for k in range(3):
                x, y, z = v0[faces[fi, k]]
                v = (h - 1) * (mx[1] - y) / (mx[1] - mn[1])
                if mode == 4:
                    r = math.hypot(x, z) or 1.0
                    a = (math.atan2(x / r, z / r) + math.radians(angle)) % (2 * math.pi)
                    u = (w - 1) * a / (2 * math.pi)
                elif mode == 2:
                    u = (w - 1) * (mx[0] - x) / (mx[0] - mn[0])
                else:
                    u = (w - 1) * (mx[2] - z) / (mx[2] - mn[2])
                uv[fi, k] = (u, v)
            if mode == 4:
                us = uv[fi, :, 0]
                if us.max() - us.min() > w / 2:  # triangle across the seam
                    uv[fi, us < w / 2, 0] += w - 1
    return uv


def texture_indices(textures_blob: bytes, mat: int, frame: int = 0) -> np.ndarray:
    w, h, _a, _f, off = HOMMO_TEXTURES[mat]
    off += frame * w * h if mat == 1 else 0
    return np.frombuffer(textures_blob, np.uint8, w * h, off).reshape(h, w)


@dataclass
class Camera:
    position: tuple[float, float, float]
    rotation: list[list[float]]
    focal: float

    def project(self, p, width=640, cy=150):
        c = np.array(self.rotation) @ (np.asarray(p, float) - np.array(self.position))
        return (width / 2 + self.focal * c[0] / c[2], cy + self.focal * c[1] / c[2], c[2])


@dataclass
class Room3D:
    camera: Camera
    lights: list[dict]
    bounds: tuple
    panels: list[dict]
    flat: np.ndarray | None = None  # (20, 362) RGB555
    shade: np.ndarray | None = None  # (256, 91) RGB555
    model_nverts: int = 0
    action_frames: list[dict] = field(default_factory=list)  # {"offset", "n", "extra_faces"}


def _parse_frames(data: bytes, pos: int, base: int):
    out = []
    while pos < len(data):
        if pos + 4 > len(data):
            return None
        (n,) = struct.unpack_from("<I", data, pos)
        size = 4 + n * 12
        extra = 0
        if n != base:
            if n > 4096 or pos + size + 4 > len(data):
                return None
            (extra,) = struct.unpack_from("<I", data, pos + size)
            size += 4 + extra * 8
        out.append({"offset": pos, "n": n, "extra_faces": extra})
        pos += size
    return out if pos == len(data) else None


def parse_room3d(data: bytes, model_sizes=(330, 365)) -> Room3D:
    cam = struct.unpack_from("<13i", data)
    camera = Camera(
        tuple(c / 65536 for c in cam[:3]),
        [[cam[3 + r * 3 + c] / 512 for c in range(3)] for r in range(3)],
        cam[12] / 65536,
    )
    pos = 0x34
    (nl,) = struct.unpack_from("<I", data, pos)
    pos += 4
    lights = []
    for i in range(nl):
        v = struct.unpack_from("<7i", data, pos + i * 28)
        lights.append({"position": [x / 65536 for x in v[:3]], "direction": [x / 16384 for x in v[3:6]],
                       "value": v[6] / 65536})
    pos += nl * 28
    bounds = struct.unpack_from("<6f", data, pos)
    pos += 24
    (npn,) = struct.unpack_from("<I", data, pos)
    pos += 4
    panels = []
    for i in range(npn):
        v = struct.unpack_from("<10f", data, pos + i * 40)
        panels.append({"corners_xz": [[v[2 * k], v[2 * k + 1]] for k in range(4)], "ymin": v[8], "ymax": v[9]})
    pos += npn * 40
    room = Room3D(camera, lights, bounds, panels)
    if pos + 0x3890 <= len(data):
        room.flat = np.frombuffer(data, "<u2", 0x3890 // 2, pos).reshape(20, FLAT_LEVELS)
        pos += 0x3890
    if pos + 0xB600 <= len(data):
        room.shade = np.frombuffer(data, "<u2", 0xB600 // 2, pos).reshape(256, SHADE_LEVELS)
        pos += 0xB600
    for base in model_sizes:
        frames = _parse_frames(data, pos, base)
        if frames is not None:
            room.model_nverts = base
            room.action_frames = frames
            break
    else:
        raise ValueError("room 3D action frames do not parse")
    return room
