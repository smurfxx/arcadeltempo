#!/usr/bin/env python3
"""Copies the files of a CD image (ISO, Nero NRG, BIN/CUE, MDF, ...) into a folder.

Copia i file di un'immagine del CD (ISO, Nero NRG, BIN/CUE, MDF, ...) in una cartella.

    python3 cdimage.py Ark_of_time.nrg gioco
    python3 cdimage.py ArkOfTime.bin game --list

Only the Python standard library is needed (3.8+). The data track is found by its ISO 9660
volume descriptor, whatever the container around it: 2048-byte sectors (ISO, NRG) or raw
2352-byte sectors (BIN, MDF, mode 1 or mode 2). Files keep the names they have on the CD.
The image is only read.

Serve solo la libreria standard di Python (3.8+). La traccia dati viene trovata dal suo
descrittore ISO 9660, qualunque sia il contenitore: settori da 2048 byte (ISO, NRG) o grezzi da
2352 (BIN, MDF, modo 1 o modo 2). I file mantengono i nomi che hanno sul CD. L'immagine viene
solo letta.
"""
import argparse
import os
import struct
import sys

MAGIC = b"\x01CD001\x01"  # primary volume descriptor, sector 16 of the data track
LAYOUTS = [(2048, 0), (2352, 16), (2352, 24), (2336, 8)]  # sector size, user data offset in it


class Image:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.size = os.path.getsize(path)
        self.start, self.sector, self.skip = self._find()

    def _find(self):
        # the descriptor is near the start of every format seen (NRG: 300 KB in; BIN: 16 sectors)
        head = self.f.read(min(self.size, 8 * 1024 * 1024))
        pos = head.find(MAGIC)
        while pos >= 0:
            for sector, skip in LAYOUTS:
                start = pos - 16 * sector - skip
                if start >= 0 and self._is_pvd(start, sector, skip):
                    return start, sector, skip
            pos = head.find(MAGIC, pos + 1)
        sys.exit("Nessun file system ISO 9660 trovato nell'immagine / no ISO 9660 file system found in the image")

    def _is_pvd(self, start, sector, skip):
        self.f.seek(start + 16 * sector + skip)
        d = self.f.read(2048)
        # logical block size 2048, both byte orders
        if not (d[:7] == MAGIC and d[128:130] == b"\x00\x08" and d[130:132] == b"\x08\x00"):
            return False
        # the next sector holds another descriptor (at least the terminator): with the wrong sector
        # size this lands in the middle of a sector
        self.f.seek(start + 17 * sector + skip)
        return self.f.read(6)[1:6] == b"CD001"

    def read(self, lba, length):
        """length bytes of user data from logical block lba on"""
        out = bytearray()
        while len(out) < length:
            self.f.seek(self.start + lba * self.sector + self.skip)
            out += self.f.read(min(2048, length - len(out)))
            lba += 1
            if self.sector == 2048 and len(out) < length:  # contiguous: the rest in one go
                self.f.seek(self.start + lba * 2048)
                out += self.f.read(length - len(out))
        return bytes(out)

    def copy(self, lba, length, dest):
        with open(dest, "wb") as o:
            done = 0
            while done < length:
                n = min(length - done, 2048 * 512)
                o.write(self.read(lba + done // 2048, n))
                done += n


def volume(img):
    """(root directory lba, length, label, joliet): the Joliet tree when there is one, as it keeps
    the names with upper and lower case and longer than 8.3"""
    best = None
    for n in range(16, 64):
        d = img.read(n, 2048)
        if d[1:6] != b"CD001" or d[0] == 255:
            break
        joliet = d[0] == 2 and d[88:91] in (b"%/@", b"%/C", b"%/E")
        if d[0] == 1 or joliet:
            root = d[156:156 + 34]
            label = d[40:72].decode("utf-16-be" if joliet else "latin-1", "replace").strip(" \x00")
            entry = (struct.unpack_from("<I", root, 2)[0], struct.unpack_from("<I", root, 10)[0], label, joliet)
            if joliet or best is None:
                best = entry
    return best


def records(img, lba, length, joliet):
    """(name, lba, length, is_dir) of a directory"""
    data = img.read(lba, length)
    i = 0
    while i < len(data):
        n = data[i]
        if n == 0:  # records never cross a sector: go to the next one
            i = (i // 2048 + 1) * 2048
            continue
        r = data[i:i + n]
        ext_lba = struct.unpack_from("<I", r, 2)[0]
        size = struct.unpack_from("<I", r, 10)[0]
        flags = r[25]
        name_len = r[32]
        raw = r[33:33 + name_len]
        i += n
        if raw in (b"\x00", b"\x01"):  # . and ..
            continue
        name = raw.decode("utf-16-be" if joliet else "latin-1", "replace").split(";")[0].rstrip(".")
        yield name, ext_lba, size, bool(flags & 2)


def walk(img, lba, length, joliet, prefix=""):
    for name, ext, size, is_dir in records(img, lba, length, joliet):
        path = prefix + name
        if is_dir:
            yield path, None, None
            yield from walk(img, ext, size, joliet, path + "/")
        else:
            yield path, ext, size


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("image", help="immagine del CD / CD image (.iso .nrg .bin .mdf .img)")
    ap.add_argument("folder", help="cartella di destinazione / destination folder")
    ap.add_argument("--list", action="store_true", help="solo elenco / list only")
    a = ap.parse_args()

    img = Image(a.image)
    root_lba, root_len, label, joliet = volume(img)
    print(f"{a.image}: volume '{label}', settori/sectors {img.sector} byte, inizio/start {img.start}"
          + (", Joliet" if joliet else ""))

    files = total = 0
    for path, lba, size in walk(img, root_lba, root_len, joliet):
        dest = os.path.join(a.folder, *path.split("/"))
        if lba is None:
            if not a.list:
                os.makedirs(dest, exist_ok=True)
            continue
        files += 1
        total += size
        if a.list:
            print(f"{size:>12}  {path}")
            continue
        os.makedirs(os.path.dirname(dest) or ".", exist_ok=True)
        img.copy(lba, size, dest)
        print(f"  {path}")
    print(f"{files} file, {total / 1048576:.1f} MB" + ("" if a.list else f" -> {a.folder}"))


if __name__ == "__main__":
    main()
