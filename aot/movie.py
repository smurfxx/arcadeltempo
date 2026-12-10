"""Full-motion video: NAME.AN (video) + NAME.PCM (audio).

Reverse engineered from AOT.EXE (player at 0x1D240, frame decoder at 0x1C240).

NAME.AN:
    u32  control_size
    u8   control[control_size]   per-frame records, see below
    u8   reserved[0x1400]        filled by the player at run time
    then one video chunk per frame:
        u32 size
        u8  data[size]           delta-coded update of a 320x150 8-bit frame

Control record (one per frame):
    u8   flags
    u16  time                    frame duration = (time & 0x7FFF) / 2100 s
    if flags & 0x08: u16 unknown
    if flags & 0x20: u16 text_id, u8 x3     subtitle/caption (system text table)
    if flags & 0xC0: u8 fade                fade in/out step count
    if flags & 0x10: u8 palette[768]        VGA palette, 6 bits per component
    flags & 0x02: the video chunk of this frame updates the picture

Video chunk (delta over the previous picture, 48000 bytes):
    b = next byte
    b & 0x80: n = b & 0x7F (if 0: n = next u16); copy n literal bytes
    else:     n = b        (if 0: n = next u16); skip n bytes (unchanged)
The first chunk is a full picture (0x80, u16 48000, pixels).

NAME.PCM: unsigned 8-bit mono, 11025 Hz, no header.
"""
from __future__ import annotations

import struct
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

WIDTH = 320
HEIGHT = 150
FRAME_BYTES = WIDTH * HEIGHT
PCM_RATE = 11025
TIME_UNITS_PER_SECOND = 2100


@dataclass
class ControlRecord:
    flags: int
    time: int
    unk08: int | None = None
    text_id: int | None = None
    text_args: bytes | None = None
    fade: int | None = None
    palette: bytes | None = None

    @property
    def duration(self) -> float:
        return (self.time & 0x7FFF) / TIME_UNITS_PER_SECOND


def parse_control(data: bytes) -> list[ControlRecord]:
    out = []
    i = 0
    while i < len(data):
        flags = data[i]
        (time,) = struct.unpack_from("<H", data, i + 1)
        i += 3
        rec = ControlRecord(flags, time)
        if flags & 0x08:
            (rec.unk08,) = struct.unpack_from("<H", data, i)
            i += 2
        if flags & 0x20:
            (rec.text_id,) = struct.unpack_from("<H", data, i)
            rec.text_args = data[i + 2 : i + 5]
            i += 5
        if flags & 0xC0:
            rec.fade = data[i]
            i += 1
        if flags & 0x10:
            rec.palette = data[i : i + 768]
            i += 768
        out.append(rec)
    if i != len(data):
        raise ValueError("control stream overrun")
    return out


def apply_delta(frame: bytearray, chunk: bytes) -> None:
    src = 0
    dst = 0
    n_chunk = len(chunk)
    while dst < FRAME_BYTES and src < n_chunk:
        b = chunk[src]
        src += 1
        n = b & 0x7F
        if n == 0:
            (n,) = struct.unpack_from("<H", chunk, src)
            src += 2
        if b & 0x80:
            frame[dst : dst + n] = chunk[src : src + n]
            src += n
        dst += n


def vga_palette(pal6: bytes) -> np.ndarray:
    p = np.frombuffer(pal6, np.uint8).reshape(256, 3) & 0x3F
    return ((p << 2) | (p >> 4)).astype(np.uint8)


@dataclass
class Movie:
    path: Path
    control: list[ControlRecord] = field(default_factory=list)
    chunks: list[tuple[int, int]] = field(default_factory=list)  # (offset, size)

    @classmethod
    def open(cls, path: str | Path) -> "Movie":
        path = Path(path)
        data = path.read_bytes()
        (csize,) = struct.unpack_from("<I", data)
        m = cls(path, parse_control(data[4 : 4 + csize]))
        pos = 4 + csize + 0x1400
        while pos + 4 <= len(data):
            (size,) = struct.unpack_from("<I", data, pos)
            m.chunks.append((pos + 4, size))
            pos += 4 + size
        m._data = data
        return m

    @property
    def duration(self) -> float:
        return sum(r.duration for r in self.control)

    def frames(self):
        """Yield (record, rgb ndarray HxWx3) for every frame, in order."""
        frame = bytearray(FRAME_BYTES)
        palette = np.zeros((256, 3), np.uint8)
        for i, rec in enumerate(self.control):
            if rec.palette is not None:
                palette = vga_palette(rec.palette)
            if rec.flags & 0x02 and i < len(self.chunks):
                off, size = self.chunks[i]
                apply_delta(frame, self._data[off : off + size])
            idx = np.frombuffer(bytes(frame), np.uint8).reshape(HEIGHT, WIDTH)
            yield rec, palette[idx]
