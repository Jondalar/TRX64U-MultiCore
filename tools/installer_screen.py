#!/usr/bin/env python3
"""T351 D6, D18: the screen of the first installer, made from the mock-up.

  tools/installer_screen.py                 writes trx_screen.h and chars.bin of the installer from docs/specs/T351-installer.petmate
  tools/installer_screen.py --take FILE     first takes FILE (a Petmate workspace with its own font) over as that mock-up, keeping only the glyphs its screens use
  tools/installer_screen.py --check         fails when a committed file differs from what the mock-up gives (nothing is written)
  tools/installer_screen.py --render CELLS OUT.png [--cols N]
                                            draws the pages tests/updater/pages_dump.cc writes, with the installer's own characters

trx_screen.h holds the rows of the first screen that stay on every page (the logo, the bar with the version, the frame of the progress bar); the version and every text below are
the installer's (update_trx.cc, trxtexts.h). chars.bin is Gideon's roms/chars.bin (ASCII, its second half reversed; already in this repository) with the graphics of the mock-up's font
in codes the installer's text does not use. The mock-up's font carries glyphs nobody uses: --take blanks them, so that no byte of another character set comes into the repository.
A screen with a graphic the table below does not know stops the script.
"""
import argparse, json, os, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PETMATE = os.path.join(ROOT, "docs/specs/T351-installer.petmate")
BASE = os.path.join(ROOT, "vendor/gideon/roms/chars.bin")
HEADER = os.path.join(ROOT, "vendor/gideon/software/application/update_u2p/trx_screen.h")
CHARS = os.path.join(ROOT, "vendor/gideon/target/u64ii/riscv/update_trx/chars.bin")
FRAME_ROWS = 12                         # rows 0-11: logo, version bar, the step's row (drawn by the installer), the frame of the progress bar
TITLE_ROW, BAR_ROW, BAR_X, BAR_CELLS = 5, 10, 3, 35

# screen code of the mock-up -> our code: the graphics of its font
SHAPES = {0x5B: 0x14, 0x5C: 0x15, 0x5D: 0x16, 0x5E: 0x17, 0x5F: 0x18, 0x7A: 0x19, 0x65: 0x1B,               # logo, bar of the version, check mark, dither
          0x60: 0x80, 0x61: 0x81, 0x62: 0x82, 0x64: 0x83, 0x66: 0x84, 0x67: 0x85, 0x68: 0x86, 0x69: 0x87}   # the frame of the progress bar
CHECK_INV = 0x1A                        # the check mark in a selected (reversed) row
TIP = 0x88                              # TIP + n (n = 1-7): n pixels solid, the rest dithered; the mock-up draws them as 63 and 6A-6D
DITHER = [0x33, 0x33, 0xCC, 0xCC, 0x33, 0x33, 0xCC, 0xCC]
MOCK_TIPS = {0x6A: 3, 0x6B: 6, 0x6C: 4, 0x6D: 2, 0x63: 5}
PALETTE = [(0, 0, 0), (255, 255, 255), (104, 55, 43), (112, 164, 178), (111, 61, 134), (88, 141, 67), (53, 40, 121), (184, 199, 111), (111, 79, 37), (67, 57, 0),
           (154, 103, 89), (68, 68, 68), (108, 108, 108), (154, 210, 132), (108, 94, 181), (149, 149, 149)]


def ascii_of(code):
    """The ASCII code of a letter, digit or sign at the mock-up's screen code, else None."""
    if 1 <= code <= 26:
        return code + 96
    if 32 <= code <= 63 or 65 <= code <= 90:
        return code
    return None


def ours(code):
    if code in SHAPES:
        return SHAPES[code]
    if code == 0xA0:
        return 0xA0                     # the reversed space: a full cell
    if code >= 0x80 and ascii_of(code - 0x80) is not None:
        return ascii_of(code - 0x80) | 0x80
    if ascii_of(code) is not None:
        return ascii_of(code)
    sys.exit("installer_screen: the mock-up uses screen code %02X, which SHAPES does not draw" % code)


def mock():
    d = json.load(open(PETMATE))
    frames = [d["framebufs"][i] for i in d["screens"]]
    fb = frames[0]
    if fb["backgroundColor"] or len(fb["framebuf"]) != 25 or len(fb["framebuf"][0]) != 40:
        sys.exit("installer_screen: the first screen of the mock-up is not 40 x 25 on black")
    return d, frames, d["customFonts"][fb["charset"]]["font"]["bits"]


def take(path):
    d = json.load(open(path))
    frames = [d["framebufs"][i] for i in d["screens"]]
    used = {c["code"] for f in frames for r in f["framebuf"] for c in r}
    for name in {f["charset"] for f in frames}:
        bits = d["customFonts"][name]["font"]["bits"]
        for code in range(len(bits) // 8):
            if code not in used:
                bits[code * 8:code * 8 + 8] = [0] * 8
    out = {"version": d["version"], "screens": list(range(len(frames))), "framebufs": frames, "customFonts": {n: d["customFonts"][n] for n in {f["charset"] for f in frames}}}
    with open(PETMATE, "w") as f:
        json.dump(out, f, separators=(",", ":"), sort_keys=True)
        f.write("\n")


def header():
    fb = mock()[1][0]
    rows = fb["framebuf"][:FRAME_ROWS]
    code, color = [], []
    for y, r in enumerate(rows):
        raw = [x["code"] for x in r]
        if y == BAR_ROW - 2:                            # the heading and the step
            raw = [32] * 40
        if y == BAR_ROW:                                # the bar itself
            raw[BAR_X:BAR_X + BAR_CELLS] = [32] * BAR_CELLS
        c = [ours(v) for v in raw]
        if y == TITLE_ROW:                              # the version comes from the build: the bar is left full
            c = [0xA0 if v > 0x80 else v for v in c]
        code.append(c)
        color.append([x["color"] for x in r])
    if code[BAR_ROW][BAR_X - 1] != SHAPES[0x62] or code[BAR_ROW][BAR_X + BAR_CELLS] != SHAPES[0x66] or code[TITLE_ROW][BAR_X] != 0xA0:
        sys.exit("installer_screen: the first screen needs the version bar in row %d and the frame of the progress bar around row %d" % (TITLE_ROW, BAR_ROW))
    out = ["// Made by tools/installer_screen.py from docs/specs/T351-installer.petmate. Do not edit: change the mock-up and run it again.",
           "#ifndef TRX_SCREEN_H", "#define TRX_SCREEN_H", "#include <stdint.h>", "",
           "#define SCR_FRAME_ROWS %d" % FRAME_ROWS, "#define SCR_TITLE_ROW %d" % TITLE_ROW, "#define SCR_BAR_ROW %d" % BAR_ROW,
           "#define SCR_BAR_X %d" % BAR_X, "#define SCR_BAR_CELLS %d" % BAR_CELLS, ""]
    for name, grid in (("scr_code", code), ("scr_color", color)):
        out.append("static const uint8_t %s[SCR_FRAME_ROWS][40] = {" % name)
        out += ["    { " + ", ".join("%d" % x for x in r) + " }," for r in grid]
        out.append("};")
    return ("\n".join(out + ["", "#endif", ""])).encode()


def chars():
    b = bytearray(open(BASE, "rb").read())
    if len(b) != 2048:
        sys.exit("installer_screen: roms/chars.bin is not 2 KB")
    font = mock()[2]

    def put(code, rows):
        b[code * 8:code * 8 + 8] = bytes(rows)

    for theirs, mine in SHAPES.items():
        put(mine, font[theirs * 8:theirs * 8 + 8])
    put(CHECK_INV, [255 ^ x for x in font[0x7A * 8:0x7A * 8 + 8]])
    for n in range(1, 8):
        left = (0xFF00 >> n) & 0xFF
        put(TIP + n, [left | (d & ~left & 0xFF) for d in DITHER])
    used = {c["code"] for f in mock()[1] for r in f["framebuf"] for c in r}
    for theirs, n in MOCK_TIPS.items():
        if theirs in used and font[theirs * 8:theirs * 8 + 8] != list(b[(TIP + n) * 8:(TIP + n) * 8 + 8]):
            sys.exit("installer_screen: glyph %02X of the mock-up is not the tip of the bar at %d pixels" % (theirs, n))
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
ap.add_argument("--take", metavar="PETMATE")
ap.add_argument("--render", nargs=2, metavar=("CELLS", "PNG"))
ap.add_argument("--cols", type=int, default=2)
a = ap.parse_args()
if a.render:
    render(a.render[0], a.render[1], a.cols)
    sys.exit(0)
if a.take:
    take(a.take)
bad = 0
for path, data in ((HEADER, header()), (CHARS, chars())):
    if a.check:
        if not os.path.isfile(path) or open(path, "rb").read() != data:
            print("installer_screen: %s differs from the mock-up; run tools/installer_screen.py" % os.path.relpath(path, ROOT)); bad = 1
    else:
        open(path, "wb").write(data)
sys.exit(bad)
