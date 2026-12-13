#!/usr/bin/env python3
"""Model the Linux 7.2 console sequences used by load_splash.

This is not fbcon and not a framebuffer. It follows the control paths read
from drivers/tty/vt/vt.c in Linux 7.2: OSC P palette slots, DECSTBM, CUP,
and lf() scrolling only inside vc_top..vc_bottom. The splash PNG that draws
status glyphs is a separate simulation.
"""

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
INIT = ROOT.parents[1] / "sysutils" / "busybox" / "scripts" / "init"


def fail(message):
    print(f"FAIL {message}", file=sys.stderr)
    sys.exit(1)


def band_for(rows):
    band = rows // 5
    if band > 8:
        band = 8
    if band < 4:
        band = 4
    if band >= rows:
        band = rows - 2
    if band < 2:
        band = 2
    return rows - band + 1, band


class Console:
    """Enough of the Linux 7.2 VT to check this boot sequence."""

    def __init__(self, rows, cols):
        self.rows = rows
        self.cols = cols
        self.top = 0
        self.bottom = rows
        self.x = 0
        self.y = 0
        self.palette = [(0, 0, 0) for _ in range(16)]
        self.palette[7] = (170, 170, 170)
        self.cells = [[(" ", 7, 0) for _ in range(cols)] for _ in range(rows)]
        self.state = "normal"
        self.params = []
        self.current = ""
        self.digits = []

    def write(self, text):
        for char in text:
            self.feed(char)

    def feed(self, char):
        if self.state == "palette":
            if char in "0123456789abcdefABCDEF":
                self.digits.append(char)
                if len(self.digits) == 7:
                    value = [int(item, 16) for item in self.digits]
                    slot = value[0]
                    self.palette[slot] = (
                        16 * value[1] + value[2],
                        16 * value[3] + value[4],
                        16 * value[5] + value[6],
                    )
                    self.state = "normal"
            else:
                self.state = "normal"
            return
        if self.state == "esc":
            if char == "]":
                self.state = "osc"
            elif char == "[":
                self.state = "csi"
                self.params = []
                self.current = ""
            else:
                self.state = "normal"
            return
        if self.state == "osc":
            if char == "P":
                self.digits = []
                self.state = "palette"
            else:
                self.state = "normal"
            return
        if self.state == "csi":
            if char.isdigit():
                self.current += char
                return
            if char == ";":
                self.params.append(int(self.current or "0"))
                self.current = ""
                return
            self.params.append(int(self.current or "0"))
            self.finish_csi(char)
            self.state = "normal"
            return
        if char == "\033":
            self.state = "esc"
            return
        if char == "\n":
            self.linefeed()
            return
        if char == "\r":
            self.x = 0
            return
        if " " <= char <= "~":
            self.put(char)

    def finish_csi(self, command):
        params = self.params or [0]
        if command == "r":
            top = params[0] or 1
            bottom = params[1] if len(params) > 1 and params[1] else self.rows
            if top < bottom and bottom <= self.rows:
                self.top = top - 1
                self.bottom = bottom
                self.gotoxy(0, 0)
        elif command in ("H", "f"):
            row = (params[0] or 1) - 1
            col = (params[1] if len(params) > 1 and params[1] else 1) - 1
            self.gotoxy(col, row)
        elif command == "A":
            self.gotoxy(self.x, self.y - (params[0] or 1))

    def gotoxy(self, x, y):
        self.x = min(max(x, 0), self.cols - 1)
        if y < 0:
            self.y = 0
        elif y >= self.rows:
            self.y = self.rows - 1
        else:
            self.y = y

    def linefeed(self):
        if self.y + 1 == self.bottom:
            for row in range(self.top, self.bottom - 1):
                self.cells[row] = list(self.cells[row + 1])
            self.cells[self.bottom - 1] = [(" ", 7, 0) for _ in range(self.cols)]
        elif self.y < self.rows - 1:
            self.y += 1

    def put(self, char):
        if self.x >= self.cols:
            self.linefeed()
            self.x = 0
        self.cells[self.y][self.x] = (char, 7, 0)
        self.x += 1

    def text(self, start, end):
        lines = []
        for row in self.cells[start:end]:
            lines.append("".join(cell[0] for cell in row).rstrip())
        return lines


def splash_bytes(rows, issue, status):
    top, _band = band_for(rows)
    return (
        "\033]P02B2A28\033]P7F4EBDD"
        f"\033[{top};{rows}r\033[{top};1H"
        f"{issue}\n{status}"
    )


def check_script():
    text = INIT.read_text()
    if "\033[1000H\\033[2K" in text or "\\033[1000H\\033[2K" in text:
        fail("status is still drawn with a full-line erase from the last row")
    for required in (
        r"\033]P02B2A28",
        r"\033]P7F4EBDD",
        "==> Loading, please wait...",
        "==> Initializing, please wait...",
        "$(cat /sysroot/etc/issue)",
        "rows / 5",
    ):
        if required not in text:
            fail(f"init script is missing {required}")
    if "38;2" in text or "48;2" in text:
        fail("load_splash uses 24-bit SGR")
    issue = (ROOT.parents[1] / "rediviva" / "package.mk").read_text()
    if "Version: ${OS_VERSION} (${OS_BUILD})" not in issue or "Built: ${BUILD_DATE}" not in issue:
        fail("real version/build lines were changed")


def check_palette_and_scroll():
    rows, cols = 30, 53
    top, band = band_for(rows)
    if top < 23 or band < 4:
        fail(f"30-row band {top}+{band} reaches the centered wordmark")
    console = Console(rows, cols)
    for row in range(top - 1):
        console.cells[row][0] = ("L", 7, 0)
    issue = "... Version: 20261107 (release)\n... Built: Sat Nov 7 20:19:46 UTC 2026"
    console.write(splash_bytes(rows, issue, "==> Initializing, please wait..."))
    if console.palette[0] != (0x2B, 0x2A, 0x28) or console.palette[7] != (0xF4, 0xEB, 0xDD):
        fail(f"palette is {console.palette[0]} / {console.palette[7]}")
    visible = "\n".join(console.text(top - 1, rows))
    if "Version: 20261107" not in visible or "Initializing, please wait..." not in visible:
        fail(f"status missing from the band:\n{visible}")
    if any(console.cells[row][0][0] != "L" for row in range(top - 1)):
        fail("status draw changed a row above the scroll band")

    logo = [list(console.cells[row]) for row in range(top - 1)]
    for number in range(40):
        console.write(f"\nresize step {number}")
    if [list(console.cells[row]) for row in range(top - 1)] != logo:
        fail("later newlines scrolled a row above the band")
    tail = "\n".join(console.text(top - 1, rows))
    if "resize step 39" not in tail:
        fail(f"the newest progress line is not visible:\n{tail}")
    if "Version: 20261107" in tail:
        fail("the version line was kept after more lines than the band holds")

    wide = Console(rows, cols)
    wide.write(splash_bytes(rows, issue, "==> Loading, please wait..."))
    wide.write("\n" + ("W" * (cols + 5)))
    if any(wide.cells[row][0][0] == "W" for row in range(top - 1)):
        fail("a wrapped progress line painted above the band")
    print(f"console model rows={rows} band={top}..{rows} palette ok")


def check_update_band():
    text = INIT.read_text()
    start = text.index("check_update() {")
    end = text.index("\nprepare_sysroot()", start)
    body = text[start:end]
    if "clear >/dev/console" in body:
        fail("check_update still clears the console onto row 1")
    if "place_status_band" not in body:
        fail("check_update does not park in the status band")
    if "\\033[J" not in body:
        fail("check_update does not erase from the cursor to the end of the screen")
    if "UPDATE IN PROGRESS" not in body or "Do not turn off the device." not in body:
        fail("check_update dropped the update banner")
    banner = body[body.index("place_status_band"):body.index("Found new .tar archive")]
    if 'echo ""' in banner or "\necho\n" in banner:
        fail("update banner still prints a blank line inside the status band")


def main():
    check_script()
    check_palette_and_scroll()
    check_update_band()
    print("boot console checks passed")


if __name__ == "__main__":
    main()
