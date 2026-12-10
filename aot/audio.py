"""Audio containers: speech banks (SENTENCE.DAT / DIALOGUE.DAT).

Speech banks:
    char magic[4] = "ARK1"
    u32  count
    u32  offsets[count]   # absolute; offsets[i+1]-offsets[i] is clip i,
                          # the last offset is the end of the file
    ...  unsigned 8-bit mono PCM, 22050 Hz (same format as the WAVs in SMP.TAF)
"""
from __future__ import annotations

import struct
import wave
from pathlib import Path

SPEECH_RATE = 22050


class SpeechBank:
    def __init__(self, path: str | Path):
        self.path = Path(path)
        with open(self.path, "rb") as f:
            magic, count = struct.unpack("<4sI", f.read(8))
            if magic != b"ARK1":
                raise ValueError(f"{path}: not an ARK1 speech bank")
            self.offsets = struct.unpack(f"<{count}I", f.read(4 * count))

    def __len__(self) -> int:
        return len(self.offsets) - 1

    def read(self, i: int) -> bytes:
        with open(self.path, "rb") as f:
            f.seek(self.offsets[i])
            return f.read(self.offsets[i + 1] - self.offsets[i])


def write_wav(path: str | Path, pcm_u8: bytes, rate: int = SPEECH_RATE) -> None:
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(1)
        w.setframerate(rate)
        w.writeframes(pcm_u8)
