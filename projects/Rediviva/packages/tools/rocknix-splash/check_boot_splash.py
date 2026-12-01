#!/usr/bin/env python3
"""Compile the patched splash program and inspect the framebuffer it writes.

Also checks the PSF2 console font that the 640-wide init path installs.
This does not boot a device. A 640x480 framebuffer is supplied in-process.
"""

import os
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parent
TARBALL_SHA = "aac2f213a4f2edd6cf3f633cb17fa42d4753b7f2498dd6495e117b986e34a3e9"
VERSION = "91af561ceb48440b520ef60385705589cf9bd890"
CHARCOAL = (0x2B, 0x2A, 0x28)
ORCHID = (0xE8, 0xA0, 0xCC)
GOLD = (0xD8, 0xBC, 0x7E)
IVORY = (0xF4, 0xEB, 0xDD)
WIDTH = 640
HEIGHT = 480


def fail(message):
    print(f"FAIL {message}", file=sys.stderr)
    sys.exit(1)


def run(cmd, **kwargs):
    result = subprocess.run(cmd, check=False, text=True, capture_output=True, **kwargs)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        fail(f"command failed: {' '.join(cmd)}")
    return result


def find_tarball():
    candidates = [
        Path("/tmp/splash/dl/src.tar.gz"),
        ROOT / "sources" / f"rocknix-splash-{VERSION}.tar.gz",
    ]
    for path in candidates:
        if path.is_file():
            digest = subprocess.check_output(["sha256sum", str(path)], text=True).split()[0]
            if digest != TARBALL_SHA:
                fail(f"{path} sha256 {digest} != {TARBALL_SHA}")
            return path
    url = f"https://github.com/ROCKNIX/rocknix-splash/archive/{VERSION}.tar.gz"
    dest = Path(tempfile.mkdtemp(prefix="splash-dl-")) / "src.tar.gz"
    run(["curl", "-fsSL", "-o", str(dest), url])
    digest = subprocess.check_output(["sha256sum", str(dest)], text=True).split()[0]
    if digest != TARBALL_SHA:
        fail(f"downloaded sha256 {digest} != {TARBALL_SHA}")
    return dest


def render_splash(work):
    src = work / f"rocknix-splash-{VERSION}"
    run(["tar", "-xzf", str(find_tarball()), "-C", str(work)])
    check_upstream_makefile(src)
    patch = ROOT / "patches" / "0001-rediviva-wordmark.patch"
    run(["patch", "-d", str(src), "-p1", "-i", str(patch)])
    (src / "wordmark.inc").write_bytes((ROOT / "wordmark.inc").read_bytes())
    binary = work / "rocknix-splash"
    run(
        [
            "gcc",
            "-O2",
            "-Wall",
            "-Wextra",
            "-o",
            str(binary),
            "main.c",
            "fbsplash.c",
            "svg_parser.c",
            "svg_renderer.c",
            "dt_rotation.c",
            "-lm",
        ],
        cwd=src,
    )
    strings = subprocess.check_output(["strings", str(binary)], text=True, errors="replace")
    if "rgb(232,160,204)" not in strings or "rgb(216,188,126)" not in strings:
        fail("splash binary is missing the Rediviva palette colors")
    if "rgb(255,85,85)" in strings or "ROCKNIX" in strings:
        fail("splash binary still contains the ROCKNIX wordmark")
    preload = work / "fb_preload.so"
    run(
        [
            "gcc",
            "-shared",
            "-fPIC",
            "-O2",
            "-o",
            str(preload),
            str(ROOT / "sources" / "fb_preload.c"),
            "-ldl",
        ]
    )
    raw_path = work / "fb.raw"
    env = os.environ.copy()
    env["LD_PRELOAD"] = str(preload)
    env["SPLASH_FRAMEBUFFER"] = str(raw_path)
    result = subprocess.run([str(binary)], check=False, text=True, capture_output=True, env=env)
    if result.returncode != 0:
        sys.stderr.write(result.stderr)
        fail(f"rocknix-splash exited {result.returncode}")
    data = raw_path.read_bytes()
    expected = WIDTH * HEIGHT * 4
    if len(data) != expected:
        fail(f"framebuffer is {len(data)} bytes, expected {expected}")
    return data


def pixel(data, x, y):
    value = struct.unpack_from("<I", data, (y * WIDTH + x) * 4)[0]
    return ((value >> 16) & 255, (value >> 8) & 255, value & 255)


def near(color, target, tol=18):
    return all(abs(a - b) <= tol for a, b in zip(color, target))


def blend_of(color, fill):
    """True when color sits on the splash edge blend from charcoal to fill."""
    ratios = []
    for channel, fg, bg in zip(color, fill, CHARCOAL):
        span = fg - bg
        if abs(span) < 12:
            if abs(channel - bg) > 14 and abs(channel - fg) > 14:
                return False
            continue
        ratio = (channel - bg) / span
        if ratio < -0.08 or ratio > 1.08:
            return False
        ratios.append(ratio)
    return not ratios or max(ratios) - min(ratios) < 0.2


def check_framebuffer(data, preview_dir):
    if pixel(data, 0, 0) != CHARCOAL or pixel(data, WIDTH - 1, HEIGHT - 1) != CHARCOAL:
        fail(f"background is {pixel(data, 0, 0)}, expected charcoal {CHARCOAL}")
    orchid = gold = other = 0
    min_x, min_y, max_x, max_y = WIDTH, HEIGHT, 0, 0
    for y in range(HEIGHT):
        for x in range(WIDTH):
            color = pixel(data, x, y)
            if color == CHARCOAL:
                continue
            min_x, min_y = min(min_x, x), min(min_y, y)
            max_x, max_y = max(max_x, x), max(max_y, y)
            if near(color, ORCHID) or blend_of(color, ORCHID):
                orchid += 1
            elif near(color, GOLD) or blend_of(color, GOLD):
                gold += 1
            else:
                other += 1
    if orchid < 1000 or gold < 1000:
        fail(f"wordmark ink is too small: orchid {orchid} gold {gold}")
    if other:
        fail(f"unexpected colors: {other} pixels outside the Rediviva palette")
    ink_w = max_x - min_x + 1
    ink_h = max_y - min_y + 1
    # The renderer fits a 1284x500 box to 60 percent of the panel. The caps
    # occupy the same band the previous wordmark paths did, not the whole box.
    if not (320 <= ink_w <= 420 and 45 <= ink_h <= 120):
        fail(f"wordmark box {ink_w}x{ink_h} is not the 60 percent splash fit")
    center_x = (min_x + max_x) / 2
    center_y = (min_y + max_y) / 2
    if abs(center_x - WIDTH / 2) > 20 or abs(center_y - HEIGHT / 2) > 30:
        fail(f"wordmark center {(center_x, center_y)} is not centered on 640x480")
    image = Image.new("RGB", (WIDTH, HEIGHT))
    image.putdata([pixel(data, x, y) for y in range(HEIGHT) for x in range(WIDTH)])
    image.save(preview_dir / "rediviva-boot-splash-640x480.png")
    print(f"splash ink orchid={orchid} gold={gold} box={ink_w}x{ink_h}")
    return image


def check_font(preview_dir, splash):
    blob = (ROOT / "consolefonts" / "rediviva-roboto.psfu").read_bytes()
    magic, version, header, flags, length, charsize, height, width = struct.unpack_from(
        "<4sIIIIIII", blob
    )
    if magic != b"\x72\xb5\x4a\x86":
        fail(f"PSF magic {magic!r}")
    if version != 0 or header != 32 or flags != 1 or length != 256:
        fail(f"PSF header version={version} header={header} flags={flags} length={length}")
    if width != 12 or height != 16 or charsize != 32:
        fail(f"PSF cell {width}x{height} charsize {charsize}")
    glyphs = blob[header : header + length * charsize]
    if len(glyphs) != length * charsize:
        fail("PSF glyph table is short")

    def glyph(code):
        raw = glyphs[code * charsize : (code + 1) * charsize]
        bits = []
        for row in range(height):
            value = int.from_bytes(raw[row * 2 : row * 2 + 2], "big")
            bits.append([(value >> (15 - col)) & 1 for col in range(width)])
        return bits

    def ink(code):
        return sum(sum(row) for row in glyph(code))

    if ink(ord(" ")) != 0:
        fail("space glyph is not blank")
    for char in "REDIVIVAVersion0123456789":
        if ink(ord(char)) < 8:
            fail(f"glyph {char!r} has too little ink ({ink(ord(char))})")
    for char in ":().,=>":
        if ink(ord(char)) < 1:
            fail(f"glyph {char!r} is blank")
    ofl = (ROOT / "consolefonts" / "Roboto-OFL.txt").read_text(errors="replace")
    if "SIL Open Font License" not in ofl or "Roboto Project Authors" not in ofl:
        fail("Roboto OFL text is not beside the console font")

    lines = [
        "Version: 20251007 (dev)",
        "Built: Wed Oct  7 05:19:08 UTC 2026",
        "==> Loading, please wait...",
    ]
    sample = Image.new("RGB", (width * max(len(line) for line in lines) + 8, height * 3 + 8), CHARCOAL)
    draw_px = sample.load()
    for row, line in enumerate(lines):
        for col, char in enumerate(line):
            for gy, bits in enumerate(glyph(ord(char))):
                for gx, bit in enumerate(bits):
                    if bit:
                        draw_px[4 + col * width + gx, 4 + row * height + gy] = IVORY
    sample.save(preview_dir / "rediviva-boot-status-font.png")

    composed = splash.copy()
    origin_y = HEIGHT - (height * len(lines) + 8)
    for row, line in enumerate(lines):
        for col, char in enumerate(line):
            for gy, bits in enumerate(glyph(ord(char))):
                for gx, bit in enumerate(bits):
                    if bit:
                        composed.putpixel(
                            (8 + col * width + gx, origin_y + row * height + gy),
                            IVORY,
                        )
    draw = ImageDraw.Draw(composed)
    draw.rectangle((0, 0, WIDTH, 22), fill=(0x40, 0x3E, 0x3A))
    draw.text((6, 4), "SIMULATED status glyphs, not the Linux console", fill=IVORY)
    composed.save(preview_dir / "rediviva-boot-preview-640x480.png")
    print(f"psf {width}x{height} glyphs={length} ofl={len(ofl)} bytes")


def check_wordmark_packaging():
    """The wordmark binary is an initramfs file, not a system-image file.

    The upstream Makefile installs rocknix-splash under $(DESTDIR)/usr/bin.
    package.mk renames that path during the init install. The system image
    package does not build this package.
    """
    package = (ROOT / "package.mk").read_text()
    rename = (
        'mv "${INSTALL}/usr/bin/rocknix-splash" '
        '"${INSTALL}/usr/bin/rediviva-wordmark-splash"'
    )
    if rename not in package:
        fail("package.mk does not rename the wordmark into the initramfs path")
    init_hook = package.split("post_makeinstall_init()", 1)
    if len(init_hook) != 2:
        fail("package.mk has no init install hook")
    init_body = init_hook[1].split("post_makeinstall_target()", 1)[0]
    if "rename_wordmark_splash" not in init_body:
        fail("init install does not rename the wordmark binary")
    packages = ROOT.parents[1]
    initramfs = (packages / "virtual" / "initramfs" / "package.mk").read_text()
    if "rocknix-splash:init" not in initramfs:
        fail("initramfs does not depend on rocknix-splash:init")
    image = (packages / "virtual" / "image" / "package.mk").read_text()
    if "rocknix-splash" in image:
        fail("system image package depends on the wordmark splash")
    init = (packages / "sysutils" / "busybox" / "scripts" / "init").read_text()
    if "/usr/bin/rediviva-wordmark-splash" not in init:
        fail("init does not call the initramfs wordmark binary")


def check_upstream_makefile(src):
    text = (src / "Makefile").read_text()
    required = (
        "TARGET=rocknix-splash",
        "PREFIX=/usr",
        "BINDIR=$(PREFIX)/bin",
        "install -m 755 $(TARGET) $(DESTDIR)$(BINDIR)",
    )
    for line in required:
        if line not in text:
            fail(f"upstream Makefile no longer installs /usr/bin/rocknix-splash ({line})")


def check_scope():
    packages = ROOT.parents[1]
    check_wordmark_packaging()
    init = (packages / "sysutils" / "busybox" / "scripts" / "init").read_text()
    if "setfont -C /dev/console rediviva-roboto.psfu" not in init:
        fail("640-wide console does not select the Roboto font")
    if init.count("spleen-") < 3:
        fail("other console widths no longer keep spleen")
    for required in (
        '$(cat /sysroot/etc/issue)',
        "==> Loading, please wait...",
        "==> Initializing, please wait...",
    ):
        if required not in init:
            fail(f"boot status text changed: missing {required}")
    issue = (packages / "rediviva" / "package.mk").read_text()
    if "Version: ${OS_VERSION} (${OS_BUILD})" not in issue or "Built: ${BUILD_DATE}" not in issue:
        fail("real version/build lines in /etc/issue were changed")
    package = (ROOT / "package.mk").read_text()
    if "rediviva-roboto.psfu" not in package or "Roboto-OFL.txt" not in package:
        fail("init install does not ship the font and OFL")
    if VERSION not in package:
        fail("splash package is not pinned to the public commit")


def main():
    preview = Path(os.environ.get("SPLASH_PREVIEW_DIR", "/opt/cursor/artifacts"))
    preview.mkdir(parents=True, exist_ok=True)
    check_scope()
    from check_boot_console import main as check_console
    check_console()
    with tempfile.TemporaryDirectory(prefix="splash-check-") as tmp:
        data = render_splash(Path(tmp))
        splash = check_framebuffer(data, preview)
        check_font(preview, splash)
    print("boot splash checks passed")


if __name__ == "__main__":
    main()
