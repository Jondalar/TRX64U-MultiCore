#!/usr/bin/env python3
"""T358 D13: the picture of the hardware text layer. ue2emu's png shows the picture but not host/overlay.v's box, so the countdown rows of the power-on wait cannot be seen in it.
This puts them on, the way the gateware draws them (host/overlay.v): the box of OV_BOX_COLS x OV_BOX_ROWS cells of 8 x 9 pixels (app/video/ovtext.cc), the text rows in the middle
of the box, white on black, in the C64 character ROM; every character pixel is SX x SY output pixels (SY the largest of 1..4 that keeps the box inside the active height, SX the largest
that keeps it inside the width, at most 2 x SY), the box centred on the active area.

  ovtext_pic.py [--active WxH] SHOT.png OUT.png CHARGEN.bin "row one" ["row two"]

--active: the mode's active area when the emulator's picture is smaller (480p: 720x480, the picture is 640x480): the picture is centred on black in it first, as the monitor shows it.
"""
import sys

from PIL import Image

BOX_COLS, BOX_ROWS, CW, CH = 41, 21, 8, 9      # app/video/ovtext.h: the box, host/overlay.v: the cell


def main(shot, out, chargen, rows, active=None):
    img = Image.open(shot).convert("RGB")
    if active:
        bg = Image.new("RGB", active, (0, 0, 0))
        bg.paste(img, ((active[0] - img.size[0]) // 2, (active[1] - img.size[1]) // 2))
        img = bg
    aw, ah = img.size
    font = open(chargen, "rb").read()
    bw, bh = BOX_COLS * CW, BOX_ROWS * CH
    sy = max(n for n in (1, 2, 3, 4) if n * bh <= ah) if bh <= ah else 1
    sx = max(n for n in (1, 2, 3, 4) if n * bw <= aw) if bw <= aw else 1
    sx = min(sx, 2 * sy)
    box = Image.new("RGB", (bw, bh), (0, 0, 0))
    px = box.load()
    top = (BOX_ROWS - len(rows)) // 2
    for r, text in enumerate(rows):
        pad = (BOX_COLS - len(text)) // 2
        for k, ch in enumerate(text):
            o = ord(ch)
            sc = o - 96 if "a" <= ch <= "z" else o if o < 96 else 32         # the lower/upper case set of the character ROM at 0x800: screen codes of the text
            for y in range(8):
                bits = font[0x800 + sc * 8 + y]
                for x in range(8):
                    if bits & (0x80 >> x):
                        px[(pad + k) * CW + x, (top + r) * CH + y] = (255, 255, 255)
    box = box.resize((bw * sx, bh * sy), Image.NEAREST)
    img.paste(box, ((aw - box.size[0]) // 2, (ah - box.size[1]) // 2))
    img.save(out)
    print("%s: %dx%d, scale %dx%d, box %dx%d" % (out, aw, ah, sx, sy, box.size[0], box.size[1]))


if __name__ == "__main__":
    if len(sys.argv) < 5 or sys.argv[1] == "--help":
        sys.exit(__doc__)
    a = sys.argv[1:]
    act = None
    if a[0] == "--active":
        act = tuple(int(x) for x in a[1].split("x"))
        a = a[2:]
    main(a[0], a[1], a[2], a[3:], act)
