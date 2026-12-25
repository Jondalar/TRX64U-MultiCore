#!/usr/bin/env python3
"""T53 section 8: what a ue2emu run of the installer left in the flash image and on the stick.

  emu_t53_check.py same <a> <b>                       the two files are byte-equal (a flash before and after: nothing was written)
  emu_t53_check.py low <a> <b>                        the two flash images are equal below the flash drive (0x000000-0x3FFFFF, so for both parts) and in the settings (0xFE8000-)
  emu_t53_check.py installed <flash> --part 50T|100T --bit B --app A --recovery R --before <flash before>
        the bitstream at 0, the recovery slot, the guard's record, the application at the addresses of the part; the gaps between them erased
  emu_t53_check.py backup <flash_before> <TRXFL..BIN>   the backup is the 16 MiB of the flash, byte for byte
  emu_t53_check.py report <TRXFL..TXT> [--has TEXT ...]  the report holds the lines asked for and nothing that looks like a setting, a name, a serial number or an address
  emu_t53_check.py tamper <pkg> <out> flip|part50       a damaged copy of a package: one bit of the bitstream blob flipped, or the manifest's part changed to the XC7A50T (CRC redone)
Exit 0 when every check passed."""
import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import trx_pkg as P  # noqa: E402

fails = 0
PART = {"50T": P.IDCODE_50T, "100T": P.IDCODE_100T}


def ok(c, msg):
    global fails
    print(("  ok   " if c else "  FAIL ") + msg)
    fails += not c


def rd(p):
    with open(p, "rb") as f:
        return f.read()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=("same", "low", "fw", "installed", "backup", "report", "tamper"))
    ap.add_argument("a")
    ap.add_argument("b", nargs="?")
    ap.add_argument("c", nargs="?")
    ap.add_argument("--part")
    ap.add_argument("--bit")
    ap.add_argument("--app")
    ap.add_argument("--recovery")
    ap.add_argument("--before")
    ap.add_argument("--has", action="append", default=[])
    a = ap.parse_args()
    if a.cmd == "same":
        x, y = rd(a.a), rd(a.b)
        ok(x == y, "the two files are equal (%d bytes)" % len(x))
    elif a.cmd == "low":
        x, y = rd(a.a), rd(a.b)
        ok(x[:0x400000] == y[:0x400000], "bitstream, application, recovery and record regions (0x000000-0x3FFFFF) are equal")
        ok(x[0xFE8000:] == y[0xFE8000:], "settings (0xFE8000-) are equal")
    elif a.cmd == "fw":                      # everything in front of the flash drive and the settings: the firmware regions of the part
        pm = P.PART_MAP[PART[a.part]]
        x, y = rd(a.a), rd(a.b)
        ok(x[:pm["low_len"]] == y[:pm["low_len"]], "the firmware regions (0x000000-0x%06X) are equal" % (pm["low_len"] - 1))
        ok(x[0xFE8000:] == y[0xFE8000:], "settings (0xFE8000-) are equal")
    elif a.cmd == "installed":
        pm = P.PART_MAP[PART[a.part]]
        f = rd(a.a)
        bit, app, rec = rd(a.bit), rd(a.app), rd(a.recovery)
        ok(f[:len(bit)] == bit, "bitstream at 0x000000 is the package's (%d bytes)" % len(bit))
        # the installer erases the sectors it writes and no more (the same as before T53): the rest of the old bitstream's slot is untouched
        before = rd(a.before)
        end = (len(bit) + 0xFFF) & ~0xFFF
        ok(f[len(bit):end] == b"\xff" * (end - len(bit)), "erased to the end of the last bitstream sector (0x%06X)" % end)
        ok(f[end:pm["rec_addr"]] == before[end:pm["rec_addr"]], "the slot between 0x%06X and the recovery slot (0x%06X) is as it was" % (end, pm["rec_addr"]))
        ok(f[pm["rec_addr"]:pm["rec_addr"] + len(rec)] == rec, "recovery image at 0x%06X is the package's" % pm["rec_addr"])
        ok(f[pm["rec_addr"] + len(rec):pm["record_addr"]] == b"\xff" * (pm["record_addr"] - pm["rec_addr"] - len(rec)), "the rest of the recovery slot is erased")
        want = P.guard_record(len(app), P.crc32(app))
        ok(f[pm["record_addr"]:pm["record_addr"] + 16] == want, "guard record at 0x%06X is {TRXG, %d, CRC %08X, check}" % (pm["record_addr"], len(app), P.crc32(app)))
        ok(f[pm["record_addr"] + 16:pm["bit_slot"]] == b"\xff" * (pm["bit_slot"] - pm["record_addr"] - 16), "the rest of the record sector is erased")
        ok(f[pm["bit_slot"]:pm["bit_slot"] + len(app)] == app, "application at 0x%06X is the package's (%d bytes)" % (pm["bit_slot"], len(app)))
    elif a.cmd == "backup":
        before, bk = rd(a.a), rd(a.b)
        ok(len(bk) == 0x1000000, "the backup is 16 MiB (%d bytes)" % len(bk))
        ok(bk == before, "the backup equals the flash before the test, byte for byte")
    elif a.cmd == "report":
        t = rd(a.a).decode("ascii")
        for h in a.has:
            ok(h in t, "report says: %s" % h)
        ok(not re.search(r"\b\d{1,3}\.\d{1,3}\.\d{1,3}\.\d{1,3}\b", t), "no IP address")
        ok(not re.search(r"([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}", t), "no MAC address")
        ok(not re.search(r"(?i)password|passwd|ssid|serial|wifi|/home/|/users/", t), "no settings, serial number or home path")
    elif a.cmd == "tamper":
        d = bytearray(rd(a.a))
        p, v = -1, None
        i = d.find(P.MAGIC3)
        while i >= 0 and v is None:          # the updater's code holds the magic as a string too: the manifest is the occurrence that parses
            try:
                v = P.parse_manifest(bytes(d[i:i + P.MANIFEST_LEN3]))
                p = i
            except ValueError:
                i = d.find(P.MAGIC3, i + 1)
        assert v is not None, "no TRXPKG03 in the package"
        if a.c == "flip":
            d[p + v["bit_off"] + v["bit_len"] // 2] ^= 1
        elif a.c == "noflag":                # the manifest without the test menu flag (the packer no longer makes one for the XC7A100T), its CRC redone
            struct.pack_into("<I", d, p + 12, v["flags"] & ~P.FLAG_TESTMENU)
            struct.pack_into("<I", d, p + P.MANIFEST_LEN3 - 4, P.crc32(bytes(d[p:p + P.MANIFEST_LEN3 - 4])))
        else:
            struct.pack_into("<I", d, p + 168, P.IDCODE_50T)
            struct.pack_into("<I", d, p + P.MANIFEST_LEN3 - 4, P.crc32(bytes(d[p:p + P.MANIFEST_LEN3 - 4])))
        with open(a.b, "wb") as f:
            f.write(d)
        print("%s: %s" % (a.b, a.c))
    return fails


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
