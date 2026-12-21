#!/usr/bin/env python3
"""Host checks for the bloom animator.

Compiles sources/rediviva-splash and checks the packed asset against the
approved fixture frames. Also checks that the boot script backgrounds the
animator, that sway's background is charcoal, and that a missing asset
falls back to rediviva-wordmark-splash. This does not boot a device.
"""

import hashlib
import mmap
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent
ART_W = 640
ART_H = 480
ART_MAX_Y = 330
CHARCOAL = (0x2B, 0x2A, 0x28)
ASSET = ROOT / "assets" / "bloom.rvbl"
ASSET_SHA = "5ecd1e974d5ff94041969662947b9e69fafd1dd47da9be8d1a476413833377f1"


def fail(message):
    print(f"FAIL {message}", file=sys.stderr)
    sys.exit(1)


def run(cmd, **kwargs):
    result = subprocess.run(cmd, check=False, text=True, capture_output=True, **kwargs)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        fail(f"command failed ({result.returncode}): {' '.join(map(str, cmd))}")
    return result


def compile_player(work):
    binary = work / "rediviva-splash"
    run(
        [
            "make",
            "-C",
            str(ROOT / "sources"),
            "clean",
            "all",
            f"CFLAGS=-O2 -Wall -Wextra -Werror",
        ]
    )
    built = ROOT / "sources" / "rediviva-splash"
    binary.write_bytes(built.read_bytes())
    binary.chmod(0o755)
    for leftover in ("rediviva-splash", "splash.o", "puff.o", "dt_rotation.o", "rumble.o"):
        path = ROOT / "sources" / leftover
        if path.exists():
            path.unlink()
    return binary


def rgb_at(raw, x, y):
    offset = (y * ART_W + x) * 3
    return tuple(raw[offset : offset + 3])


def bgra_at(raw, width, x, y):
    offset = (y * width + x) * 4
    pixel = raw[offset : offset + 4]
    return (pixel[2], pixel[1], pixel[0])


def check_asset_hash():
    digest = hashlib.sha256(ASSET.read_bytes()).hexdigest()
    if digest != ASSET_SHA:
        fail(f"bloom.rvbl sha256 {digest}")
    lines = (ROOT / "art" / "frame-sha256.txt").read_text().splitlines()
    if len(lines) != 96:
        fail(f"frame hash list has {len(lines)} lines")
    fixtures = {
        "frame_000.png": 0,
        "frame_048.png": 48,
        "frame_095.png": 95,
    }
    for name, index in fixtures.items():
        digest = hashlib.sha256((ROOT / "art" / "fixtures" / name).read_bytes()).hexdigest()
        listed = lines[index].split()[0]
        if digest != listed:
            fail(f"{name} is not the approved frame {index}")


def check_decode(binary, work):
    out = work / "decode"
    out.mkdir()
    run([str(binary), "--decode", str(ASSET), str(out), "0", "48", "95"])
    rects = run([str(binary), "--rects", str(ASSET)]).stdout
    expected = {
        "frames": "96",
        "fps": "12",
        "art_max_y": "330",
        "bloom": "244 176 150 120",
        "word": "267 315 108 11",
        "redraw": "172 148 297 178",
    }
    got = {}
    for line in rects.splitlines():
        key, value = line.split(" ", 1)
        got[key] = value
    for key, value in expected.items():
        if got.get(key) != value:
            fail(f"{key} is {got.get(key)!r}, expected {value}")
    redraw = [int(part) for part in got["redraw"].split()]
    if redraw[1] + redraw[3] > ART_MAX_Y:
        fail("redraw rect reaches the status band")
    for index in (0, 48, 95):
        png = Image.open(ROOT / "art" / "fixtures" / f"frame_{index:03d}.png").convert("RGB")
        raw = (out / f"frame_{index:03d}.rgb").read_bytes()
        if len(raw) != ART_W * ART_H * 3:
            fail(f"frame {index} rgb length {len(raw)}")
        pixels = png.load()
        for y in range(ART_MAX_Y):
            for x in range(ART_W):
                if rgb_at(raw, x, y) != pixels[x, y]:
                    fail(f"frame {index} pixel {(x, y)} {rgb_at(raw, x, y)} != {pixels[x, y]}")
        for y in range(ART_MAX_Y, ART_H):
            for x in range(0, ART_W, 17):
                if rgb_at(raw, x, y) != CHARCOAL:
                    fail(f"frame {index} painted the status band at {(x, y)}")
    print("decode frames 0, 48, 95 match the approved art")
    return out / "frame_095.rgb"


def check_blit(binary, work, final_rgb):
    out = work / "panel.raw"
    run([str(binary), "--blit", str(ASSET), "95", str(out), "640", "480", "0"])
    raw = out.read_bytes()
    if len(raw) != ART_W * ART_H * 4:
        fail("640x480 blit size")
    status = raw[400 * ART_W * 4 : 401 * ART_W * 4]
    if status != bytes([0x11]) * (ART_W * 4):
        fail("blit wrote the status band")
    rgb = final_rgb.read_bytes()
    # A flower pixel and a rock pixel, both inside the redraw rect.
    for x, y in ((300, 220), (200, 180), (320, 320)):
        if bgra_at(raw, ART_W, x, y) != rgb_at(rgb, x, y):
            fail(f"blit {(x, y)} {bgra_at(raw, ART_W, x, y)} != {rgb_at(rgb, x, y)}")
    wide = work / "hdmi.raw"
    run([str(binary), "--blit", str(ASSET), "95", str(wide), "1920", "1080", "0"])
    hdmi = wide.read_bytes()
    origin_x = (1920 - ART_W) // 2
    origin_y = (1080 - ART_H) // 2
    if bgra_at(hdmi, 1920, 0, 0) != (0x11, 0x11, 0x11):
        fail("HDMI blit painted the corner")
    if bgra_at(hdmi, 1920, 10, 1070) != (0x11, 0x11, 0x11):
        fail("HDMI blit painted the bottom band")
    sx = origin_x + 300
    sy = origin_y + 220
    if bgra_at(hdmi, 1920, sx, sy) != rgb_at(rgb, 300, 220):
        fail("HDMI blit did not center the flower")
    turned = work / "rot180.raw"
    run([str(binary), "--blit", str(ASSET), "95", str(turned), "640", "480", "180"])
    rot = turned.read_bytes()
    ax, ay = 300, 200
    if bgra_at(rot, ART_W, ART_W - 1 - ax, ART_H - 1 - ay) != rgb_at(rgb, ax, ay):
        fail("180 degree rotation did not match the device-tree matrix")
    print("blit keeps the status band and centers on a larger panel")


def check_fallback(binary, work):
    stub_dir = work / "bin"
    stub_dir.mkdir()
    stub = stub_dir / "rediviva-wordmark-splash"
    stub.write_text("#!/bin/sh\necho FALLBACK > \"$REDIVIVA_FALLBACK_MARK\"\nexit 7\n")
    stub.chmod(0o755)
    env = os.environ.copy()
    env["PATH"] = str(stub_dir) + os.pathsep + env.get("PATH", "")
    env["REDIVIVA_FALLBACK_MARK"] = str(work / "mark.txt")
    # No /dev/fb0 on a host. The file stand-in is what the playback check
    # uses. Without it, open_fb returns before the corrupt asset is read.
    env["REDIVIVA_FB_FILE"] = str(work / "fb.raw")
    env["REDIVIVA_FB_GEOM"] = "640x480"
    missing = subprocess.run([str(binary), "--check", str(work / "missing.rvbl")], check=False)
    if missing.returncode == 0:
        fail("--check accepted a missing asset")
    bad = bytearray(ASSET.read_bytes())
    bad[200] ^= 0x5A
    bad_path = work / "bad.rvbl"
    bad_path.write_bytes(bad)
    corrupt = subprocess.run([str(binary), "--check", str(bad_path)], check=False)
    if corrupt.returncode == 0:
        fail("--check accepted a corrupt asset")
    played = subprocess.run([str(binary), str(bad_path)], check=False, env=env, text=True, capture_output=True)
    if played.returncode != 7 or (work / "mark.txt").read_text().strip() != "FALLBACK":
        fail(f"corrupt asset did not exec rediviva-wordmark-splash ({played.returncode})")
    print("missing and corrupt assets fall back to the wordmark")


def check_playback(binary, work):
    fb_path = work / "fb.raw"
    pid_path = work / "player.pid"
    env = os.environ.copy()
    env.update(
        {
            "REDIVIVA_FB_FILE": str(fb_path),
            "REDIVIVA_FB_GEOM": "640x480",
            "REDIVIVA_PIDFILE": str(pid_path),
            "REDIVIVA_SPLASH_NO_IDLE": "1",
        }
    )
    started = time.monotonic()
    proc = subprocess.Popen([str(binary), str(ASSET)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    # Popen returns while the animator is still playing. That is the boot contract.
    if proc.poll() is not None:
        fail("animator exited before the first frame")
    deadline = time.monotonic() + 3
    raw = b""
    while time.monotonic() < deadline:
        if fb_path.exists() and fb_path.stat().st_size == ART_W * ART_H * 4:
            raw = fb_path.read_bytes()
            if raw[220 * ART_W * 4 + 300 * 4 : 220 * ART_W * 4 + 300 * 4 + 4] != b"\x00\x00\x00\x00":
                break
        time.sleep(0.02)
    else:
        fail("animator did not paint a frame")
    if time.monotonic() - started > 2.5:
        fail("first paint took long enough to hold the boot script")
    # A console clear wipes the rectangle. The next tick has to put it back.
    # Poke the shared mapping. Replacing the file would truncate it under the player.
    x0, y0, w, h = 172, 148, 297, 178
    with fb_path.open("r+b") as handle:
        mapping = mmap.mmap(handle.fileno(), ART_W * ART_H * 4)
        for y in range(y0, y0 + h):
            start = (y * ART_W + x0) * 4
            mapping[start : start + w * 4] = b"\x00" * (w * 4)
        mapping.flush()
        mapping.close()
    time.sleep(0.35)
    restored = fb_path.read_bytes()
    painted = 0
    for y in range(y0, y0 + h):
        row = restored[(y * ART_W + x0) * 4 : (y * ART_W + x0 + w) * 4]
        painted += sum(1 for byte in row if byte)
    if painted < 1000:
        fail(f"clear was not repaired ({painted} nonzero bytes in the redraw rect)")
    status = restored[410 * ART_W * 4 : 411 * ART_W * 4]
    if status != b"\x00" * (ART_W * 4):
        fail("playback painted the status band")
    proc.send_signal(signal.SIGUSR1)
    try:
        code = proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        proc.kill()
        fail("SIGUSR1 did not stop the animator")
    if code != 0:
        fail(f"animator exit {code}")
    if pid_path.exists():
        fail("pidfile left behind after the sway handoff")
    # TERM is the debug-shell path. Start again and confirm it dies without delay.
    proc = subprocess.Popen([str(binary), str(ASSET)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.2)
    proc.send_signal(signal.SIGTERM)
    try:
        proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        proc.kill()
        fail("SIGTERM did not stop the animator")
    if pid_path.exists():
        fail("pidfile left behind after SIGTERM")
    print("playback does not block, repairs a clear, and stops for sway or a debug shell")


def rumble_level(binary, ms):
    return int(run([str(binary), "--rumble-level", str(ms)]).stdout.strip())


def check_rumble_curve(binary):
    burst = 52428
    fade_lo = 16384
    fade_hi = 36044
    fade_start = 77 * 1000 // 12
    fade_end = 95 * 1000 // 12
    if rumble_level(binary, 0) != burst or rumble_level(binary, 249) != burst:
        fail("opening burst is not 80 percent for the first quarter second")
    if rumble_level(binary, 250) != 0 or rumble_level(binary, fade_start - 1) != 0:
        fail("motor is not off between the opening burst and the wordmark fade")
    if rumble_level(binary, fade_start) != fade_lo:
        fail(f"wordmark fade starts at {rumble_level(binary, fade_start)}, expected {fade_lo}")
    if rumble_level(binary, fade_end) != fade_hi:
        fail(f"wordmark fade ends at {rumble_level(binary, fade_end)}, expected {fade_hi}")
    mid_ms = fade_start + (fade_end - fade_start) // 2
    mid = rumble_level(binary, mid_ms)
    expected_mid = fade_lo + (fade_hi - fade_lo) * (mid_ms - fade_start) // (fade_end - fade_start)
    if mid != expected_mid or not (fade_lo < mid < fade_hi):
        fail(f"wordmark fade is not a straight climb: {mid} at {mid_ms} ms")
    if rumble_level(binary, fade_end + 1) != 0 or rumble_level(binary, 9000) != 0:
        fail("motor stays on after the wordmark fade")
    print("rumble bursts at the start, stays quiet, then ramps through the wordmark fade")


def check_rumble_playback(binary, work):
    fb_path = work / "rumble-fb.raw"
    log_path = work / "rumble.log"
    pid_path = work / "rumble.pid"
    env = os.environ.copy()
    env.update(
        {
            "REDIVIVA_FB_FILE": str(fb_path),
            "REDIVIVA_FB_GEOM": "640x480",
            "REDIVIVA_PIDFILE": str(pid_path),
            "REDIVIVA_SPLASH_NO_IDLE": "1",
            "REDIVIVA_RUMBLE_LOG": str(log_path),
        }
    )
    proc = subprocess.Popen([str(binary), str(ASSET)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    deadline = time.monotonic() + 3
    samples = []
    while time.monotonic() < deadline:
        if log_path.exists():
            samples = [line.split() for line in log_path.read_text().splitlines() if line.strip()]
            if any(int(level) == 52428 for _, level in samples) and any(int(level) == 0 for _, level in samples):
                break
        time.sleep(0.02)
    else:
        proc.kill()
        fail("playback rumble did not burst and then go quiet")
    if not samples or int(samples[0][1]) != 52428:
        proc.kill()
        fail("playback rumble did not start with the opening burst")
    proc.send_signal(signal.SIGUSR1)
    try:
        proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        proc.kill()
        fail("SIGUSR1 did not stop the rumble playback")

    log_path.write_text("")
    env["REDIVIVA_RUMBLE"] = "0"
    proc = subprocess.Popen([str(binary), str(ASSET)], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(0.7)
    proc.send_signal(signal.SIGUSR1)
    try:
        proc.wait(timeout=2)
    except subprocess.TimeoutExpired:
        proc.kill()
        fail("disabled rumble playback did not stop")
    disabled = [line.split() for line in log_path.read_text().splitlines() if line.strip()]
    if not disabled or any(int(level) != 0 for _, level in disabled):
        fail("disabled rumble still wrote a non-zero level")
    print("playback rumble follows the bloom clock and stays off when rumble is disabled")


def check_rumble_dev_fd():
    source = (ROOT / "sources" / "rumble.c").read_text()
    splash = (ROOT / "sources" / "splash.c").read_text()
    if "rumble_hold_boot()" not in splash:
        fail("splash does not keep /dev before the asset load")
    if "openat(g_dev_fd, \"input\"" not in source:
        fail("rumble does not open input through the kept /dev descriptor")
    if "fdopendir" not in source or "openat(dirfd(dir)" not in source:
        fail("rumble does not scan event nodes through the kept directory")
    if 'open_gamepad_dir("/dev/input")' in source or 'open_gamepad_dir("/sysroot/dev/input")' in source:
        fail("rumble still looks up the pad by a path that switch_root drops")
    if 'opendir("/dev/input")' in source or 'opendir("/sysroot/dev/input")' in source:
        fail("rumble still looks up the pad by a path that switch_root drops")
    play_at = splash.index("fb_state = open_fb(&fb);")
    hold_at = splash.index("rumble_hold_boot();")
    load_at = splash.index("if (!load_asset(path, &asset, 1)")
    if not (play_at < hold_at < load_at):
        fail("the /dev descriptor is not kept before the slow asset load")
    print("rumble keeps the early /dev descriptor and does not reopen the pad by path")


def check_boot_scripts():
    packages = ROOT.parents[1]
    init = (packages / "sysutils" / "busybox" / "scripts" / "init").read_text()
    start = init.index("load_splash() {")
    end = init.index("\ndo_reboot()", start)
    body = init[start:end]
    if "rediviva-splash >/dev/null 2>&1 &" not in body:
        fail("boot script does not background the animator")
    if "\n  wait" in body or body.strip().endswith("wait"):
        fail("boot script waits on the animator")
    if "/usr/bin/rediviva-wordmark-splash &" in body:
        fail("wordmark fallback is backgrounded")
    if "kill -TERM" not in init[init.index("debug_shell()"): init.index("error()")]:
        fail("debug shell does not stop the animator")
    for required in (
        r"\033]P02B2A28",
        r"\033]P7F4EBDD",
        "==> Loading, please wait...",
        "==> Initializing, please wait...",
        "$(cat /sysroot/etc/issue)",
    ):
        if required not in init:
            fail(f"boot status text changed: missing {required}")
    autostart = (packages / "sysutils" / "autostart" / "sources" / "autostart").read_text()
    if "clear >/dev/console" in autostart:
        fail("autostart still clears the console after the splash")
    sway = (packages / "wayland" / "compositor" / "sway" / "autostart" / "111-sway-init").read_text()
    if sway.count('bg #2B2A28 solid_color') < 1:
        fail("sway background is not charcoal")
    if "bg #000000" in sway:
        fail("sway still clears to black")
    dropin = (ROOT / "system.d" / "rediviva-splash.conf").read_text()
    if "ExecStartPre=-/usr/bin/rediviva-splash-stop" not in dropin:
        fail("sway drop-in does not stop the animator")
    package = (ROOT / "package.mk").read_text()
    init_install = package.split("makeinstall_target()")[0]
    if "bloom.rvbl" in init_install:
        fail("initramfs install copies the picture")
    if "bloom.rvbl" not in package.split("makeinstall_target()")[1]:
        fail("system image install omits the picture")
    if "apply_saved_backlight" not in init:
        fail("boot script does not apply saved brightness")
    splash_at = init.index("\n    load_splash \\")
    saved_at = init.index("\n    apply_saved_backlight \\")
    storage_at = init.index("\n    mount_storage \\")
    if not (storage_at < saved_at < splash_at):
        fail("saved brightness is not applied after storage and before the splash")
    if "load_joypad" not in init:
        fail("boot script does not load the joypad before the splash")
    joypad_at = init.index("\n    load_joypad \\")
    if not (storage_at < joypad_at < splash_at):
        fail("joypad module is not loaded after storage and before the splash")
    if "kernel-overlays/base/lib/modules" not in init or "insmod" not in init:
        fail("boot script does not insmod the joypad from the mounted system image")
    if "apply_backlight_percent 10" not in init:
        fail("boot script does not lower the initial backlight")
    initramfs = (packages / "virtual" / "initramfs" / "package.mk").read_text()
    if "rediviva-splash:init" not in initramfs or "rocknix-splash:init" not in initramfs:
        fail("initramfs dependencies dropped a splash player")
    image = (packages / "virtual" / "image" / "package.mk").read_text()
    if "rediviva-splash" not in image:
        fail("system image does not depend on rediviva-splash")
    print("boot script backgrounds the animator and sway stays charcoal")


def check_existing_console():
    script = ROOT.parents[1] / "tools" / "rocknix-splash" / "check_boot_console.py"
    run([sys.executable, str(script)])


def main():
    import tempfile

    check_asset_hash()
    check_boot_scripts()
    check_existing_console()
    with tempfile.TemporaryDirectory(prefix="rediviva-splash-") as tmp:
        work = Path(tmp)
        binary = compile_player(work)
        final = check_decode(binary, work)
        check_blit(binary, work, final)
        check_fallback(binary, work)
        check_playback(binary, work)
        check_rumble_curve(binary)
        check_rumble_dev_fd()
        check_rumble_playback(binary, work)
        bench = run([str(binary), "--bench", str(ASSET)])
        print(bench.stdout.strip())
    print("rediviva splash checks passed")


if __name__ == "__main__":
    main()
