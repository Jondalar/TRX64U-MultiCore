#!/usr/bin/env python3
"""T265 D14: what the installer left in the flash image of a ue2emu run.

  emu_t265_check.py <flash_after.bin> full|cut1|cut2|cut3 --bit B --app A --recovery R
  emu_t265_check.py <flash.bin> stale          put an old host's record (another application) and the start of an old recovery program into the flash

full: bitstream at 0, application at 0x220000, the recovery slot (the image, then erased up to 0x21F000) and the record (16 bytes, then erased) as tools/trx_pkg.py guard_record makes it.
cut1: power cut at the start of the guard step: bitstream and application whole, NO record.
cut3: power cut before the bitstream is written, over a flash that held an old record ("stale"): application whole and verified, the old record gone.
cut2: power cut after the recovery program is in, before the record: as cut1, and the recovery slot holds the image.
Exit 0 when every check passed."""
import argparse
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import trx_pkg as P  # noqa: E402

REC_END = P.REC_RECORD_ADDR
fails = 0


def ok(c, msg):
    global fails
    print(("  ok   " if c else "  FAIL ") + msg)
    fails += not c


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("flash")
    ap.add_argument("kind", choices=("full", "cut1", "cut2", "cut3", "stale"))
    ap.add_argument("--bit")
    ap.add_argument("--app")
    ap.add_argument("--recovery")
    a = ap.parse_args()
    if a.kind == "stale":
        f = bytearray(open(a.flash, "rb").read())
        f[P.REC_RECORD_ADDR:P.REC_RECORD_ADDR + 16] = P.guard_record(0x12340, 0xDEADBEEF)
        f[P.REC_ADDR:P.REC_ADDR + 4096] = b"\x55" * 4096
        open(a.flash, "wb").write(f)
        return 0
    f = open(a.flash, "rb").read()
    bit, app, rec = (open(x, "rb").read() for x in (a.bit, a.app, a.recovery))
    if a.kind != "cut3":                                    # cut3 stops before the bitstream is written
        ok(f[:len(bit)] == bit, "bitstream at 0x000000 is the package's")
    ok(f[P.FLASH_APPL:P.FLASH_APPL + len(app)] == app, "application at 0x220000 is the package's")
    record = f[P.REC_RECORD_ADDR:P.REC_RECORD_ADDR + 4096]
    want = P.guard_record(len(app), P.crc32(app))
    if a.kind in ("cut1", "cut2", "cut3"):
        ok(record == b"\xff" * 4096, "no record yet (the sector is erased)")
        if a.kind == "cut2":
            ok(f[P.REC_ADDR:P.REC_ADDR + len(rec)] == rec, "recovery image at 0x1E0000 is the package's")
        return fails
    ok(f[P.REC_ADDR:P.REC_ADDR + len(rec)] == rec, "recovery image at 0x1E0000 is the package's")
    ok(f[P.REC_ADDR + len(rec):REC_END] == b"\xff" * (REC_END - P.REC_ADDR - len(rec)), "the rest of the recovery slot is erased")
    ok(record[:16] == want, "record is {TRXG, length %d, CRC %08X, check} of the application at 0x220000 (got %s)" % (len(app), P.crc32(app), record[:16].hex()))
    ok(record[16:] == b"\xff" * 4080, "the rest of the record sector is erased")
    return fails


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
