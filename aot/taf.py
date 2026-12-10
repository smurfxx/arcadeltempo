"""TAF archive reader for Ark of Time (1997).

Layout (little endian):
    u32  index_size                 # bytes of the index that follows (n * 24)
    index_size bytes of entries:    # 24 bytes each
        char name[8]                # NUL-padded, e.g. "11ARO"
        u8   unknown[8]             # zero or a DOS timestamp; not needed to read
        u32  offset                 # relative to the end of the index
        u32  size
    data...
"""
from __future__ import annotations

import struct
from dataclasses import dataclass
from pathlib import Path


@dataclass
class TafEntry:
    name: str
    offset: int  # absolute offset in the file
    size: int


class TafArchive:
    def __init__(self, path: str | Path):
        self.path = Path(path)
        with open(self.path, "rb") as f:
            (index_size,) = struct.unpack("<I", f.read(4))
            index = f.read(index_size)
        base = 4 + index_size
        self.entries: list[TafEntry] = []
        for i in range(index_size // 24):
            raw = index[i * 24 : i * 24 + 24]
            name = raw[:8].split(b"\0")[0].decode("latin-1").strip()
            off, size = struct.unpack_from("<II", raw, 16)
            self.entries.append(TafEntry(name, base + off, size))
        self._by_name = {e.name.upper(): e for e in self.entries}

    def __iter__(self):
        return iter(self.entries)

    def __contains__(self, name: str) -> bool:
        return name.upper() in self._by_name

    def read(self, entry: TafEntry | str) -> bytes:
        if isinstance(entry, str):
            entry = self._by_name[entry.upper()]
        with open(self.path, "rb") as f:
            f.seek(entry.offset)
            return f.read(entry.size)
