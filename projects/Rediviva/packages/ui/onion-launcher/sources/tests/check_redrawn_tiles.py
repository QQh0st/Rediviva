#!/usr/bin/env python3
"""Check the fifteen accuracy-redrawn Default system tiles.

Sizes only. This script does not hash the files, so a later approved
replacement can land without editing the test.
"""

import struct
import sys
from pathlib import Path


# Runtime names. sfc.png is the US SNES slot in this theme.
IDS = (
    "fc",
    "pce",
    "pcecd",
    "gg",
    "ngp",
    "gba",
    "sfc",
    "arcade",
    "cps1",
    "cps2",
    "cps3",
    "lynx",
    "megaduck",
    "poke",
    "supervision",
)

PNG_SIG = b"\x89PNG\r\n\x1a\n"
# IHDR color type 6 is 8-bit RGBA when bit depth is 8.
RGBA = 6


def launcher_root():
    # tests/ -> sources/ -> onion-launcher/
    return Path(__file__).resolve().parent.parent.parent


def read_ihdr(path):
    """Return (width, height, bit depth, color type) from the PNG IHDR."""
    data = path.read_bytes()
    if data[:8] != PNG_SIG:
        raise ValueError("%s is not a PNG" % path.name)
    pos = 8
    while pos + 8 <= len(data):
        length = struct.unpack(">I", data[pos:pos + 4])[0]
        kind = data[pos + 4:pos + 8]
        end = pos + 12 + length
        if end > len(data):
            raise ValueError("%s has a truncated chunk" % path.name)
        if kind == b"IHDR":
            if length != 13:
                raise ValueError("%s has a bad IHDR" % path.name)
            width, height, depth, color, _comp, _filt, _inter = struct.unpack(
                ">IIBBBBB", data[pos + 8:pos + 8 + 13]
            )
            return width, height, depth, color
        pos = end
        if kind == b"IEND":
            break
    raise ValueError("%s has no IHDR" % path.name)


def main():
    root = launcher_root()
    icons = root / "sources" / "themes" / "default" / "icons"
    large = root / "packs" / "Rediviva-system-art" / "large"
    failures = []

    def fail(message):
        failures.append(message)
        print("FAIL", message)

    for name in IDS:
        runtime = icons / ("%s.png" % name)
        extract = large / ("%s.png" % name)
        if not runtime.is_file():
            fail("missing runtime tile %s.png" % name)
        else:
            try:
                width, height, depth, color = read_ihdr(runtime)
            except ValueError as err:
                fail("runtime %s" % err)
            else:
                if (width, height, depth, color) != (120, 130, 8, RGBA):
                    fail(
                        "runtime %s.png is %sx%s depth %s color %s, wanted 120x130 8-bit RGBA"
                        % (name, width, height, depth, color)
                    )
        if not extract.is_file():
            fail("missing large extract %s.png" % name)
        else:
            try:
                _width, _height, depth, color = read_ihdr(extract)
            except ValueError as err:
                fail("large %s" % err)
            else:
                if depth != 8 or color != RGBA:
                    fail(
                        "large %s.png is depth %s color %s, wanted 8-bit RGBA"
                        % (name, depth, color)
                    )

    if failures:
        print("%d failure(s)" % len(failures))
        return 1
    print("redrawn tiles: ok (%d runtime, %d large)" % (len(IDS), len(IDS)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
