#!/usr/bin/env python3
"""Recolor the supplied settings icons. Alpha and size stay as they are.

-n (drawn on charcoal) becomes champagne gold #D8BC7E.
-f (drawn on the orchid fill) becomes charcoal #2B2A28.
Every pixel keeps its alpha. RGB is replaced with that one color.
"""

import struct
import sys
import zlib
from pathlib import Path

GOLD = (0xD8, 0xBC, 0x7E)
CHARCOAL = (0x2B, 0x2A, 0x28)


def read_png(data):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a png")
    pos = 8
    width = height = color = None
    idat = b""
    while pos + 8 <= len(data):
        length = int.from_bytes(data[pos : pos + 4], "big")
        tag = data[pos + 4 : pos + 8]
        chunk = data[pos + 8 : pos + 8 + length]
        if tag == b"IHDR":
            width, height, bit, color, comp, filt, inter = struct.unpack(">IIBBBBB", chunk[:13])
            if bit != 8 or color != 6 or inter != 0:
                raise ValueError("need 8-bit RGBA")
        elif tag == b"IDAT":
            idat += chunk
        elif tag == b"IEND":
            break
        pos += 12 + length
    raw = zlib.decompress(idat)
    stride = width * 4
    rows = []
    cursor = 0
    prev = bytearray(stride)
    for _y in range(height):
        filt = raw[cursor]
        cursor += 1
        row = bytearray(raw[cursor : cursor + stride])
        cursor += stride
        if filt == 0:
            pass
        elif filt == 1:
            for x in range(stride):
                left = row[x - 4] if x >= 4 else 0
                row[x] = (row[x] + left) & 255
        elif filt == 2:
            for x in range(stride):
                row[x] = (row[x] + prev[x]) & 255
        elif filt == 3:
            for x in range(stride):
                left = row[x - 4] if x >= 4 else 0
                row[x] = (row[x] + ((left + prev[x]) // 2)) & 255
        elif filt == 4:
            for x in range(stride):
                a = row[x - 4] if x >= 4 else 0
                b = prev[x]
                c = prev[x - 4] if x >= 4 else 0
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                pred = a if pa <= pb and pa <= pc else b if pb <= pc else c
                row[x] = (row[x] + pred) & 255
        else:
            raise ValueError("bad filter")
        rows.append(bytes(row))
        prev = row
    return width, height, b"".join(rows)


def write_png(path, width, height, pixels):
    raw = bytearray()
    stride = width * 4
    for y in range(height):
        raw.append(0)
        raw.extend(pixels[y * stride : (y + 1) * stride])

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.write_bytes(png)


def recolor(src, rgb):
    width, height, pix = read_png(src)
    out = bytearray(len(pix))
    for i in range(0, len(pix), 4):
        out[i] = rgb[0]
        out[i + 1] = rgb[1]
        out[i + 2] = rgb[2]
        out[i + 3] = pix[i + 3]
    return width, height, pix, bytes(out)


def main():
    zip_path = Path(sys.argv[1])
    dest = Path(sys.argv[2])
    import zipfile

    dest.mkdir(parents=True, exist_ok=True)
    archive = zipfile.ZipFile(zip_path)
    names = sorted(
        n
        for n in archive.namelist()
        if "/icons/recolor/" in n and n.endswith(".png")
    )
    if len(names) != 42:
        raise SystemExit(f"expected 42 recolor icons, found {len(names)}")
    for name in names:
        base = Path(name).name
        rgb = CHARCOAL if base.endswith("-f.png") else GOLD
        width, height, src, out = recolor(archive.read(name), rgb)
        if width != 48 or height != 48:
            raise SystemExit(f"{base} is {width}x{height}")
        if src[3::4] != out[3::4]:
            raise SystemExit(f"{base} alpha changed")
        write_png(dest / base, width, height, out)
        # Read back and confirm the alpha plane survived the PNG round trip.
        back_w, back_h, back = read_png((dest / base).read_bytes())
        if (back_w, back_h) != (48, 48) or back[3::4] != src[3::4]:
            raise SystemExit(f"{base} round trip failed")
        for i in range(0, len(back), 4):
            if back[i : i + 3] != bytes(rgb):
                raise SystemExit(f"{base} rgb drifted")
        print(f"{base} {width}x{height} alpha_ok rgb={rgb[0]:02X}{rgb[1]:02X}{rgb[2]:02X}")
    print(f"wrote {len(names)} icons to {dest}")


if __name__ == "__main__":
    main()
