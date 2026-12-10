"""Game database (DATAx entry of AOTS.TAF) and text tables (SENTSx).

The executable loads DATAx (one per language, x = E F G I J S) and copies it,
in this order, into 14 fixed-size tables (AOT.EXE, function at 0x1EC90).
Only the tables needed to cut room graphics are decoded here; the rest are
exposed as raw bytes until they are reverse engineered.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass

# (name, size in bytes, record size or None)
DATA_TABLES = [
    ("rooms", 0x3960, 0xD8),
    ("objects", 0x7C2E, 0x22),
    ("table3", 0x3D0, None),
    ("anims", 0x1950, 0x10),
    ("frames", 0x17C64, 0x0C),
    ("table6", 0x951, None),
    ("table7", 0x1770, None),
    ("table8", 0x258, None),
    ("table9", 0x320, None),
    ("table10", 0x1AF4, None),
    ("table11", 0x12C, None),
    ("table12", 0x1100, None),
    ("anim_first_frame", 0x32A, 0x02),
    ("table14", 0xF4, None),
]

ROOM_MAX_OBJECTS = 52
ROOM_MAX_ANIMS = 23

OBJ_FULL = 0x01  # object stored as a full w*h rectangle
OBJ_MASKED = 0x02  # object stored as run-length masked pixels


@dataclass
class Room:
    index: int
    name: str  # e.g. "11A" (resource prefix)
    objects: list[int]
    anims: list[int]
    raw: bytes


@dataclass
class GameObject:
    index: int
    w: int
    h: int
    x: int
    y: int
    flags: int
    raw: bytes


@dataclass
class Anim:
    index: int
    nframes: int
    flags: int
    raw: bytes


@dataclass
class Frame:
    x: int
    y: int
    w: int
    h: int
    raw: bytes


class GameData:
    def __init__(self, data: bytes):
        expected = sum(size for _, size, _ in DATA_TABLES)
        if len(data) != expected:
            raise ValueError(f"DATA has {len(data)} bytes, expected {expected}")
        self.tables: dict[str, bytes] = {}
        pos = 0
        for name, size, _ in DATA_TABLES:
            self.tables[name] = data[pos : pos + size]
            pos += size

    def _rec(self, table: str, index: int) -> bytes:
        size = next(r for n, _, r in DATA_TABLES if n == table)
        return self.tables[table][index * size : (index + 1) * size]

    def rooms(self) -> list[Room]:
        out = []
        t = self.tables["rooms"]
        for i in range(len(t) // 0xD8):
            raw = t[i * 0xD8 : (i + 1) * 0xD8]
            name = raw[:4].split(b"\0")[0].decode("latin-1").upper()
            if not name:
                continue
            objs = _until_zero(struct.unpack_from(f"<{ROOM_MAX_OBJECTS}H", raw, 4))
            anims = _until_zero(struct.unpack_from(f"<{ROOM_MAX_ANIMS}H", raw, 0x6C))
            out.append(Room(i, name, objs, anims, raw))
        return out

    def object(self, i: int) -> GameObject:
        raw = self._rec("objects", i)
        w, h, x, y = struct.unpack_from("<4H", raw)
        return GameObject(i, w, h, x, y, raw[0x1F], raw)

    def anim(self, i: int) -> Anim:
        raw = self._rec("anims", i)
        return Anim(i, raw[5], raw[0x0C], raw)

    def anim_frame(self, anim: int, frame: int) -> Frame:
        """Frame rectangle; entry first+0 is the bounding box, frames start at +1."""
        (first,) = struct.unpack_from("<H", self.tables["anim_first_frame"], anim * 2)
        raw = self._rec("frames", first + frame + 1)
        x, y, w, h = struct.unpack_from("<4H", raw)
        return Frame(x, y, w, h, raw)


def _until_zero(values) -> list[int]:
    out = []
    for v in values:
        if v == 0:
            break
        out.append(v)
    return out


# --- texts -----------------------------------------------------------------

# SENTSx layout (AOT.EXE, function at 0x1EE30):
#   u16 speech_index[1087]  sentence -> clip in SENTENCE.DAT (0 = none)
#   then NUL terminated strings, in five consecutive groups:
TEXT_GROUPS = [
    ("objects", 590),
    ("sentences", 1087),
    ("choices", 230),  # dialogue choices and narrator captions
    ("anims", 405),
    ("system", 300),
]
SPEECH_TABLE_SIZE = 0x87E

LANGUAGES = {"E": "english", "F": "french", "G": "german", "I": "italian", "J": "japanese", "S": "spanish"}


def text_encoding(lang: str) -> str:
    return "cp932" if lang == "J" else "cp1252"


def parse_sents(data: bytes, lang: str) -> dict:
    enc = text_encoding(lang)
    speech = list(struct.unpack_from(f"<{SPEECH_TABLE_SIZE // 2}H", data))
    strings = data[SPEECH_TABLE_SIZE:].split(b"\0")
    out: dict = {"speech_index": speech}
    pos = 0
    for name, count in TEXT_GROUPS:
        out[name] = [s.decode(enc, "replace") for s in strings[pos : pos + count]]
        pos += count
    return out
