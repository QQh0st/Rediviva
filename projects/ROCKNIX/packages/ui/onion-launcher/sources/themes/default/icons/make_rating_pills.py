#!/usr/bin/env python3
"""Draw the four Default playability badges.

The launcher does not render emoji. It blits the PNGs this script writes
next to itself:

  rating-great.png
  rating-good.png
  rating-rough.png
  rating-experimental.png

Geometry matches the approved emoji-pill mockup. A 25x15 capsule holds a
13 px Noto Color Emoji glyph. A 1 px charcoal ring is drawn outside that
capsule, so each file is 27x17. The Rough face also gets a 1 px dark brown
outline, because the yellow face disappears on the yellow fill.

The only emoji source is Noto Color Emoji (SIL Open Font License 1.1).
The script stops if that font is not installed. It will not substitute
another emoji set. See LICENSE-EMOJI.txt in the theme directory.
"""

import os
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))

CHARCOAL = (0x2B, 0x2A, 0x28)
BROWN = (0x6B, 0x45, 0x10)

# Fill colors and emoji. There is no "Perfect" level.
# Great is U+1F929 (star-struck). U+1F601 (grinning face with smiling eyes)
# reads as a grimace at 13 px, so it is not used.
# Good is U+1F642 (slightly smiling face).
# Rough is U+1F610 (neutral face), with the brown outline.
# Experimental is U+1F635 U+200D U+1F4AB (face with spiral eyes).
LEVELS = (
    ("great", (0xE8, 0xA0, 0xCC), "\U0001F929", False),
    ("good", (0x8B, 0xC3, 0x4A), "\U0001F642", False),
    ("rough", (0xF2, 0xC1, 0x4E), "\U0001F610", True),
    ("experimental", (0xE5, 0x60, 0x4D), "\U0001F635\u200D\U0001F4AB", False),
)

CAPSULE_W = 25
CAPSULE_H = 15
EMOJI_PX = 13


def emoji_font():
    """Noto Color Emoji only. A missing file is a hard stop."""
    candidates = []
    override = os.environ.get("NOTO_COLOR_EMOJI", "")
    if override:
        candidates.append(override)
    candidates.extend((
        "/usr/share/fonts/truetype/noto/NotoColorEmoji.ttf",
        "/usr/share/fonts/noto/NotoColorEmoji.ttf",
    ))
    for path in candidates:
        if path and os.path.isfile(path):
            return path
    sys.exit("Noto Color Emoji was not found. Refusing to use another emoji font.")


def emoji_image(font_path, chars, px):
    """The CBDT strike is 109 px. Draw it there, crop, and scale to px."""
    font = ImageFont.truetype(font_path, 109)
    canvas = Image.new("RGBA", (160, 160), (0, 0, 0, 0))
    ImageDraw.Draw(canvas).text((8, 8), chars, font=font, embedded_color=True)
    box = canvas.getbbox()
    if not box:
        sys.exit("Noto Color Emoji drew an empty glyph for %r" % chars)
    cropped = canvas.crop(box)
    side = max(cropped.size)
    square = Image.new("RGBA", (side, side), (0, 0, 0, 0))
    square.alpha_composite(cropped, ((side - cropped.width) // 2, (side - cropped.height) // 2))
    return square.resize((px, px), Image.LANCZOS)


def outlined(face):
    """1 px dark brown circle behind the round face, drawn at 4x."""
    scale = 4
    width, height = face.size
    big = Image.new("RGBA", (width * scale, height * scale), (0, 0, 0, 0))
    ImageDraw.Draw(big).ellipse((0, 0, width * scale - 1, height * scale - 1), fill=BROWN + (255,))
    ring = big.resize((width, height), Image.LANCZOS)
    shrunk = face.resize((width - 2, height - 2), Image.LANCZOS)
    ring.alpha_composite(shrunk, (1, 1))
    return ring


def rounded_capsule(width, height, fill):
    """Anti-aliased capsule: draw at 4x, then reduce."""
    scale = 4
    big = Image.new("RGBA", (width * scale, height * scale), (0, 0, 0, 0))
    ImageDraw.Draw(big).rounded_rectangle(
        (0, 0, width * scale - 1, height * scale - 1),
        radius=height * scale // 2,
        fill=fill + (255,),
    )
    return big.resize((width, height), Image.LANCZOS)


def charcoal_ring(capsule):
    """1 px charcoal ring outside the capsule. The result is 2 px larger."""
    scale = 4
    width = capsule.width + 2
    height = capsule.height + 2
    big = Image.new("RGBA", (width * scale, height * scale), (0, 0, 0, 0))
    ImageDraw.Draw(big).rounded_rectangle(
        (0, 0, width * scale - 1, height * scale - 1),
        radius=height * scale // 2,
        fill=CHARCOAL + (255,),
    )
    ring = big.resize((width, height), Image.LANCZOS)
    ring.alpha_composite(capsule, (1, 1))
    return ring


def make_pill(font_path, fill, chars, brown_outline):
    capsule = rounded_capsule(CAPSULE_W, CAPSULE_H, fill)
    face = emoji_image(font_path, chars, EMOJI_PX)
    if brown_outline:
        face = outlined(face)
    capsule.alpha_composite(face, ((CAPSULE_W - EMOJI_PX) // 2, (CAPSULE_H - EMOJI_PX) // 2))
    return charcoal_ring(capsule)


def main():
    font_path = emoji_font()
    print("emoji font:", font_path)
    for name, fill, chars, brown_outline in LEVELS:
        pill = make_pill(font_path, fill, chars, brown_outline)
        if pill.size != (CAPSULE_W + 2, CAPSULE_H + 2):
            sys.exit("unexpected pill size %s for %s" % (pill.size, name))
        dest = os.path.join(HERE, "rating-%s.png" % name)
        pill.save(dest)
        print("wrote %s %dx%d" % (os.path.basename(dest), pill.width, pill.height))


if __name__ == "__main__":
    main()
