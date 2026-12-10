"""Ark of Time (1997) asset extractor.

Usage:
    python extract.py GAME_DIR OUT_DIR [--only PARTS] [--lang LETTERS]

PARTS (comma separated, default: all):
    raw      every TAF entry, unpacked, as .bin
    screens  full-screen pictures in AOT0.TAF (640x480)
    rooms    room backgrounds (RO)
    objects  room objects (OB), cut out with transparency
    anims    room animation frames (AN)
    sounds   sound effects and music (SMP.TAF, already WAV)
    speech   SENTENCE.DAT / DIALOGUE.DAT clips as WAV
    texts    object names, sentences, inventory and dialogue strings (JSON)
    db       raw game database tables (DATA)
    movies   full-motion videos (.AN + .PCM): MP4 if ffmpeg is on PATH,
             otherwise PNG frames + WAV + timing.json

The game files are only read; nothing in GAME_DIR is modified.
"""
from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

from aot import db as dbmod
from aot.audio import SpeechBank, write_wav
from aot.fastfood import is_packed, unpack
from aot.gfx import ROOM_W, SpriteStream, raw_image
from aot.movie import PCM_RATE, Movie
from aot.taf import TafArchive

ALL_PARTS = ["raw", "screens", "rooms", "objects", "anims", "sounds", "speech", "texts", "db", "movies"]

ROOM_ARCHIVES = ["AOT1", "AOT2", "AOT3", "AOT4", "AOT5", "AOT6", "AOT7", "AOT8"]
SCREENS_640x480 = {614400}


class Game:
    def __init__(self, root: Path):
        self.root = root
        self.archives: dict[str, TafArchive] = {}
        for p in sorted(root.glob("*.TAF")):
            self.archives[p.stem.upper()] = TafArchive(p)
        if "AOTS" not in self.archives:
            sys.exit(f"{root}: AOTS.TAF not found - is this the Ark of Time folder?")

    def entry(self, archive: str, name: str) -> bytes | None:
        a = self.archives.get(archive)
        if a is None or name not in a:
            return None
        data = a.read(name)
        return unpack(data) if is_packed(data) else data

    def find(self, name: str, archives=None) -> bytes | None:
        for arc in archives or self.archives:
            data = self.entry(arc, name)
            if data is not None:
                return data
        return None

    def room_blob(self, name: str) -> bytes:
        """OB/AN blobs may be split into 600000-byte parts NAME, NAME1, NAME2..."""
        parts = []
        first = self.find(name, ROOM_ARCHIVES)
        if first is not None:
            parts.append(first)
        for i in range(1, 20):
            part = self.find(f"{name}{i}", ROOM_ARCHIVES)
            if part is None:
                break
            parts.append(part)
        return b"".join(parts)

    def gamedata(self, lang: str) -> dbmod.GameData:
        return dbmod.GameData(self.entry("AOTS", f"DATA{lang}"))

    def languages(self) -> list[str]:
        return [l for l in dbmod.LANGUAGES if f"SENTS{l}" in self.archives["AOTS"]]


def log(msg: str) -> None:
    print(msg, flush=True)


# --- parts -------------------------------------------------------------------


def do_raw(game: Game, out: Path, _args) -> None:
    for arc_name, arc in game.archives.items():
        d = out / "raw" / arc_name
        d.mkdir(parents=True, exist_ok=True)
        for e in arc:
            data = arc.read(e)
            (d / f"{e.name}.bin").write_bytes(unpack(data) if is_packed(data) else data)
        log(f"  raw {arc_name}: {len(arc.entries)} entries")


def do_screens(game: Game, out: Path, _args) -> None:
    d = out / "screens"
    d.mkdir(parents=True, exist_ok=True)
    n = 0
    for e in game.archives["AOT0"]:
        data = game.entry("AOT0", e.name)
        if len(data) in SCREENS_640x480:
            raw_image(data, 640).save(d / f"{e.name}.png")
            n += 1
    log(f"  screens: {n}")


def do_rooms(game: Game, out: Path, _args) -> None:
    d = out / "rooms"
    d.mkdir(parents=True, exist_ok=True)
    n = 0
    for arc in ROOM_ARCHIVES:
        for e in game.archives.get(arc, []):
            if not re.fullmatch(r"[0-9A-F]{2}[A-Z]RO", e.name):
                continue
            data = game.entry(arc, e.name)
            # 384000 = 640x300, 614400 = 640x480, 768000 = 1280x300 (scrolling room)
            width = 1280 if len(data) == 768000 else ROOM_W
            raw_image(data, width).save(d / f"{e.name[:3]}.png")
            n += 1
    log(f"  rooms: {n}")


def do_objects(game: Game, out: Path, args) -> None:
    gd = game.gamedata(args.lang[0])
    total = 0
    for room in gd.rooms():
        blob = game.room_blob(f"{room.name}OB")
        if not blob:
            continue
        s = SpriteStream(blob)
        d = out / "objects" / room.name
        d.mkdir(parents=True, exist_ok=True)
        meta = []
        for oid in room.objects:
            o = gd.object(oid)
            for kind, flag in (("full", dbmod.OBJ_FULL), ("masked", dbmod.OBJ_MASKED)):
                if not o.flags & flag:
                    continue
                img = s.full(o.w, o.h) if kind == "full" else s.masked(o.w, o.h)
                if img is None or o.w == 0 or o.h == 0:
                    continue
                fn =f"obj{oid:03d}.png" if kind == "masked" or not o.flags & dbmod.OBJ_MASKED else f"obj{oid:03d}_full.png"
                img.save(d / fn)
                meta.append({"object": oid, "file": fn, "x": o.x, "y": o.y, "w": o.w, "h": o.h, "flags": o.flags})
                total += 1
        if s.remaining:
            log(f"  ! {room.name}OB: {s.remaining} bytes left over")
        (d / "objects.json").write_text(json.dumps(meta, indent=1))
    log(f"  objects: {total}")


def do_anims(game: Game, out: Path, args) -> None:
    gd = game.gamedata(args.lang[0])
    total = 0
    for room in gd.rooms():
        blob = game.room_blob(f"{room.name}AN")
        if not blob or not room.anims:
            continue
        s = SpriteStream(blob)
        meta = []
        short = False
        for aid in room.anims:
            a = gd.anim(aid)
            d = out / "anims" / room.name / f"anim{aid:03d}"
            d.mkdir(parents=True, exist_ok=True)
            frames = []
            for f in range(a.nframes):
                fr = gd.anim_frame(aid, f)
                try:
                    # frames with an out-of-range rectangle are empty placeholders
                    w = fr.w if fr.w <= 1280 else 0
                    img = s.masked(w, fr.h if w else 0) if a.flags & 0x02 else s.full(fr.w, fr.h)
                except (EOFError, IndexError, ValueError):
                    short = True
                    break
                if img is None or img.width == 0 or img.height == 0:
                    frames.append({"file": None})
                    continue
                fn = f"{f:03d}.png"
                img.save(d / fn)
                frames.append({"file": fn, "x": fr.x, "y": fr.y, "w": img.width, "h": img.height})
                total += 1
            meta.append({"anim": aid, "flags": a.flags, "frames": frames})
            if short:
                break
        if short or s.remaining:
            log(f"  ! {room.name}AN: layout does not match the data (known issue), partial export")
        (out / "anims" / room.name / "anims.json").write_text(json.dumps(meta, indent=1))
    log(f"  anim frames: {total}")


def do_sounds(game: Game, out: Path, _args) -> None:
    d = out / "sounds"
    d.mkdir(parents=True, exist_ok=True)
    arc = game.archives["SMP"]
    for e in arc:
        (d / f"{e.name}.wav").write_bytes(game.entry("SMP", e.name))
    log(f"  sounds: {len(arc.entries)}")


def do_speech(game: Game, out: Path, _args) -> None:
    for bank_file in sorted(game.root.glob("*.DAT")):
        try:
            bank = SpeechBank(bank_file)
        except ValueError:
            continue
        d = out / "speech" / bank_file.stem
        d.mkdir(parents=True, exist_ok=True)
        for i in range(len(bank)):
            write_wav(d / f"{i:04d}.wav", bank.read(i))
        log(f"  speech {bank_file.name}: {len(bank)} clips")


def parse_dialogue(data: bytes, enc: str) -> dict:
    """Preliminary: 130 six-byte records, then the dialogue strings."""
    import struct

    recs = [list(struct.unpack_from("<3H", data, i * 6)) for i in range(130)]
    strings = [s.decode(enc, "replace") for s in data[780:].split(b"\0") if s.strip(b"\0")]
    return {"records": recs, "strings": strings}


def do_texts(game: Game, out: Path, args) -> None:
    d = out / "texts"
    d.mkdir(parents=True, exist_ok=True)
    aots = game.archives["AOTS"]
    for lang in args.lang:
        sents = game.entry("AOTS", f"SENTS{lang}")
        if sents is None:
            continue
        enc = dbmod.text_encoding(lang)
        doc = dbmod.parse_sents(sents, lang)
        doc["dialogues"] = {}
        for e in aots:
            m = re.fullmatch(rf"ID(\d\d){lang}", e.name)
            if m:
                doc["dialogues"][m.group(1)] = parse_dialogue(game.entry("AOTS", e.name), enc)
        name = dbmod.LANGUAGES[lang]
        (d / f"{name}.json").write_text(json.dumps(doc, ensure_ascii=False, indent=1), encoding="utf-8")
        log(f"  texts {name}: {len(doc['sentences'])} sentences, {len(doc['dialogues'])} dialogues")


def do_db(game: Game, out: Path, args) -> None:
    d = out / "db"
    d.mkdir(parents=True, exist_ok=True)
    gd = game.gamedata(args.lang[0])
    for name, data in gd.tables.items():
        (d / f"{name}.bin").write_bytes(data)
    rooms = [{"index": r.index, "name": r.name, "objects": r.objects, "anims": r.anims} for r in gd.rooms()]
    (d / "rooms.json").write_text(json.dumps(rooms, indent=1))
    log(f"  db: {len(gd.tables)} tables, {len(rooms)} rooms")


MOVIE_FPS = 30
MOVIE_AUDIO = {"SHIPN": "SHIP"}  # night variant reuses the day soundtrack


def movie_timeline(movie: Movie, audio_seconds: float | None) -> list[float]:
    """Start time of every frame. The game paces frames with an integer
    centisecond timer and keeps them in step with the soundtrack; here the
    durations are scaled so the video ends with the audio."""
    durs = [((r.time & 0x7FFF) // 21) / 100 for r in movie.control]
    total = sum(durs) or 1.0
    scale = audio_seconds / total if audio_seconds else 1.0
    t = 0.0
    starts = []
    for d in durs:
        starts.append(t)
        t += d * scale
    return starts + [t]


def do_movies(game: Game, out: Path, _args) -> None:
    from PIL import Image

    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        log("  ffmpeg not found: writing PNG frames + WAV instead of MP4")
    for an in sorted(game.root.glob("*.AN")):
        name = an.stem.upper()
        movie = Movie.open(an)
        pcm = game.root / f"{MOVIE_AUDIO.get(name, name)}.PCM"
        d = out / "movies" / name
        d.mkdir(parents=True, exist_ok=True)
        wav = d / f"{name}.wav"
        audio_s = None
        if pcm.exists():
            raw = pcm.read_bytes()
            write_wav(wav, raw, PCM_RATE)
            audio_s = len(raw) / PCM_RATE
        starts = movie_timeline(movie, audio_s)

        if ffmpeg:
            cmd = [ffmpeg, "-y", "-loglevel", "error", "-f", "rawvideo", "-pix_fmt", "rgb24",
                   "-s", "320x150", "-r", str(MOVIE_FPS), "-i", "-"]
            if audio_s:
                cmd += ["-i", str(wav), "-c:a", "aac", "-b:a", "96k"]
            cmd += ["-vf", "scale=640:300:flags=neighbor", "-c:v", "libx264", "-pix_fmt", "yuv420p",
                    "-crf", "18", "-shortest", str(d / f"{name}.mp4")]
            proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
            written = 0
            for i, (_rec, rgb) in enumerate(movie.frames()):
                until = round(starts[i + 1] * MOVIE_FPS)
                buf = rgb.tobytes()
                while written < until:
                    proc.stdin.write(buf)
                    written += 1
            proc.stdin.close()
            proc.wait()
        else:
            timing = []
            for i, (rec, rgb) in enumerate(movie.frames()):
                fn = f"{i:05d}.png"
                Image.fromarray(rgb).save(d / fn)
                timing.append({"file": fn, "start": round(starts[i], 3), "flags": rec.flags,
                               "text_id": rec.text_id})
            (d / "timing.json").write_text(json.dumps(timing, indent=0))
        log(f"  {name}: {len(movie.control)} frames, {starts[-1]:.1f}s")


PARTS = {
    "raw": do_raw,
    "screens": do_screens,
    "rooms": do_rooms,
    "objects": do_objects,
    "anims": do_anims,
    "sounds": do_sounds,
    "speech": do_speech,
    "texts": do_texts,
    "db": do_db,
    "movies": do_movies,
}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("game_dir", type=Path)
    ap.add_argument("out_dir", type=Path)
    ap.add_argument("--only", default=",".join(ALL_PARTS), help="parts to extract (default: all)")
    ap.add_argument("--lang", default=None, help="language letters, e.g. I or EIFGSJ (default: all)")
    args = ap.parse_args()

    game = Game(args.game_dir)
    args.lang = list(args.lang.upper()) if args.lang else game.languages()
    parts = [p.strip() for p in args.only.split(",") if p.strip()]
    for p in parts:
        if p not in PARTS:
            sys.exit(f"unknown part '{p}', choose from: {', '.join(ALL_PARTS)}")
    args.out_dir.mkdir(parents=True, exist_ok=True)
    for p in parts:
        log(f"[{p}]")
        PARTS[p](game, args.out_dir, args)


if __name__ == "__main__":
    main()
