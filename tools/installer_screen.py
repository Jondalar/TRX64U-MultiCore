#!/usr/bin/env python3
"""T351 D6, D15: the screen of the first installer, made from the mock-up.

  tools/installer_screen.py                 writes trx_screen.h and chars.bin of the installer from docs/specs/T351-installer.petmate
  tools/installer_screen.py --check         fails when a committed file differs from what the mock-up gives (nothing is written)
  tools/installer_screen.py --render CELLS OUT.png [--cols N]
                                            draws the pages tests/updater/pages_dump.cc writes, with the installer's own characters

trx_screen.h holds the rows of the mock-up that stay on every page (the logo, the line under it, the frame of the bar). chars.bin is Gideon's roms/chars.bin (ASCII, already in this
repository) with our own shapes in codes the installer's text does not use. Every shape is drawn below by rule; no byte comes from the C64's character ROM.
A mock-up with another logo is taken over by running this again; a character the table below does not know stops it.
"""
import argparse, json, os, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PETMATE = os.path.join(ROOT, "docs/specs/T351-installer.petmate")
BASE = os.path.join(ROOT, "vendor/gideon/roms/chars.bin")
HEADER = os.path.join(ROOT, "vendor/gideon/software/application/update_u2p/trx_screen.h")
CHARS = os.path.join(ROOT, "vendor/gideon/target/u64ii/riscv/update_trx/chars.bin")
FRAME_ROWS = 18                         # rows 0-17: logo, version line, bar

DITHER = [0x33, 0x33, 0xCC, 0xCC, 0x33, 0x33, 0xCC, 0xCC]
SHAPES = {                              # our code -> eight rows
    0x14: [0xFF, 0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0xFF],        # logo: a full cell with a gap of two lines
    0x15: [0, 0, 0, 0, 0, 0, 0, 0xFF],                        # the upper edge of the bar
    0x16: [0xFF, 0, 0, 0, 0, 0, 0, 0],                        # the lower edge
    0x17: [0x03] * 8,                                         # the left end
    0x18: [0xC0] * 8,                                         # the right end
    0x19: [0x00, 0x01, 0x03, 0x06, 0xCC, 0x78, 0x30, 0x00],   # check mark
    0x1A: [0xFF] * 8,                                         # full cell
    0x1B: DITHER,
}
for n in range(8):                      # the tip of the bar, moving by the pixel: n pixels solid and the rest dithered, then n pixels dithered and the rest empty
    left = (0xFF00 >> n) & 0xFF
    SHAPES[0x80 + n] = [left | (d & ~left & 0xFF) for d in DITHER]
    SHAPES[0x88 + n] = [d & left for d in DITHER]

# screen code of the mock-up (upper/lower set) -> our code
SCREEN = {0xC0: 0x14, 0x64: 0x15, 0x63: 0x16, 0x67: 0x17, 0x65: 0x18, 0x7A: 0x19, 0xA0: 0x1A, 0x66: 0x1B}
PALETTE = [(0, 0, 0), (255, 255, 255), (104, 55, 43), (112, 164, 178), (111, 61, 134), (88, 141, 67), (53, 40, 121), (184, 199, 111), (111, 79, 37), (67, 57, 0),
           (154, 103, 89), (68, 68, 68), (108, 108, 108), (154, 210, 132), (108, 94, 181), (149, 149, 149)]


def ours(code):
    if code in SCREEN:
        return SCREEN[code]
    if 1 <= code <= 26:
        return code + 96                # lower case letters
    if 32 <= code <= 63 or 65 <= code <= 90:
        return code                     # digits, signs, upper case letters
    if code == 0:
        return 0x40
    sys.exit("installer_screen: the mock-up uses screen code %02X, which SCREEN and SHAPES do not draw" % code)


def header(d):
    fb = d["framebufs"][-1]
    if fb["backgroundColor"] or len(fb["framebuf"]) != 25 or len(fb["framebuf"][0]) != 40:
        sys.exit("installer_screen: the last screen of the mock-up is not 40 x 25 on black")
    rows = fb["framebuf"][:FRAME_ROWS]
    out = ["// Made by tools/installer_screen.py from docs/specs/T351-installer.petmate. Do not edit: change the mock-up and run it again.",
           "#ifndef TRX_SCREEN_H", "#define TRX_SCREEN_H", "#include <stdint.h>", "",
           "#define SCR_FRAME_ROWS %d" % FRAME_ROWS]
    text = [y for y, r in enumerate(rows) if any(1 <= c["code"] <= 57 and c["code"] != 32 for c in r)]
    bar = [y for y, r in enumerate(rows) if any(c["code"] == 0x67 for c in r)]
    if len(text) != 1 or len(bar) != 1:
        sys.exit("installer_screen: the mock-up needs one line of text and one bar above row %d" % FRAME_ROWS)
    left = next(x for x, c in enumerate(rows[bar[0]]) if c["code"] == 0x67) + 1
    right = next(x for x, c in enumerate(rows[bar[0]]) if c["code"] == 0x65)
    out += ["#define SCR_LINE_ROW %d         // version and step" % text[0], "#define SCR_BAR_ROW %d" % bar[0],
            "#define SCR_BAR_X %d" % left, "#define SCR_BAR_CELLS %d" % (right - left), ""]
    for name, key in (("scr_code", "code"), ("scr_color", "color")):
        out.append("static const uint8_t %s[SCR_FRAME_ROWS][40] = {" % name)
        for y, r in enumerate(rows):
            v = [32 if y == text[0] else ours(c["code"]) for c in r] if key == "code" else [c["color"] for c in r]
            out.append("    { " + ", ".join("%d" % x for x in v) + " },")
        out.append("};")
    return ("\n".join(out + ["", "#endif", ""])).encode()


def chars():
    b = bytearray(open(BASE, "rb").read())
    if len(b) != 2048:
        sys.exit("installer_screen: roms/chars.bin is not 2 KB")
    for code, rows in SHAPES.items():
        b[code * 8:code * 8 + 8] = bytes(rows)
    return bytes(b)


def render(cells, out, cols):
    from PIL import Image
    rom = open(CHARS, "rb").read()
    pages = [p.split("\n") for p in open(cells).read().split("\f") if p.strip()]
    ims = []
    for p in pages:
        p = [l for l in p if l]
        im = Image.new("RGB", (320, 200)); px = im.load()
        for y in range(25):
            for x in range(40):
                code, color = int(p[1 + y][x * 3:x * 3 + 2], 16), int(p[1 + y][x * 3 + 2], 16)
                for k in range(64):
                    if rom[code * 8 + k // 8] & (128 >> (k % 8)):
                        px[x * 8 + k % 8, y * 8 + k // 8] = PALETTE[color]
        ims.append(im)
    n = (len(ims) + cols - 1) // cols
    s = Image.new("RGB", (336 * cols + 16, 216 * n + 16), (90, 90, 90))
    for i, im in enumerate(ims):
        s.paste(im, (16 + i % cols * 336, 16 + i // cols * 216))
    s.resize((s.width * 2, s.height * 2), 0).save(out)


ap = argparse.ArgumentParser()
ap.add_argument("--check", action="store_true")
ap.add_argument("--render", nargs=2, metavar=("CELLS", "PNG"))
ap.add_argument("--cols", type=int, default=2)
a = ap.parse_args()
if a.render:
    render(a.render[0], a.render[1], a.cols)
    sys.exit(0)
bad = 0
for path, data in ((HEADER, header(json.load(open(PETMATE)))), (CHARS, chars())):
    if a.check:
        if not os.path.isfile(path) or open(path, "rb").read() != data:
            print("installer_screen: %s differs from the mock-up; run tools/installer_screen.py" % os.path.relpath(path, ROOT)); bad = 1
    else:
        open(path, "wb").write(data)
sys.exit(bad)
