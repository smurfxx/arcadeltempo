"""16-bit (RGB555) graphics used by rooms, objects and room animations."""
from __future__ import annotations

import struct

import numpy as np
from PIL import Image

ROOM_W = 640


def rgb555_to_rgb(pixels: np.ndarray) -> np.ndarray:
    p = pixels.astype(np.uint32)
    r = (p >> 10) & 31
    g = (p >> 5) & 31
    b = p & 31
    # expand 5 -> 8 bits so that 31 maps to 255
    return np.dstack([(r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2)]).astype(np.uint8)


def raw_image(data: bytes, width: int) -> Image.Image:
    px = np.frombuffer(data, "<u2", len(data) // 2)
    h = len(px) // width
    return Image.fromarray(rgb555_to_rgb(px[: width * h].reshape(h, width)), "RGB")


class SpriteStream:
    """Sequential reader over a room OB/AN blob (counted in 16-bit words)."""

    def __init__(self, data: bytes):
        self.data = data
        self.pos = 0  # in bytes

    @property
    def remaining(self) -> int:
        return len(self.data) - self.pos

    def full(self, w: int, h: int) -> Image.Image:
        n = w * h * 2
        if self.remaining < n:
            raise EOFError
        px = np.frombuffer(self.data, "<u2", w * h, self.pos).reshape(h, w)
        self.pos += n
        alpha = np.full((h, w, 1), 255, np.uint8)
        return Image.fromarray(np.concatenate([rgb555_to_rgb(px), alpha], axis=2), "RGBA")

    def masked(self, w: int, h: int | None = None) -> Image.Image | None:
        """u32 n, n pixels, u32 m, m bytes of skip/draw runs (per row, starting with skip).

        The height is taken from the run data: in animations the frame table
        height is only approximate (frames running to the bottom of the room
        are taller). Returns None for empty frames (no pixels).
        """
        if self.remaining < 8:
            raise EOFError
        (n,) = struct.unpack_from("<I", self.data, self.pos)
        px = np.frombuffer(self.data, "<u2", n, self.pos + 4)
        self.pos += 4 + n * 2
        (m,) = struct.unpack_from("<I", self.data, self.pos)
        runs = self.data[self.pos + 4 : self.pos + 4 + m]
        self.pos += 4 + (m // 2) * 2
        if n == 0 or w == 0:
            return None

        rows_img = []
        rows_mask = []
        p = 0
        i = 0
        # decode at least h rows, then keep going while pixels remain (frames
        # whose table height is too small); bytes after that are padding
        while i < len(runs) and (len(rows_img) < (h or 0) or p < n):
            img = np.zeros(w, np.uint16)
            mask = np.zeros(w, bool)
            col = 0
            draw = False
            while col < w and i < len(runs):
                k = runs[i]
                i += 1
                if draw:
                    img[col : col + k] = px[p : p + k]
                    mask[col : col + k] = True
                    p += k
                col += k
                draw = not draw
            if col < w:
                break  # trailing padding byte, not a row
            if col != w:
                raise ValueError(f"run overflows the row width {w}")
            rows_img.append(img)
            rows_mask.append(mask)
        if p != n:
            raise ValueError(f"masked sprite used {p} of {n} pixels")
        img = np.stack(rows_img)
        mask = np.stack(rows_mask)
        rgba = np.concatenate([rgb555_to_rgb(img), (mask * 255).astype(np.uint8)[..., None]], axis=2)
        return Image.fromarray(rgba, "RGBA")
