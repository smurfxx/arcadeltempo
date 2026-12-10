"""Decompressor for the "FA57F00D" packed blocks used by every TAF entry.

Reverse engineered from AOT.EXE (object 1, function at 0x1B5B0).

Block layout:
    u32  magic = 0xFA57F00D
    u32  unpacked_size
    ...  packed stream

The packed stream is consumed from both ends at once:
  * literal bytes are read forward from the start;
  * 16-bit control words are read backwards from the end.
Control words are either flag words (16 flags, MSB first) or match words.
For a set flag, a match word is popped from the end:
    distance = word >> 4          (1..4095 bytes back in the output)
    length   = 18 - (word & 0xF)  (3..18 bytes, copied byte by byte, may overlap)
For a clear flag, one literal byte is copied.
Decoding stops when the forward pointer meets the backward pointer.
If the packed size is not smaller than unpacked_size, the data is stored raw.
"""
from __future__ import annotations

import struct

MAGIC = 0xFA57F00D


def is_packed(data: bytes) -> bool:
    return len(data) >= 8 and struct.unpack_from("<I", data)[0] == MAGIC


def unpack(data: bytes) -> bytes:
    magic, out_size = struct.unpack_from("<II", data)
    if magic != MAGIC:
        raise ValueError("not a FA57F00D block")
    src = memoryview(data)[8:]
    if len(src) >= out_size:
        # stored: the game copies the bytes as they are
        return bytes(src[:out_size])

    out = bytearray()
    pos = 0
    end = len(src)
    bits = 1
    flags = 0
    while pos < end:
        bits -= 1
        if bits == 0:
            end -= 2
            flags = src[end] | (src[end + 1] << 8)
            bits = 16
        else:
            flags = (flags << 1) & 0xFFFF
        if flags & 0x8000:
            end -= 2
            word = src[end] | (src[end + 1] << 8)
            start = len(out) - (word >> 4)
            for i in range(18 - (word & 0xF)):
                out.append(out[start + i])
        else:
            out.append(src[pos])
            pos += 1
    # TAF entries are padded to 4 bytes; the padding decodes as a few extra
    # literals past the end, which the game also writes and then ignores.
    if len(out) < out_size:
        raise ValueError(f"truncated stream: got {len(out)}, expected {out_size}")
    return bytes(out[:out_size])
