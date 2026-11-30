#!/usr/bin/env python3
"""Pack the approved bloom frames into assets/bloom.rvbl.

The approved PNGs are the source of truth. This does not re-run splash.py.
Pass the directory that contains background-static.png and frames/frame_000.png
through frame_095.png. The default is the approved tree this file was written
against, which is not stored in git except for three fixture frames.

    python3 scripts/pack_bloom.py /path/to/approved-root -o assets/bloom.rvbl

approved-root is the directory that holds bloom/background-static.png and
bloom/frames/. The file format is documented in FORMAT.txt and sources/rvbl.h.
Compression is raw deflate (RFC 1951), which sources/puff.c inflates.
"""

import argparse
import hashlib
import struct
import zlib
from pathlib import Path

from PIL import Image

ART_W = 640
ART_H = 480
ART_MAX_Y = 330
BLOOM = (244, 176, 150, 120)  # x, y, w, h. Inclusive span x 244-393, y 176-295.
WORD = (267, 315, 108, 11)  # measured from the approved frames, y 315-325.
HEADER_BYTES = 80
FRAME_BYTES = 32
FRAMES = 96
FPS = 12
CHARCOAL = (0x2B, 0x2A, 0x28)


def deflate(raw):
    compressor = zlib.compressobj(9, zlib.DEFLATED, -15)
    return compressor.compress(raw) + compressor.flush()


def crc32(raw):
    return zlib.crc32(raw) & 0xFFFFFFFF


def delta(frame, background, box):
    x, y, w, h = box
    fp = frame.load()
    bp = background.load()
    out = bytearray(w * h * 4)
    changed = False
    index = 0
    for yy in range(y, y + h):
        for xx in range(x, x + w):
            pixel = fp[xx, yy]
            if pixel != bp[xx, yy]:
                out[index] = pixel[0]
                out[index + 1] = pixel[1]
                out[index + 2] = pixel[2]
                out[index + 3] = 255
                changed = True
            index += 4
    if not changed:
        return b""
    return bytes(out)


def span(raw, y):
    start = y * ART_W * 3
    return raw[start : start + ART_W * 3]


def consider(x, y, box):
    min_x, min_y, max_x, max_y = box
    return min(min_x, x), min(min_y, y), max(max_x, x), max(max_y, y)


def content_redraw(background):
    """Rocks plus the bloom and wordmark. The player repaints this after a console clear.

    outside_boxes() has already required every changed pixel to sit in BLOOM or WORD,
    so the union of those rects with the non-charcoal background is the owned area.
    """
    box = (ART_W, ART_H, -1, -1)
    bg_raw = background.tobytes()
    charcoal = bytes(CHARCOAL)
    for y in range(ART_MAX_Y):
        row = span(bg_raw, y)
        for x in range(ART_W):
            if row[x * 3 : x * 3 + 3] != charcoal:
                box = consider(x, y, box)
    for rect in (BLOOM, WORD):
        box = consider(rect[0], rect[1], box)
        box = consider(rect[0] + rect[2] - 1, rect[1] + rect[3] - 1, box)
    min_x, min_y, max_x, max_y = box
    if max_x < 0:
        raise SystemExit("no painted pixels above the status band")
    return (min_x, min_y, max_x - min_x + 1, max_y - min_y + 1)


def load_frames(approved_root):
    bloom = Path(approved_root) / "bloom"
    background = Image.open(bloom / "background-static.png").convert("RGB")
    if background.size != (ART_W, ART_H):
        raise SystemExit(f"background is {background.size}")
    frames = []
    hashes = []
    for index in range(FRAMES):
        path = bloom / "frames" / f"frame_{index:03d}.png"
        frame = Image.open(path).convert("RGB")
        if frame.size != (ART_W, ART_H):
            raise SystemExit(f"{path} is {frame.size}")
        frames.append(frame)
        hashes.append(hashlib.sha256(path.read_bytes()).hexdigest())
    final = Path(approved_root) / "final-frame-640x480.png"
    if final.is_file():
        final_image = Image.open(final).convert("RGB")
        if final_image.tobytes() != frames[-1].tobytes():
            raise SystemExit("frame 95 is not the approved final frame")
    return background, frames, hashes


def in_box(x, y, box):
    return box[0] <= x < box[0] + box[2] and box[1] <= y < box[1] + box[3]


def outside_boxes(frame, background):
    """Fail if a pixel above the status band changed and is outside both rects."""
    raw = frame.tobytes()
    bg_raw = background.tobytes()
    for y in range(ART_MAX_Y):
        a = span(raw, y)
        b = span(bg_raw, y)
        if a == b:
            continue
        for x in range(ART_W):
            if a[x * 3 : x * 3 + 3] == b[x * 3 : x * 3 + 3]:
                continue
            if in_box(x, y, BLOOM) or in_box(x, y, WORD):
                continue
            raise SystemExit(f"changed pixel {(x, y)} is outside the bloom and wordmark rects")


def pack(approved_root, dest, hash_dest):
    background, frames, hashes = load_frames(approved_root)
    for frame in frames:
        outside_boxes(frame, background)
    redraw = content_redraw(background)
    bg_raw = background.tobytes()
    bg_comp = deflate(bg_raw)
    zlib.decompress(bg_comp, -15)  # pack-time round trip; the device uses puff

    blobs = []
    for frame in frames:
        bloom_raw = delta(frame, background, BLOOM)
        word_raw = delta(frame, background, WORD)
        blobs.append((bloom_raw, word_raw))

    # Layout: header, background stream, frame table, frame streams.
    bg_off = HEADER_BYTES
    table_off = bg_off + len(bg_comp)
    cursor = table_off + FRAMES * FRAME_BYTES
    frame_recs = []
    payload = bytearray()
    for bloom_raw, word_raw in blobs:
        bloom_comp = deflate(bloom_raw) if bloom_raw else b""
        word_comp = deflate(word_raw) if word_raw else b""
        bloom_off = cursor if bloom_comp else 0
        if bloom_comp:
            payload += bloom_comp
            cursor += len(bloom_comp)
        word_off = cursor if word_comp else 0
        if word_comp:
            payload += word_comp
            cursor += len(word_comp)
        frame_recs.append(
            (
                len(bloom_comp),
                len(bloom_raw),
                crc32(bloom_raw) if bloom_raw else 0,
                len(word_comp),
                len(word_raw),
                crc32(word_raw) if word_raw else 0,
                bloom_off,
                word_off,
            )
        )

    header = bytearray(HEADER_BYTES)
    struct.pack_into("<4s", header, 0, b"RVBL")
    fields = [
        (4, 1),
        (6, HEADER_BYTES),
        (8, ART_W),
        (10, ART_H),
        (12, FRAMES),
        (14, FPS),
        (16, BLOOM[0]),
        (18, BLOOM[1]),
        (20, BLOOM[2]),
        (22, BLOOM[3]),
        (24, WORD[0]),
        (26, WORD[1]),
        (28, WORD[2]),
        (30, WORD[3]),
        (32, redraw[0]),
        (34, redraw[1]),
        (36, redraw[2]),
        (38, redraw[3]),
        (40, ART_MAX_Y),
    ]
    for offset, value in fields:
        struct.pack_into("<H", header, offset, value)
    struct.pack_into("<I", header, 44, len(bg_comp))
    struct.pack_into("<I", header, 48, len(bg_raw))
    struct.pack_into("<I", header, 52, crc32(bg_raw))
    struct.pack_into("<I", header, 56, table_off)
    # file crc at offset 64 is filled after the bytes exist.

    table = bytearray()
    for rec in frame_recs:
        table += struct.pack("<8I", *rec)

    blob = bytes(header) + bg_comp + bytes(table) + bytes(payload)
    file_crc = crc32(blob[:64] + b"\x00\x00\x00\x00" + blob[68:])
    blob = blob[:64] + struct.pack("<I", file_crc) + blob[68:]
    if crc32(blob[:64] + b"\x00\x00\x00\x00" + blob[68:]) != file_crc:
        raise SystemExit("file crc round trip failed")

    dest = Path(dest)
    dest.parent.mkdir(parents=True, exist_ok=True)
    dest.write_bytes(blob)
    Path(hash_dest).write_text(
        "".join(f"{digest}  frame_{index:03d}.png\n" for index, digest in enumerate(hashes))
    )
    print(f"wrote {dest} ({len(blob)} bytes)")
    print(f"background deflate {len(bg_comp)} raw {len(bg_raw)}")
    print(f"redraw {redraw} bloom {BLOOM} word {WORD}")
    bloom_total = sum(len(deflate(raw)) if raw else 0 for raw, _ in blobs)
    print(f"bloom deflate sum {bloom_total}")
    return dest


def main():
    here = Path(__file__).resolve().parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "approved_root",
        help="directory containing bloom/frames and final-frame-640x480.png",
    )
    parser.add_argument(
        "-o",
        dest="output",
        default=str(here.parent / "assets" / "bloom.rvbl"),
    )
    parser.add_argument(
        "--hashes",
        default=str(here.parent / "art" / "frame-sha256.txt"),
    )
    args = parser.parse_args()
    pack(args.approved_root, args.output, args.hashes)


if __name__ == "__main__":
    main()
