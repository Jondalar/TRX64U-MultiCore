#!/usr/bin/env python3
"""T358 D18: what a power cut at any point of a run would have left of the boot menu and host.cfg on the flash drive.

  t358_cuts.py FLASH-BEFORE.bin FLASH.log

FLASH.log is written by ue2emu with t358_ue2emu.patch (UE2_FLASH_LOG=<file>: every executed erase and page program with its emulated time and its bytes; the patch is against u64-emulator
0.8.2). The image before the run is rebuilt operation by operation; after each one /trx/menu.cfg (or a whole menu.new) and /trx/host.cfg are read from it. One line per sector write, with the
owner of the sector and how many cuts inside the write lose one of them; then the erases by owner. 50T layout (the emulator flows' machine)."""
import os
import sys
from collections import Counter

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "updater"))
from fatread import Fat, SECTOR, flash_disk, C64U_CAPS  # noqa: E402

BASE, NSEC = flash_disk(C64U_CAPS)
END = BASE + NSEC * SECTOR


def owners(img):
    f = Fat(bytes(img[BASE:END]))
    o = {0: "boot sector"}
    for i in range(f.fatsz * f.nfat):
        o[f.rsv + i] = "FAT %d" % i
    for i in range(f.rootsec):
        o[f.rsv + f.nfat * f.fatsz + i] = "dir /"

    def walk(c, p):
        for e in f.entries(c):
            if e["name"] in (".", ".."):
                continue
            for x in f.chain(e["cl"]) if e["cl"] else []:
                o.setdefault(f.datastart + x - 2, ("dir " if e["dir"] else "") + p + e["name"])
            if e["dir"] and e["cl"]:
                walk(e["cl"], p + e["name"] + "/")
    try:
        walk(0, "/")
    except Exception:       # a torn image: what was read so far
        pass
    return o


def lost(img):
    f = Fat(bytes(img[BASE:END]))

    def rd(name):
        try:
            e = f.find(name)
            return f.read(e) if e else b""
        except Exception:
            return b""

    def whole(t):
        ls = t.split(b"\n")[:-1]
        return bool(ls) and ls[-1] == b"end=%d" % t.count(b"\ncore=")
    a = rd("trx/menu.cfg")
    r = [] if whole(a) or whole(rd("trx/menu.new")) else ["menu (%d bytes left)" % len(a)]
    return ", ".join(r + ([] if rd("trx/host.cfg") else ["host.cfg"]))


def main(before, log):
    img = bytearray(open(before, "rb").read())
    ops = [ln.split() for ln in open(log)]
    sec = lambda o: (int(o[1], 16) - BASE) // SECTOR  # noqa: E731

    def apply(o):
        a, n = int(o[1], 16), int(o[2], 16)
        img[a:a + n] = b"\xff" * n if o[0] == "E" else bytes.fromhex(o[4])
    seq, i = [], 0
    while i < len(ops):
        j = i + 1
        while j < len(ops) and ops[i][0] == "E" and ops[j][0] == "P" and sec(ops[j]) == sec(ops[i]):
            j += 1
        bad = []
        for k in range(i, j):
            apply(ops[k])
            why = lost(img) if BASE <= int(ops[k][1], 16) < END else ""
            if why and (k < j - 1 or j == i + 1):
                bad.append(why)
        seq.append((int(ops[i][3]), sec(ops[i]), owners(img).get(sec(ops[i])), j - i, bad))
        i = j
    last, by = owners(img), Counter()
    for ms, s, who, n, bad in seq:
        who = who or last.get(s) or "sector %d" % s
        by["FAT and folders" if who.startswith(("FAT", "dir ")) else who] += 1
        print("%7d ms  %-28s %s" % (ms, who, "%d of %d cuts inside lose: %s" % (len(bad), n, bad[0]) if bad else ""))
    print("%d sector writes: %s" % (len(seq), dict(by.most_common())))


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(*sys.argv[1:])
