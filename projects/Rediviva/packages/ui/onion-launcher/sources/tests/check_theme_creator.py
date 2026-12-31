#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host check for Theme Creator swatch counts and WCAG contrast.

Run from the launcher sources directory, or from anywhere:

  python3 tests/check_theme_creator.py
"""

from pathlib import Path

SOURCES = Path(__file__).resolve().parents[1]

BACKGROUNDS = [
    ("Black", (0x00, 0x00, 0x00)),
    ("Oxblood", (0x2A, 0x12, 0x15)),
    ("Plum", (0x2A, 0x18, 0x30)),
    ("Navy", (0x14, 0x20, 0x38)),
    ("Forest", (0x14, 0x26, 0x1C)),
    ("Deep Teal", (0x0E, 0x2A, 0x2E)),
    ("Charcoal", (0x2B, 0x2A, 0x28)),
    ("Slate", (0x2E, 0x36, 0x42)),
    ("DMG Green", (0xC4, 0xCF, 0xA1)),
    ("Sand", (0xEA, 0xDC, 0xC2)),
    ("Cloud", (0xE6, 0xEB, 0xEF)),
    ("Paper", (0xF2, 0xEE, 0xE6)),
]

ACCENTS = [
    (0xED, 0x96, 0x96),
    (0xE5, 0x9E, 0x6B),
    (0xD3, 0xA8, 0x25),
    (0x95, 0xBB, 0x21),
    (0x23, 0xC8, 0x23),
    (0x23, 0xC5, 0x82),
    (0x22, 0xC1, 0xB4),
    (0x60, 0xB7, 0xE3),
    (0x8F, 0xAE, 0xEB),
    (0xC0, 0x9F, 0xEE),
    (0xEB, 0x8B, 0xEB),
    (0xEC, 0x93, 0xB8),
    (0xF4, 0xEB, 0xDD),
    (0xE8, 0xA0, 0xCC),
    (0xD8, 0xBC, 0x7E),
    (0xFF, 0xFF, 0xFF),
    (0x8B, 0x1E, 0x1E),
    (0x6E, 0x3B, 0x17),
    (0x57, 0x46, 0x13),
    (0x3E, 0x4E, 0x11),
    (0x12, 0x54, 0x12),
    (0x11, 0x52, 0x37),
    (0x11, 0x51, 0x4C),
    (0x16, 0x4D, 0x69),
    (0x1F, 0x44, 0x90),
    (0x5C, 0x24, 0xAB),
    (0x7C, 0x1A, 0x7C),
    (0x87, 0x1D, 0x49),
    (0x24, 0x21, 0x1F),
    (0xA8, 0x32, 0x6E),
    (0x5E, 0x4B, 0x2A),
    (0x00, 0x00, 0x00),
]

DEEP_ORCHID = (0xA8, 0x32, 0x6E)
GREEN_FILL = (139, 195, 74)
PAPER = (0xF2, 0xEE, 0xE6)


def channel(value):
    scaled = value / 255.0
    if scaled <= 0.04045:
        return scaled / 12.92
    return ((scaled + 0.055) / 1.055) ** 2.4


def luminance(rgb):
    red, green, blue = rgb
    return 0.2126 * channel(red) + 0.7152 * channel(green) + 0.0722 * channel(blue)


def ratio(left, right):
    high = max(luminance(left), luminance(right))
    low = min(luminance(left), luminance(right))
    return (high + 0.05) / (low + 0.05)


def fail(message):
    print(f"FAIL {message}", file=__import__("sys").stderr)
    return 1


def main():
    rc = 0
    ivory_charcoal = ratio((0xF4, 0xEB, 0xDD), (0x2B, 0x2A, 0x28))
    if abs(ivory_charcoal - 12.14) > 0.02:
        rc |= fail(f"ivory/charcoal contrast is {ivory_charcoal:.2f}, expected 12.14")

    orchid_dmg = ratio(DEEP_ORCHID, (0xC4, 0xCF, 0xA1))
    if orchid_dmg >= 4.5:
        rc |= fail(f"Deep Orchid on DMG Green is {orchid_dmg:.2f}, expected below 4.5")
    if abs(orchid_dmg - 3.8) > 0.15:
        rc |= fail(f"Deep Orchid on DMG Green is {orchid_dmg:.2f}, expected about 3.8")

    green_paper = ratio(GREEN_FILL, PAPER)
    if green_paper >= 3.0:
        rc |= fail(f"default battery green on Paper is {green_paper:.2f}, expected below 3")

    for name, background in BACKGROUNDS:
        passing = [accent for accent in ACCENTS if ratio(accent, background) >= 4.5]
        want = 15 if name == "DMG Green" else 16
        if len(passing) != want:
            rc |= fail(f"{name} has {len(passing)} accents, expected {want}")
        if name == "DMG Green" and DEEP_ORCHID in passing:
            rc |= fail("Deep Orchid passed the DMG Green filter")

    names = [
        "Coral", "Apricot", "Marigold", "Lime", "Clover", "Mint", "Lagoon", "Sky",
        "Cornflower", "Lavender", "Fuchsia", "Rose", "Ivory", "Orchid", "Champagne",
        "White", "Crimson", "Rust", "Bronze", "Olive", "Pine", "Evergreen", "Peacock",
        "Ocean", "Cobalt", "Violet", "Mulberry", "Raspberry", "Espresso", "Deep Orchid",
        "Antique Gold", "Ink",
    ]
    source = (SOURCES / "src" / "theme_create.c").read_text(encoding="utf-8")
    for name in names:
        if len(name) > 12:
            rc |= fail(f"swatch name {name} is longer than 12 characters")
        if f'"{name}"' not in source:
            rc |= fail(f"missing swatch name {name}")

    fonts = [
        "Roboto-Regular.ttf",
        "Exo2-Bold.ttf",
        "Inter-Regular.ttf",
        "IBMPlexMono-Regular.ttf",
        "AtkinsonHyperlegible-Regular.ttf",
        "PixelifySans[wght].ttf",
        "Fredoka[wdth,wght].ttf",
        "BarlowCondensed-Regular.ttf",
        "Lora[wght].ttf",
    ]
    for name in fonts:
        path = SOURCES / "fonts" / name
        if not path.is_file():
            rc |= fail(f"missing shared font {name}")

    if rc == 0:
        print("ok")
    return rc


if __name__ == "__main__":
    raise SystemExit(main())
