#!/usr/bin/env python3
"""T310 D6 (T182 S12): the cartridges and the synthetic SuperCPU ROM of the cartridge machine bench (cores/c64scpu/sim/run_crt.sh).

Everything here is our own code and data: no byte of a CMD, Commodore or third-party cartridge ROM.

  gen_c64scpu_crt.py <case> <out dir>   writes <out>/case.crt, <out>/mem/scpu_rom.mem, <out>/mem/c64scpu_rom.mem (zeros), <out>/expect.json, and prints
                                         "+DEXPECT=..." (the bytes the cartridge's program must have stored into the 65816's SRAM, DDR2 0x03000000 + address)
cases:
  normal16k  CRT type 0, EXROM 0 / GAME 0 (16K): one CHIP at $8000 (the program, "CBM80") and one at $A000 (data). The program runs from ROML: it copies a timed
             loop into RAM ($1000) and calls it (markers 0 and 1 around LOOP_CYCLES 65816 cycles: the speed the cartridge runs at), the loop stores $A5 at $2040;
             then it reads 32 bytes spread over ROMH ($A000 + $101 k) to $2000+k and 24 over ROML's data ($8800 + $101 k) to $2020+k - every one in another 64-byte
             line of the cartridge's cache - and stores $5A at $2100 (marker 2).
  magicdesk  CRT type 19 (Magic Desk), EXROM 0 / GAME 1: 128 CHIPs of 8 KiB at $8000, banks 0-127. Bank 0 starts ("CBM80") and copies a routine into RAM ($1000):
             $77 to $8000 (the SRAM under ROML), then for b = 0..127: b to $DE00, $9F00 (the bank's tag, the first ROML read after the write) to $2200+b, $8800+b
             (another line of the bank) to $2280+b; then $80 to $DE00 (bit 7: the cartridge off, EXROM released) and $8000 (now the SRAM: $77) to $2300; $5A at $2100.
The SuperCPU ROM (128 KiB, pattern-filled): the reset vector is $8000 (the boot map shows the ROM at $8000-$FFFF, scpu_cfgtab.txt); the code there copies the
tail to $0300 and runs it from SRAM: hwenable on ($D07E), the boot map off ($D0B6), hwenable off ($D07F) - scpu_mem.v's registers - then what the C64 KERNAL's
reset does with a cartridge ($FCE2 / $FD02): "CBM80" at $8004-$8008 -> JMP ($8000); none -> $EE at $2100 and a halt.
"""
import json
import os
import sys

SRAM = 0x03000000
ROM_SIZE = 0x20000
CBM80 = bytes([0xC3, 0xC2, 0xCD, 0x38, 0x30])


class Asm:
    def __init__(self, org):
        self.org, self.b, self.lab, self.fix = org, bytearray(), {}, []

    def pc(self):
        return self.org + len(self.b)

    def label(self, n):
        self.lab[n] = self.pc()

    def e(self, *x):
        self.b += bytes(x)

    def abs_(self, op, a):
        self.e(op, a & 255, a >> 8)

    def br(self, op, n):
        self.e(op, 0)
        self.fix.append((len(self.b) - 1, n, "rel"))

    def jmp(self, n):
        self.e(0x4C, 0, 0)
        self.fix.append((len(self.b) - 2, n, "abs"))

    def abs_lab(self, op, n):
        self.e(op, 0, 0)
        self.fix.append((len(self.b) - 2, n, "abs"))

    def done(self):
        for at, n, kind in self.fix:
            if kind == "rel":
                d = self.lab[n] - (self.org + at + 1)
                assert -128 <= d <= 127, (n, d)
                self.b[at] = d & 255
            else:
                self.b[at], self.b[at + 1] = self.lab[n] & 255, self.lab[n] >> 8
        return bytes(self.b)


LDA_I, LDX_I, LDY_I, CPX_I = 0xA9, 0xA2, 0xA0, 0xE0
LDA_A, STA_A, STX_A, LDA_AX, STA_AX, CMP_AX = 0xAD, 0x8D, 0x8E, 0xBD, 0x9D, 0xDD
BNE, BPL = 0xD0, 0x10
SEI, CLD, TXS, TXA, TAY, INX, DEX, DEY, RTS = 0x78, 0xD8, 0x9A, 0x8A, 0xA8, 0xE8, 0xCA, 0x88, 0x60


def rom_pat(k):
    return (k * 13 + (k >> 8) * 5 + (k >> 16) * 0x21 + 1) & 0xFF


def scpu_rom():
    """The SuperCPU ROM image: head at $8000 (boot map), tail run at $0300 (SRAM)."""
    t = Asm(0x0300)
    t.abs_(STA_A, 0xD07E); t.abs_(STA_A, 0xD0B6); t.abs_(STA_A, 0xD07F)
    t.e(LDX_I, 4)
    t.label("ck"); t.abs_(LDA_AX, 0x8004); t.abs_lab(CMP_AX, "sig"); t.br(BNE, "no"); t.e(DEX); t.br(BPL, "ck")
    t.e(0x6C, 0x00, 0x80)                                    # JMP ($8000)
    t.label("no"); t.e(LDA_I, 0xEE); t.abs_(STA_A, 0x2100)
    t.label("h"); t.jmp("h")
    t.label("sig"); t.e(*CBM80)
    tail = t.done()
    a = Asm(0x8000)
    a.e(SEI, CLD); a.e(LDX_I, 0xFF); a.e(TXS)
    a.e(LDX_I, 0)
    a.label("cp"); a.abs_(LDA_AX, 0x8100); a.abs_(STA_AX, 0x0300); a.e(INX); a.br(BNE, "cp")
    a.abs_(0x4C, 0x0300)
    head = a.done()
    f = bytearray(rom_pat(k) for k in range(ROM_SIZE))
    for v in (0xFFFC, 0x1FFFC):
        f[v:v + 2] = bytes([0x00, 0x80])
    f[0x8000:0x8000 + len(head)] = head
    assert len(tail) <= 0x100
    f[0x8100:0x8100 + len(tail)] = tail
    return f


def crt(ctype, exrom, game, name, chips):
    h = bytearray(b"C64 CARTRIDGE   ")
    h += (0x40).to_bytes(4, "big") + (0x0100).to_bytes(2, "big") + ctype.to_bytes(2, "big") + bytes([exrom, game])
    h += bytes(6)
    h += name.encode().ljust(32, b"\0")
    assert len(h) == 0x40
    for bank, load, data in chips:
        h += b"CHIP" + (0x10 + len(data)).to_bytes(4, "big") + (0).to_bytes(2, "big") + bank.to_bytes(2, "big")
        h += load.to_bytes(2, "big") + len(data).to_bytes(2, "big") + data
    return bytes(h)


def cart_head(a):
    a.e(0x09, 0x80, 0x09, 0x80); a.e(*CBM80)                # cold and warm start $8009, "CBM80"
    a.e(SEI, CLD); a.e(LDX_I, 0xFF); a.e(TXS)


def copy_to_ram(a, n):
    a.e(LDX_I, 0)
    a.label("c1"); a.abs_(LDA_AX, 0x8100); a.abs_(STA_AX, 0x1000); a.e(INX); a.e(CPX_I, n); a.br(BNE, "c1")


def loop_cycles():
    # from the completed write of STA $0B00 to the completed write of STA $0B01 (65816, E = 1, no branch crosses a page):
    # LDY # (2), 20 x [LDX # (2), 249 x (DEX 2 + BNE taken 3) + DEX 2 + BNE 2, DEY 2, BNE 3 (2 the last time)], STA abs (4)
    inner = 249 * 5 + 4
    return 2 + 20 * (2 + inner + 2) + 19 * 3 + 2 + 4


def normal16k():
    lo = bytearray((o * 11 + (o >> 8) * 5 + 0x21) & 0xFF for o in range(0x2000))
    hi = bytes((o * 7 + (o >> 8) * 13 + 0x5B) & 0xFF for o in range(0x2000))
    r = Asm(0x1000)
    r.abs_(STA_A, 0x0B00); r.e(LDY_I, 20)
    r.label("l1"); r.e(LDX_I, 250)
    r.label("l2"); r.e(DEX); r.br(BNE, "l2"); r.e(DEY); r.br(BNE, "l1")
    r.abs_(STA_A, 0x0B01); r.e(LDA_I, 0xA5); r.abs_(STA_A, 0x2040); r.e(RTS)
    ram = r.done()
    assert (0x1000 + len(ram)) >> 8 == 0x10                      # no branch crosses a page (loop_cycles)
    a = Asm(0x8000)
    cart_head(a)
    copy_to_ram(a, len(ram))
    a.abs_(0x20, 0x1000)                                          # JSR $1000
    a.e(LDA_I, 0x00); a.e(0x85, 0xFB); a.e(LDA_I, 0xA0); a.e(0x85, 0xFC); a.e(LDX_I, 0)
    a.label("s1"); a.e(TXA, TAY); a.e(0xB1, 0xFB); a.abs_(STA_AX, 0x2000); a.e(0xE6, 0xFC); a.e(INX); a.e(CPX_I, 32); a.br(BNE, "s1")
    a.e(LDA_I, 0x88); a.e(0x85, 0xFC); a.e(LDX_I, 0)
    a.label("s2"); a.e(TXA, TAY); a.e(0xB1, 0xFB); a.abs_(STA_AX, 0x2020); a.e(0xE6, 0xFC); a.e(INX); a.e(CPX_I, 24); a.br(BNE, "s2")
    a.e(LDA_I, 0x5A); a.abs_(STA_A, 0x2100); a.abs_(STA_A, 0x0B02)
    a.label("h"); a.jmp("h")
    code = a.done()
    assert len(code) <= 0x100 and len(ram) <= 0x100
    lo[0:len(code)] = code
    lo[0x100:0x100 + len(ram)] = ram
    e = [(0x2000 + k, hi[0x101 * k]) for k in range(32)]
    e += [(0x2020 + k, lo[0x800 + 0x101 * k]) for k in range(24)]
    e += [(0x2040, 0xA5), (0x2100, 0x5A)]
    image = crt(0, 0, 0, "TRX64 T310 NORMAL 16K", [(0, 0x8000, bytes(lo)), (0, 0xA000, hi)])
    return image, e, {"loop_cycles": loop_cycles(), "marks": [0, 1, 2]}


def md_byte(b, o):
    return (b * 0x1D + o * 7 + (o >> 8) * 3 + 0x11) & 0xFF


def magicdesk():
    banks = []
    for b in range(128):
        d = bytearray(md_byte(b, o) for o in range(0x2000))
        d[0x1F00], d[0x1F01] = b, b ^ 0xFF
        banks.append(d)
    r = Asm(0x1000)
    r.e(LDA_I, 0x77); r.abs_(STA_A, 0x8000); r.abs_(STA_A, 0x0B00)
    r.e(LDX_I, 0)
    r.label("lp"); r.abs_(STX_A, 0xDE00); r.abs_(LDA_A, 0x9F00); r.abs_(STA_AX, 0x2200); r.abs_(LDA_AX, 0x8800); r.abs_(STA_AX, 0x2280)
    r.e(INX); r.br(BPL, "lp")
    r.abs_(STA_A, 0x0B01)
    r.e(LDA_I, 0x80); r.abs_(STA_A, 0xDE00); r.abs_(LDA_A, 0x8000); r.abs_(STA_A, 0x2300)
    r.e(LDA_I, 0x5A); r.abs_(STA_A, 0x2100); r.abs_(STA_A, 0x0B02)
    r.label("h"); r.jmp("h")
    ram = r.done()
    a = Asm(0x8000)
    cart_head(a)
    copy_to_ram(a, len(ram))
    a.abs_(0x4C, 0x1000)
    code = a.done()
    assert len(code) <= 0x100 and len(ram) <= 0x100
    banks[0][0:len(code)] = code
    banks[0][0x100:0x100 + len(ram)] = ram
    e = [(0x2200 + b, b) for b in range(128)]
    e += [(0x2280 + b, banks[b][0x800 + b]) for b in range(128)]
    e += [(0x2300, 0x77), (0x2100, 0x5A)]
    image = crt(19, 0, 1, "TRX64 T310 MAGIC DESK 128", [(b, 0x8000, bytes(banks[b])) for b in range(128)])
    return image, e, {"marks": [0, 1, 2]}


def main():
    case, out = sys.argv[1], sys.argv[2]
    cases = {"normal16k": normal16k, "magicdesk": magicdesk}
    if case not in cases:
        sys.exit("unknown case " + case)
    image, e, exp = cases[case]()
    os.makedirs(os.path.join(out, "mem"), exist_ok=True)
    with open(os.path.join(out, "case.crt"), "wb") as fh:
        fh.write(image)
    with open(os.path.join(out, "mem", "scpu_rom.mem"), "w") as fh:
        fh.write("\n".join("%02x" % x for x in scpu_rom()) + "\n")
    with open(os.path.join(out, "mem", "c64scpu_rom.mem"), "w") as fh:
        fh.write("0000\n" * 10240)
    with open(os.path.join(out, "expect.json"), "w") as fh:
        json.dump(exp, fh)
    print("+DEXPECT=" + ",".join("%08x:%02x" % (SRAM + a, v) for a, v in e))


if __name__ == "__main__":
    main()
