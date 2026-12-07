#!/usr/bin/env python3
"""The picture the bench routine must produce.

Each stored line is one TIA background colour. The routine writes 2, then 4,
then 6, and so on, into COLUBK. The TIA keeps bits 7:1, and VGAColorTable
turns that into the NTSC RGB this script reads from the VHDL. A line matches
when at least 154 of its 160 pixels are that colour, which still fails if the
frame writer is moved by one word (8 pixels).
"""
import re
import sys

ROWS = 342
COLS = 160
NEED = 160          # consecutive lines of the ramp
SLACK = 6           # pixels that may still be the previous colour


def rgb565(pixel):
    r = (pixel >> 16) & 0xFF
    g = (pixel >> 8) & 0xFF
    b = pixel & 0xFF
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def ntsc_table(path):
    text = open(path).read()
    table = {}
    for hue_lum, rgb in re.findall(r'when X"00([0-9a-fA-F]{2})"\s*=>\s*outColor\s*<=\s*x"([0-9a-fA-F]{6})"', text):
        key = int(hue_lum, 16)
        if key < 128:
            table[key] = rgb565(int(rgb, 16))
    if len(table) != 128:
        raise SystemExit("colour table has %d NTSC entries" % len(table))
    return table


def colubk(byte, table):
    # COLUBK bit 0 is dropped. The table index is that 7-bit value.
    return table[(byte >> 1) & 0x7F]


def load_rows(path):
    rows = []
    for line in open(path):
        words = line.split()
        if not words:
            continue
        rows.append([int(w, 16) for w in words])
    if len(rows) != ROWS or any(len(r) != COLS for r in rows):
        raise SystemExit("dump is %d rows, wanted %d x %d" % (len(rows), ROWS, COLS))
    return rows


def majority(pixels, table_values):
    counts = {}
    for p in pixels:
        counts[p] = counts.get(p, 0) + 1
    colour, n = max(counts.items(), key=lambda kv: kv[1])
    # The first word has to be this colour too. A writer that is one word
    # late puts the previous line's last word there.
    head = sum(1 for p in pixels[:8] if p == colour)
    if colour not in table_values or n < COLS - SLACK or head < 5:
        return None
    return colour


def main():
    dump, table_path = sys.argv[1], sys.argv[2]
    table = ntsc_table(table_path)
    values = set(table.values())
    ramp = [colubk((2 + 2 * n) & 0xFF, table) for n in range(128)]
    rows = load_rows(dump)
    got = [majority(r, values) for r in rows]
    best = 0
    best_at = 0
    for start in range(len(got)):
        for phase in range(len(ramp)):
            n = 0
            while (start + n < len(got) and got[start + n] is not None
                   and got[start + n] == ramp[(phase + n) % len(ramp)]):
                n += 1
            if n > best:
                best = n
                best_at = start
            if n >= NEED:
                print("PASS a2600 pix rows %d..%d (%d lines)" % (start, start + n - 1, n))
                return 0
    print("FAIL a2600 pix best run %d lines at row %d" % (best, best_at))
    for i, colour in enumerate(got[:80]):
        print("  row %3d %s" % (i, "none" if colour is None else "%04X" % colour))
    return 1


if __name__ == "__main__":
    sys.exit(main())
