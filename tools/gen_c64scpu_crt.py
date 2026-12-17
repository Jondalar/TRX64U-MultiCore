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
  easyflash  CRT type 32 (EasyFlash), EXROM 1 / GAME 0 (Ultimax at reset): 64 banks, ROML (tag at $9F00 = b) and ROMH (tag at $1E80 = b ^ $C0). The reset
             vector is the one of ROMH bank 0 ($E000 in Ultimax). That code: marker 0; copies a trampoline into the cartridge RAM ($DF00) and a routine into the
             SRAM ($0200), reads 16 bytes of $DF00 back to $0300, JMP $DF00. The trampoline: marker 1; for b = 0..63: b to $DE00, then $9F00 (ROML) to $0400+b and
             $FE80 (ROMH at $E000) to $0440+b; JSR $0200 (the same from the SRAM, the 65816 at its own speed, to $0480+b / $04C0+b); bank 0; $07 to $DE02 (16K):
             $9F00 to $0500, $BE80 (ROMH at $A000) to $0501, $FFFC/$FFFD (the KERNAL again) to $0502/$0503; $04 to $DE02 (the cartridge off): $77 to $8000 and back
             to $0504 (the SRAM under ROML); $5A to $0505, marker 2. Every store in Ultimax goes below $1000 (the C64 maps nothing else there).
The SuperCPU ROM (128 KiB, pattern-filled) does what the CMD ROM's reset does (SuperCPU DOS 1.40 and 2.04, read with tools/dis65816 outside the repository:
reset $FC90 -> JML $F800FC, the code runs in the ROM's own bank; the KERNAL is read from the SRAM of bank 1 (class KT); it writes $D0B6 and hands over with
JML $00FCE2, the KERNAL's reset routine, or on its cold path ($D20C = 0) with JML $001400, which fires the same restart; its boot reads no $FFFC of bank 0):
its reset vector is $8000 (the boot map shows the ROM at $8000-$FFFF, scpu_cfgtab.txt), whose JML goes on in bank $F8; it puts a KERNAL into the SRAM of
bank 1 (here one page, $01:FF00, whose routine at $FF00 does what the C64 KERNAL's reset does with a cartridge, $FCE2 / $FD02: "CBM80" at $8004-$8008 ->
JMP ($8000); none -> $EE at $2100 and a halt; its vectors are $FF00), turns hwenable on ($D07E), the boot map off ($D0B6), hwenable off ($D07F) - scpu_mem.v's
registers - and hands over with JML $00FF00. The $D07F before the JML is what 2.04 does on both paths and 1.40 on its cold path; 1.40's warm path hands over
with hwenable on, which this ROM does not do (the restart's own hwenable clear is not exercised here). An Ultimax cartridge's own vector is taken only by
scpu_mem.v's restart at that hand-over (T310 Part 8), as the 6510 reads it at a C64 reset.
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
    """The SuperCPU ROM image: the reset code at $8000 (boot map), run on in bank $F8; the KERNAL page at $8200."""
    k = Asm(0xFF00)                                          # the KERNAL page, run at $FF00 of bank 0 through the class KT (bank 1's SRAM)
    k.e(LDX_I, 4)
    k.label("ck"); k.abs_(LDA_AX, 0x8004); k.abs_lab(CMP_AX, "sig"); k.br(BNE, "no"); k.e(DEX); k.br(BPL, "ck")
    k.e(0x6C, 0x00, 0x80)                                    # JMP ($8000)
    k.label("no"); k.e(LDA_I, 0xEE); k.abs_(STA_A, 0x2100)
    k.label("h"); k.jmp("h")
    k.label("sig"); k.e(*CBM80)
    kpage = bytearray(k.done().ljust(0x100, b"\0"))
    kpage[0xFA:0x100] = bytes([0x00, 0xFF] * 3)              # NMI, reset, IRQ: $FF00
    a = Asm(0x8000)
    a.e(0x5C, 0x04, 0x80, 0xF8)                              # JML $F88004: on in the ROM's bank, which the boot map going off does not move (CMD: JML $F800FC)
    a.e(SEI, CLD); a.e(LDX_I, 0xFF); a.e(TXS)
    a.e(LDX_I, 0)
    a.label("kp"); a.e(0xBF, 0x00, 0x82, 0xF8); a.e(0x9F, 0x00, 0xFF, 0x01); a.e(INX); a.br(BNE, "kp")   # LDA $F88200,X / STA $01FF00,X
    a.abs_(STA_A, 0xD07E); a.abs_(STA_A, 0xD0B6); a.abs_(STA_A, 0xD07F)
    a.e(0x5C, 0x00, 0xFF, 0x00)                              # JML $00FF00: the hand-over into the KERNAL's reset routine (CMD: JML $00FCE2), $FFFC unread
    head = a.done()
    f = bytearray(rom_pat(k) for k in range(ROM_SIZE))
    for v in (0xFFFC, 0x1FFFC):
        f[v:v + 2] = bytes([0x00, 0x80])
    assert len(head) <= 0x100
    f[0x8000:0x8000 + len(head)] = head
    f[0x8200:0x8300] = kpage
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


def ef_byte(b, o, hi):
    return (b * 0x2B + o * 5 + (o >> 8) * 11 + (0x63 if hi else 0x35)) & 0xFF


def easyflash():
    lo = [bytearray(ef_byte(b, o, 0) for o in range(0x2000)) for b in range(64)]
    hi = [bytearray(ef_byte(b, o, 1) for o in range(0x2000)) for b in range(64)]
    for b in range(64):
        lo[b][0x1F00] = b
        hi[b][0x1E80] = b ^ 0xC0
    s = Asm(0x0200)                                               # pass 2, from the SRAM
    s.e(LDX_I, 0)
    s.label("s1"); s.abs_(STX_A, 0xDE00); s.abs_(LDA_A, 0x9F00); s.abs_(STA_AX, 0x0480); s.abs_(LDA_A, 0xFE80); s.abs_(STA_AX, 0x04C0)
    s.e(INX); s.e(CPX_I, 64); s.br(BNE, "s1"); s.e(RTS)
    sram = s.done()
    t = Asm(0xDF00)                                               # the trampoline, run from the cartridge RAM
    t.abs_(STA_A, 0x0B01)
    t.e(LDX_I, 0)
    t.label("t1"); t.abs_(STX_A, 0xDE00); t.abs_(LDA_A, 0x9F00); t.abs_(STA_AX, 0x0400); t.abs_(LDA_A, 0xFE80); t.abs_(STA_AX, 0x0440)
    t.e(INX); t.e(CPX_I, 64); t.br(BNE, "t1")
    t.abs_(0x20, 0x0200)                                          # JSR $0200
    t.e(LDA_I, 0x00); t.abs_(STA_A, 0xDE00)
    t.e(LDA_I, 0x07); t.abs_(STA_A, 0xDE02)                       # 16K
    t.abs_(LDA_A, 0x9F00); t.abs_(STA_A, 0x0500); t.abs_(LDA_A, 0xBE80); t.abs_(STA_A, 0x0501)
    t.abs_(LDA_A, 0xFFFC); t.abs_(STA_A, 0x0502); t.abs_(LDA_A, 0xFFFD); t.abs_(STA_A, 0x0503)
    t.e(LDA_I, 0x04); t.abs_(STA_A, 0xDE02)                       # the cartridge off
    t.e(LDA_I, 0x77); t.abs_(STA_A, 0x8000); t.abs_(LDA_A, 0x8000); t.abs_(STA_A, 0x0504)
    t.e(LDA_I, 0x5A); t.abs_(STA_A, 0x0505); t.abs_(STA_A, 0x0B02)
    t.label("h"); t.jmp("h")
    tramp = t.done()
    a = Asm(0xE000)                                               # the reset code in ROMH bank 0 (Ultimax)
    a.e(SEI, CLD); a.e(LDX_I, 0xFF); a.e(TXS)
    a.abs_(STA_A, 0x0B00)
    a.e(LDX_I, 0)
    a.label("c1"); a.abs_(LDA_AX, 0xE100); a.abs_(STA_AX, 0xDF00); a.e(INX); a.e(CPX_I, len(tramp)); a.br(BNE, "c1")
    a.e(LDX_I, 0)
    a.label("c2"); a.abs_(LDA_AX, 0xE200); a.abs_(STA_AX, 0x0200); a.e(INX); a.e(CPX_I, len(sram)); a.br(BNE, "c2")
    a.e(LDX_I, 0)
    a.label("c3"); a.abs_(LDA_AX, 0xDF00); a.abs_(STA_AX, 0x0300); a.e(INX); a.e(CPX_I, 16); a.br(BNE, "c3")
    a.abs_(0x4C, 0xDF00)
    boot = a.done()
    assert len(boot) <= 0x100 and len(tramp) <= 0x100 and len(sram) <= 0x100
    hi[0][0:len(boot)] = boot
    hi[0][0x100:0x100 + len(tramp)] = tramp
    hi[0][0x200:0x200 + len(sram)] = sram
    hi[0][0x1FFA:0x2000] = bytes([0x00, 0xE0] * 3)               # NMI, reset, IRQ: $E000
    e = [(0x0300 + i, tramp[i]) for i in range(16)]
    for base in (0x0400, 0x0480):
        e += [(base + b, b) for b in range(64)] + [(base + 0x40 + b, b ^ 0xC0) for b in range(64)]
    e += [(0x0500, 0x00), (0x0501, 0xC0), (0x0502, 0x00), (0x0503, 0xFF), (0x0504, 0x77), (0x0505, 0x5A)]
    chips = []
    for b in range(64):
        chips += [(b, 0x8000, bytes(lo[b])), (b, 0xA000, bytes(hi[b]))]
    image = crt(32, 1, 0, "TRX64 T310 EASYFLASH 64", chips)
    return image, e, {"marks": [0, 1, 2]}


def main():
    case, out = sys.argv[1], sys.argv[2]
    cases = {"normal16k": normal16k, "magicdesk": magicdesk, "easyflash": easyflash}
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
