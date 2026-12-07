#!/usr/bin/env python3
"""The bench image: a few 6507 bytes, not a cartridge.

The routine turns on one audio channel, then on every scanline writes the
next background colour and waits for WSYNC. The reset vector at $FFFC
points at $F000. Everything else in the 4 KiB window stays the 0 the cart
RAM powers up with. Prints "addr byte" lines.
"""
import sys

code = bytes([
    0xA9, 0x00,       # LDA #0        AUDC0 mode 0 holds the audio bit on
    0x85, 0x15,       # STA $15
    0xA9, 0x0F,       # LDA #15       AUDV0
    0x85, 0x19,       # STA $19
    0xA0, 0x02,       # LDY #2        first background colour
    0x85, 0x02,       # STA WSYNC
    0x84, 0x09,       # STY COLUBK
    0xC8,             # INY
    0xC8,             # INY           bit 0 of COLUBK is ignored
    0x4C, 0x0A, 0xF0  # JMP $F00A
])
assert len(code) == 0x13
image = {i: b for i, b in enumerate(code)}
image[0xFFC] = 0x00
image[0xFFD] = 0xF0
out = sys.stdout if len(sys.argv) < 2 else open(sys.argv[1], "w")
for addr in sorted(image):
    out.write("%03X %02X\n" % (addr, image[addr]))
if out is not sys.stdout:
    out.close()
