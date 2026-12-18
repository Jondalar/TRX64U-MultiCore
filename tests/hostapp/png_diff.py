#!/usr/bin/env python3
"""png_diff.py A.png B.png: prints the number of pixels in which two PNGs of the same size differ (a different size: every pixel of the larger one). The flows
of tests/hostapp/emu_t328.sh ask it whether a key changed the screen: the emulated C64 behind the host's panel blinks its cursor, so two pictures of the same
screen are not always the same bytes (cmp), and the panel is not at the same place in every monitor mode (png_panel_same.py reads the top-left 960 x 540).
Standard library only (8-bit RGB or RGBA, not interlaced: what ue2emu's png writes)."""
import struct
import sys
import zlib


def load(path):
    d = open(path, "rb").read()
    pos, idat, w, h, bpp = 8, b"", 0, 0, 3
    while pos < len(d):
        n, t = struct.unpack(">I4s", d[pos:pos + 8])
        c = d[pos + 8:pos + 8 + n]
        if t == b"IHDR":
            w, h, depth, ct, _, _, il = struct.unpack(">IIBBBBB", c)
            if depth != 8 or il != 0 or ct not in (2, 6):
                raise SystemExit("png_diff: %s: unsupported PNG (depth %d, colour type %d, interlace %d)" % (path, depth, ct, il))
            bpp = 3 if ct == 2 else 4
        elif t == b"IDAT":
            idat += c
        pos += 12 + n
    raw, stride, rows, prev = zlib.decompress(idat), w * bpp, [], bytearray(w * bpp)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c2 = prev[i - bpp] if i >= bpp else 0
            if f == 1:
                line[i] = (line[i] + a) & 255
            elif f == 2:
                line[i] = (line[i] + b) & 255
            elif f == 3:
                line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c2
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c2)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c2)) & 255
        rows.append(bytes(line))
        prev = line
    return w, h, bpp, rows


def main(a, b):
    wa, ha, ba, ra = load(a)
    wb, hb, bb, rb = load(b)
    if (wa, ha) != (wb, hb):
        print(max(wa * ha, wb * hb))
        return
    n = 0
    for y in range(ha):
        la, lb = ra[y], rb[y]
        if la == lb:
            continue
        for x in range(wa):
            if la[x * ba:x * ba + 3] != lb[x * bb:x * bb + 3]:
                n += 1
    print(n)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    main(sys.argv[1], sys.argv[2])
