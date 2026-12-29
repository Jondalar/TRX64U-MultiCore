#!/usr/bin/env python3
"""T53 section 8: what a ue2emu run of the installer left in the flash image and on the stick.

  emu_t53_check.py same <a> <b>                       the two files are byte-equal (a flash before and after: nothing was written)
  emu_t53_check.py low <a> <b>                        the two flash images are equal below the flash drive (0x000000-0x3FFFFF, so for both parts) and in the settings (0xFE8000-)
  emu_t53_check.py installed <flash> --part 50T|100T --bit B --app A --recovery R --before <flash before>
        the bitstream at 0, the recovery slot, the guard's record, the application at the addresses of the part; the gaps between them erased
  emu_t53_check.py backup <flash_before> <TRXFL..BIN>   the backup is the 16 MiB of the flash, byte for byte
  emu_t53_check.py report <TRXFL..TXT> [--has TEXT ...]  the report holds the lines asked for and nothing that looks like a setting, a name, a serial number or an address
  emu_t53_check.py cores <dir of the stick> <flash after> <fix> --part 50T|100T
        <dir>/MultiCore/cores holds the cores of mk_t53_fixture.py expected() under the names they have to have, their records and nothing of the other part; menu.cfg names them; the backup
        (.BIN, a .CFW that passes the package check, commodore-121.cor that cor_pack.py takes) is there and names the part
  emu_t53_check.py drive <flash before> <flash after> --part P      the flash drive and the settings did not change
  emu_t53_check.py restored <flash before> <flash after> --part P   bitstream, application and settings of the flash before the install are back, byte for byte
  emu_t53_check.py tamper <pkg> <out> flip|part50       a damaged copy of a package: one bit of the bitstream blob flipped, or the manifest's part changed to the XC7A50T (CRC redone)
Exit 0 when every check passed."""
import argparse
import os
import re
import struct
import subprocess
import sys

TOOLS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")
sys.path.insert(0, TOOLS)
import cor_pack as C  # noqa: E402
import trx_pkg as P  # noqa: E402
import trx_pkg_check as K  # noqa: E402

fails = 0
PART = {"50T": P.IDCODE_50T, "100T": P.IDCODE_100T}


def ok(c, msg):
    global fails
    print(("  ok   " if c else "  FAIL ") + msg)
    fails += not c


def rd(p):
    with open(p, "rb") as f:
        return f.read()


def cores(stick, flash, fix, part):
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import fatread
    import mk_t53_fixture as F
    want, recs = F.expected(part)
    d = os.path.join(stick, "MultiCore", "cores")               # T351 (T358 D12): the folder of a new installation
    have = {n for n in os.listdir(d) if n.lower().endswith(".cor") and not n.startswith("commodore")}
    ok(have == set(want), "cores/ holds exactly the %d cores for the XC7A%s under their own names%s" % (len(want), part, "" if have == set(want) else ": %s" % sorted(have ^ set(want))))
    bad = [n for n in want if n in have and rd(os.path.join(d, n)) != rd(os.path.join(fix, "cores", want[n]))]
    ok(not bad, "each is the stick's file for this part, byte for byte%s" % (" but %s" % bad if bad else ""))
    ok(all(os.path.isdir(os.path.join(d, n[:-4], s)) for n in want for s in ("roms", "saves", "configs")), "each has its core folder")
    got = {n[:-4]: os.listdir(os.path.join(d, n[:-4])) for n in want}
    got = {k: [x for x in v if x.lower().endswith(".source")] for k, v in got.items()}
    ok({k: v for k, v in got.items() if v} == {k: [k + ".source"] for k in recs}, "source records lie in the folders of %s, as <id>.source" % sorted(recs))
    ok(all(rd(os.path.join(d, k, k + ".source")) == rd(os.path.join(fix, "cores", v)) for k, v in recs.items() if got.get(k)), "each record is the one that belongs to the file")
    pm = P.PART_MAP[PART[part]]
    vol = fatread.Fat(rd(flash)[pm["low_len"]:0xFE8000])
    ok(not vol.find("trx/menu.cfg") and bool(vol.find("trx/settings.ptr")), "T383: the flash drive holds the pointer and no menu")
    cfg = rd(os.path.join(stick, "MultiCore", "trx", "menu.cfg")).decode()
    lines = [x for x in cfg.splitlines() if x.startswith("core=")]
    names = [x.split("|")[0].rsplit("/", 1)[1] for x in lines]
    ok(names[:1] == ["commodore-121.cor"] and set(names[1:]) <= set(want) and len(names) == 1 + len(want), "menu.cfg: the old firmware first, then %d cores" % (len(names) - 1))
    bins = [n for n in os.listdir(d) if n.startswith("TRXBK") and n.endswith(".BIN")]
    ok(len(bins) == 1 and os.path.getsize(os.path.join(d, bins[0])) == 64 + pm["low_len"] + 0x18000 + 12, "the raw backup holds everything in front of the flash drive and the settings")
    cfw = os.path.join(d, bins[0][:-4] + ".CFW") if bins else ""
    errs, notes = K.check_file(cfw, None, None) if os.path.exists(cfw) else (["no .CFW"], [])
    ok(not errs, "the restore bundle passes the package check%s" % (" but %s" % errs if errs else ""))
    ok(any(("TRXPKG03" if part == "100T" else "TRXPKG02") in n for n in notes), "the restore bundle is a %s" % ("TRXPKG03" if part == "100T" else "TRXPKG02"))
    old = os.path.join(d, "commodore-121.cor")
    try:
        r = subprocess.run([sys.executable, os.path.join(TOOLS, "cor_pack.py"), "check", old], capture_output=True, text=True)
        ok(r.returncode == 0 and '"fpga":"xc7a%s"' % part.lower() in rd(old)[:2048].decode("latin-1"), "commodore-121.cor passes cor_pack.py and names the xc7a%s %s" % (part.lower(), r.stderr.strip()))
    except OSError as e:
        ok(False, "commodore-121.cor: %s" % e)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cmd", choices=("same", "low", "fw", "installed", "backup", "report", "tamper", "cores", "restored", "drive"))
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
    elif a.cmd == "cores":
        cores(a.a, a.b, a.c, a.part)
    elif a.cmd == "drive":                   # from the flash drive to the end
        lo = P.PART_MAP[PART[a.part]]["low_len"]
        ok(rd(a.a)[lo:] == rd(a.b)[lo:], "the flash drive and the settings (0x%06X-) are as they were" % lo)
    elif a.cmd == "restored":
        pm = P.PART_MAP[PART[a.part]]
        x, y = rd(a.a), rd(a.b)
        n = P.bit_length_from_header(x[:512])
        at, dlen = pm["bit_slot"], struct.unpack_from("<I", x, pm["bit_slot"] + 4)[0]
        ok(n > 0 and x[:n] == y[:n], "the old bitstream is back (%d bytes with its header)" % n)
        ok(x[at:at + 12 + dlen] == y[at:at + 12 + dlen], "the old application is back (%d bytes at 0x%06X)" % (dlen, at))
        ok(x[0xFE8000:] == y[0xFE8000:], "the settings are back")
        ok(y[pm["record_addr"]:at] == b"\xff" * (at - pm["record_addr"]), "no guard record is left: a restore writes none, and the record of the newer MultiCore would call the restored application foreign")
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
        else:
            struct.pack_into("<I", d, p + 168, P.IDCODE_50T)
            struct.pack_into("<I", d, p + P.MANIFEST_LEN3 - 4, P.crc32(bytes(d[p:p + P.MANIFEST_LEN3 - 4])))
        with open(a.b, "wb") as f:
            f.write(d)
        print("%s: %s" % (a.b, a.c))
    return fails


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
