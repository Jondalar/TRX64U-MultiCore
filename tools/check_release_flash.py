#!/usr/bin/env python3
"""The installer of a release writes the same flash as the tested .txu (2026-11-02, tester release t164-c83a83c2).

  tools/check_release_flash.py --txu <trx64host_update_*_50T.txu> --txu <..._100T.txu> [--reject <file.bit> ...] <installer.cfw|.ue2> [...]

The .txu is what the board test ran (host app U on the board, T152); the .cfw/.ue2 is what testers install from a stock
firmware. Release t164-c83a83c2 shipped a .cfw/.ue2 whose bitstream was another one than the .txu's (the host with the build-only
reference core instead of the host with the null core): the host menu had no picture on every tester's board while the .txu was fine. So:

  * the installer's bitstream blob of each FPGA (T53 D6: TRXPKG03 holds two, each with its IDCODE) is byte-equal to the host part of that FPGA's .txu; the installer holds the
    bitstreams of the given .txu and no other; every .txu carries the same app part, and the installer's app blob is that one;
  * --recovery: the bundle's hostrecovery.bin (T265 S10) is byte-equal to the .txu's app part; the installer's recovery program is the one inside that application
    (unpacked first when it is a packed one, T355);
  * no bitstream of the installer is a --reject file (a bitstream the installer must not carry);
  * probe, every run: the same comparison is made to fail on purpose - once with a --reject file (or one flipped byte when
    none is given) in place of each bitstream of the installer, once with one byte of the app flipped. A comparison that does not
    fail there proves nothing, and the run fails.

Exit 0 when every installer passes and every probe failed as it must, 1 otherwise.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hostpack  # noqa: E402
import trx_pkg as P  # noqa: E402
import txu_pack  # noqa: E402
from trx_pkg_check import find_manifest  # noqa: E402


def part_name(idcode):
    m = P.PART_MAP.get(idcode & P.IDCODE_MASK)
    if m is None:
        raise ValueError("a bitstream for the unknown part 0x%08X" % idcode)
    return m["name"]


def installer_blobs(path):
    """({part name: bitstream}, app) of a .cfw/.ue2, as trx_pkg_check reads them; the part is what the manifest names (TRXPKG02: the XC7A50T)."""
    d = open(path, "rb").read()
    off = 36 if d[:4] == P.PRE_FINGERPRINT else 0
    _load, length, _start = struct.unpack_from("<III", d, off)
    img = d[off + 12:off + 12 + length]
    m_off, v, why = find_manifest(img)
    if v is None:
        raise ValueError("manifest: %s" % why)
    bits = {}
    for b in ("bit", "bit2"):
        if v[b + "_len"]:
            bits[part_name(v[b + "_part"])] = img[m_off + v[b + "_off"]:m_off + v[b + "_off"] + v[b + "_len"]]
    app = img[m_off + v["app_off"]:m_off + v["app_off"] + v["app_len"]]
    return bits, app


def installer_recovery(path):
    """The recovery slot image blob of a .cfw/.ue2 (T265 D14), b"" when the installer carries none."""
    d = open(path, "rb").read()
    off = 36 if d[:4] == P.PRE_FINGERPRINT else 0
    _load, length, _start = struct.unpack_from("<III", d, off)
    img = d[off + 12:off + 12 + length]
    m_off, v, why = find_manifest(img)
    if v is None:
        raise ValueError("manifest: %s" % why)
    return img[m_off + v["rec_off"]:m_off + v["rec_off"] + v["rec_len"]] if v["rec_len"] else b""


def txu_parts(path):
    """(part name, host bitstream, app) of a .txu; the part is the one the bitstream's own IDCODE names."""
    blob = open(path, "rb").read()
    m = txu_pack.parse(blob)
    parts = {p["kind"]: blob[p["off"]:p["off"] + p["size"]] for p in m["parts"]}
    if txu_pack.KIND_HOST not in parts or txu_pack.KIND_APP not in parts:
        raise ValueError("the .txu does not carry both the host and the app")
    bit = parts[txu_pack.KIND_HOST]
    idc = P.bit_idcode(bit)
    if idc is None:
        raise ValueError("the host part of the .txu names no FPGA")
    return part_name(idc), bit, parts[txu_pack.KIND_APP]


def compare(bits, app, want_bits, want_app, rejects):
    """The list of reasons this installer content is not the tested flash; empty = equal. bits, want_bits: {part name: bitstream}."""
    why = []
    for part in sorted(set(bits) | set(want_bits)):
        if part not in bits:
            why.append("no bitstream for the %s, the .txu of that FPGA has one" % part)
        elif part not in want_bits:
            why.append("a bitstream for the %s, and no .txu of that FPGA was given" % part)
        elif bits[part] != want_bits[part]:
            why.append("%s bitstream (%d bytes) differs from the .txu host part (%d bytes)" % (part, len(bits[part]), len(want_bits[part])))
        for name, r in rejects:
            if bits.get(part) == r:
                why.append("%s bitstream is %s" % (part, name))
    if app != want_app:
        why.append("app (%d bytes) differs from the .txu app part (%d bytes)" % (len(app), len(want_app)))
    return why


def flip(b):
    return b[:len(b) // 2] + bytes([b[len(b) // 2] ^ 0xFF]) + b[len(b) // 2 + 1:]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--txu", action="append", required=True, help="one per FPGA the installer is for")
    ap.add_argument("--reject", action="append", default=[], help="a bitstream the installer must never carry")
    ap.add_argument("--recovery", default="", help="T265 S10: the bundle's hostrecovery.bin, which has to be the .txu's app part byte for byte")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    want_bits, want_app = {}, None
    for t in a.txu:
        part, bit, app = txu_parts(t)
        if part in want_bits:
            print("FAIL %s: a second .txu for the %s" % (t, part))
            return 1
        if want_app is not None and app != want_app:
            print("FAIL %s: its app part is not the one of %s" % (t, a.txu[0]))
            return 1
        want_bits[part], want_app = bit, app
    rejects = []
    for r in a.reject:
        d = open(r, "rb").read()
        if d in want_bits.values():
            print("FAIL --reject %s is a .txu's host part itself" % r)
            return 1
        rejects.append((os.path.basename(r), d))
    bad = 0
    if a.recovery:
        rec = open(a.recovery, "rb").read()
        ok = rec == want_app
        print("%s: %s" % (a.recovery, "PASS (byte-equal to the .txu app part)" if ok else "FAIL (%d bytes, the .txu app part is %d bytes and differs)" % (len(rec), len(want_app))))
        if ok and rec != flip(rec):
            print("  ctl| probe hostrecovery.bin with one byte flipped: fails as it must")
        bad += not ok
    for f in a.files:
        bits, app = installer_blobs(f)
        why = compare(bits, app, want_bits, want_app, rejects)
        print("%s: %s" % (f, "FAIL" if why else "PASS (bitstream of the %s and app byte-equal to the tested .txu)" % " and the ".join(sorted(bits))))
        for w in why:
            print("  FAIL %s" % w)
        bad += bool(why)
        if a.recovery:
            # T265 D14: the installer writes the recovery program and the guard's record; the program is the one the host application (= hostrecovery.bin) carries
            rec = installer_recovery(f)
            hostapp = open(a.recovery, "rb").read()
            if hostpack.is_packed(hostapp):      # T355: the host application lies packed in the flash, the recovery program is inside the unpacked one
                hostapp = hostpack.unpack(hostapp)
            if not rec:
                print("  FAIL the installer carries no recovery program: it writes no guard record (issue #196)")
                bad += 1
            elif rec not in hostapp:
                print("  FAIL the installer's recovery program is not the one the host application carries")
                bad += 1
            elif flip(rec) in hostapp:
                print("  FAIL probe recovery with one byte flipped: the comparison passed it")
                bad += 1
            else:
                print("  ctl| recovery program (%d bytes) is the one inside the host app; one byte flipped it is not: fails as it must" % len(rec))
        # probe: the comparison must fail on a wrong bitstream of each part and on a wrong app
        wrong = rejects[0][0] if rejects else "one byte flipped"
        probes = [("wrong %s bitstream (%s)" % (part, wrong), {**bits, part: rejects[0][1] if rejects else flip(b)}, app) for part, b in sorted(bits.items())]
        for what, pb, pa in probes + [("app with one byte flipped", bits, flip(app))]:
            if compare(pb, pa, want_bits, want_app, rejects):
                print("  ctl| probe %s: fails as it must" % what)
            else:
                print("  FAIL probe %s: the comparison passed it" % what)
                bad += 1
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
