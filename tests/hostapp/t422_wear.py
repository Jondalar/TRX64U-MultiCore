#!/usr/bin/env python3
"""T422: what one run of the host wrote to the SPI flash, per 4 KiB sector, and who owns the sector.

  t422_wear.py wear FLASH.bin FLOG...    erase and program counts per sector of the flash logs (ue2emu built with the T422 counter: UE2_FLASH_LOG appends
                                         "E addr size-hex" / "P addr size-hex" per executed erase / page program), owner of each from the volume of FLASH.bin (the
                                         image AFTER the run). A 32/64 KiB block erase counts once for every 4 KiB sector it covers.
  t422_wear.py files FLASH.bin           the directory entry (name, first cluster, size, date and time), the cluster chain and a SHA-256 of the files the T422
                                         question is about: /trx/hostrecovery.app and .stm, /legacy/fullcore.bit, .app, .stm
Owner outside the drive: the sector's address (the host application slots and records are not part of the FAT volume).
"""
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "updater"))
from fatread import Fat, flash_volume  # noqa: E402

SEC = 0x1000
WATCH = ["trx/hostrecovery.app", "trx/hostrecovery.stm", "legacy/fullcore.bit", "legacy/fullcore.app", "legacy/fullcore.stm"]


def load(path):
    raw = open(path, "rb").read()
    base, f = flash_volume(raw)
    return raw, base, f


def walk(f, c=0, prefix=""):
    """(path, entry) of every file and folder of the volume."""
    for e in f.entries(c):
        if e["name"] in (".", ".."):
            continue
        p = prefix + e["name"]
        yield p, e
        if e["dir"]:
            yield from walk(f, e["cl"], p + "/")


def owners(base, f):
    """sector address -> owner text for the FAT volume."""
    own = {}
    bps = f.bps
    def secs(first_sector, count, name):
        a = base + first_sector * bps
        for k in range((count * bps + SEC - 1) // SEC):
            own.setdefault((a // SEC + k) * SEC, name)
    secs(0, f.rsv, "FAT boot sector/reserved")
    secs(f.rsv, f.fatsz, "FAT 1")
    if f.nfat > 1:
        secs(f.rsv + f.fatsz, f.fatsz * (f.nfat - 1), "FAT 2")
    if f.type != 32:
        secs(f.rsv + f.nfat * f.fatsz, f.rootsec, "root directory")
    csz = f.spc * bps
    def cl(c, name):
        a = base + (f.datastart + (c - 2) * f.spc) * bps
        for k in range((csz + SEC - 1) // SEC):
            own.setdefault((a // SEC + k) * SEC, name)
    if f.type == 32:
        for c in f.chain(f.rootcl):
            cl(c, "directory /")
    for p, e in walk(f):
        for c in f.chain(e["cl"]):
            cl(c, ("directory /" if e["dir"] else "") + p + ("/" if e["dir"] else ""))
    return own


def wear(flash, flogs):
    raw, base, f = load(flash)
    own = owners(base, f)
    er, pg = {}, {}
    for fl in flogs:
        for ln in open(fl):
            k, a, n = ln.split()
            a, n = int(a, 16), int(n, 16)
            tab = er if k == "E" else pg
            for s in range(a & ~(SEC - 1), a + n, SEC):
                tab[s] = tab.get(s, 0) + 1
    tot_e, tot_p = sum(er.values()), sum(pg.values())
    print("erases %d (sectors touched %d), page programs %d" % (tot_e, len(er), tot_p))
    by = {}
    for s, n in er.items():
        by.setdefault(own.get(s, "outside the drive"), []).append((s, n))
    rows = sorted(((sum(n for _, n in v), o, v) for o, v in by.items()), reverse=True)
    for t, o, v in rows:
        top = max(v, key=lambda x: x[1])
        print("  %5d erases  %-40s %3d sectors, most-erased 0x%06x x%d" % (t, o, len(v), top[0], top[1]))
    if er:
        s, n = max(er.items(), key=lambda x: x[1])
        print("MOST-ERASED sector 0x%06x x%d owner: %s" % (s, n, own.get(s, "outside the drive")))
    # programs without an erase before them are in-place bit clears (counted separately)
    return tot_e, tot_p


def files(flash):
    raw, base, f = load(flash)
    for w in WATCH:
        e = f.find(w)
        if not e:
            print("%-24s absent" % w)
            continue
        ch = f.chain(e["cl"])
        d = f.read(e)
        # the raw directory entry's date and time
        print("%-24s size %8d first cluster %5d clusters %4d contiguous=%s sha256 %s" % (
            w, e["size"], e["cl"], len(ch), all(b == a + 1 for a, b in zip(ch, ch[1:])), hashlib.sha256(d).hexdigest()[:16]))
    return 0


if __name__ == "__main__":
    if len(sys.argv) >= 4 and sys.argv[1] == "wear":
        wear(sys.argv[2], sys.argv[3:])
    elif len(sys.argv) == 3 and sys.argv[1] == "files":
        files(sys.argv[2])
    else:
        sys.exit(__doc__)
