#!/usr/bin/env python3
import struct
import sys
import zlib
from pathlib import Path


def chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def convert(src, dst):
    data = Path(src).read_bytes()
    header, _, rest = data.partition(b"\n")
    if header != b"P6":
        raise SystemExit(f"{src} is not a binary PPM")
    dims, _, rest = rest.partition(b"\n")
    width, height = (int(part) for part in dims.split())
    depth, _, pixels = rest.partition(b"\n")
    if depth != b"255":
        raise SystemExit("unexpected PPM depth")
    raw = b"".join(b"\x00" + pixels[y * width * 3:(y + 1) * width * 3] for y in range(height))
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    Path(dst).write_bytes(png)


if __name__ == "__main__":
    convert(sys.argv[1], sys.argv[2])
