#!/usr/bin/env python3
"""Host checker for a TRX64 Ultimate update package (.cfw or .ue2), T49 spec 3.4.

  tools/trx_pkg_check.py [--bitstream c64_basic.bit] [--bitstream2 other_part.bit] [--app ultimate.app] pkg.cfw [pkg.ue2 ...]

Checks: pre-header (.cfw: DE AD 15 41, family U64MK2, empty product), the record header,
the manifest (magic, length, CRC), the blobs at their places and, with --bitstream/--app,
byte-equal to those inputs; CRC-32 and CHK of both blobs against the manifest; the app's
sum/xrot as the boot ROM computes them; the AXSS walk of the bootrom; the app record the
boot ROM would accept. Exit 0 when every file passes, 1 otherwise.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trx_pkg as P  # noqa: E402


def find_manifest(img):
    """(offset, fields, why): the manifest is found by its magic, 4-aligned (the updater's code also
    holds the magic as a string; the manifest is the occurrence whose length field and CRC hold)."""
    why = "no %s or %s in the image" % (P.MAGIC.decode(), P.MAGIC3.decode())
    hits = sorted([i for m in (P.MAGIC, P.MAGIC3) for i in _all(img, m)])
    for p in hits:
        mlen = P.manifest_len(img[p:p + 8])
        if p % 4 == 0 and p + mlen <= len(img):
            try:
                return p, P.parse_manifest(img[p:p + mlen]), ""
            except ValueError as e:
                why = str(e)
    return -1, None, why


def _all(img, needle):
    p = img.find(needle)
    while p >= 0:
        yield p
        p = img.find(needle, p + 1)


def code_of(path):
    """The updater code of a package: the record's image in front of its manifest."""
    d = open(path, "rb").read()
    img = d[(36 if d[:4] == P.PRE_FINGERPRINT else 0) + 12:]
    m_off, v, why = find_manifest(img)
    if v is None:
        raise SystemExit("%s: %s" % (path, why))
    return img[:m_off]


def check_file(path, bit_in, app_in, code_ref=None, rec_in=None, bit2_in=None):
    errs = []
    notes = []
    d = open(path, "rb").read()
    off = 0
    if path.lower().endswith(".cfw") or d[:4] == P.PRE_FINGERPRINT:
        if d[:4] != P.PRE_FINGERPRINT:
            errs.append("pre-header: fingerprint %s, expected DE AD 15 41" % d[:4].hex())
        else:
            fam = d[4:20]
            prod = d[20:36]
            if fam != b"U64MK2" + b"\0" * 10:
                errs.append("pre-header: family %r, expected U64MK2" % fam.rstrip(b"\0"))
            if prod != b"\0" * 16:
                errs.append("pre-header: product %r, expected empty" % prod.rstrip(b"\0"))
            notes.append("pre-header U64MK2, no product")
        off = 36
    elif path.lower().endswith(".ue2") and d[:4] == P.PRE_FINGERPRINT:
        errs.append(".ue2 must not carry the pre-header")
    if len(d) < off + 12:
        return ["file too short"], notes
    load, length, start = struct.unpack_from("<III", d, off)
    if load != P.RECORD_LOAD:
        errs.append("record: load 0x%08X, expected 0x%08X" % (load, P.RECORD_LOAD))
    if not (load <= start < load + length):
        errs.append("record: start 0x%08X outside the image" % start)
    if length & 3:
        errs.append("record: length not a multiple of 4")
    if off + 12 + length != len(d):
        errs.append("record: header says %d bytes of data, file has %d" % (length, len(d) - off - 12))
    if length > P.PKG_MAX:
        errs.append("record: %d bytes exceeds softboot's STAGE_LIMIT 0x%X" % (length, P.PKG_MAX))
    notes.append("record load %08X length %d start %08X" % (load, length, start))
    img = d[off + 12:]

    m_off, v, why = find_manifest(img)
    if v is None:
        errs.append("manifest: %s" % why)
        return errs, notes
    restore = bool(v["flags"] & P.FLAG_RESTORE)
    v3 = v["version"] == 3
    mlen = v["mlen"]
    notes.append("manifest TRXPKG0%d ok (CRC), id %s, flags %d%s" % (v["version"], v["id"], v["flags"], " (restore bundle)" if restore else ""))
    raw = bool(v["flags"] & P.FLAG_RAWBIT)
    if raw and not restore:
        errs.append("raw bitstream flag without the restore flag")
    if v["flags"] & ~(P.FLAG_RESTORE | P.FLAG_RAWBIT | (P.FLAG_TESTMENU if v3 else 0)):
        errs.append("manifest flags 0x%X: M1 packages write bitstream and app only" % v["flags"])
    if v3 and v["flags"] & (P.FLAG_RESTORE | P.FLAG_RAWBIT):
        errs.append("a TRXPKG03 is no restore bundle")
    if v["flags"] & P.FLAG_TESTMENU and not v3:
        errs.append("the test menu flag in a TRXPKG02")
    if v3 and not v["flags"] & P.FLAG_TESTMENU and (v["bit_part"] == P.IDCODE_100T or (v["bit2_len"] and v["bit2_part"] == P.IDCODE_100T)):
        errs.append("an XC7A100T bitstream without the test menu flag: Test install and Install are the only way onto that board (T53 8.3)")
    if v3 and v["bit_part"] not in P.PART_MAP:
        errs.append("first bitstream: part 0x%08X is not known" % v["bit_part"])
    if v3 and v["bit2_len"] and (v["bit2_part"] not in P.PART_MAP or v["bit2_part"] == v["bit_part"]):
        errs.append("second bitstream: part 0x%08X must be a known part other than the first" % v["bit2_part"])
    if len(d) - off - 12 + P.RECORD_LOAD > P.IMAGE_LIMIT:
        errs.append("record: %d bytes would reach the updater's data area at 0x%08X" % (len(d) - off - 12, P.IMAGE_LIMIT))

    # blob places: explicit offsets from the manifest, [manifest][bitstream][app][config][recovery], nothing after
    for what, off, ln in (("bitstream", v["bit_off"], v["bit_len"]), ("app", v["app_off"], v["app_len"]),
                          ("config", v["cfg_off"], v["cfg_len"]), ("recovery", v["rec_off"], v["rec_len"]),
                          ("second bitstream", v["bit2_off"], v["bit2_len"])):
        if ln == 0 and what in ("config", "recovery", "second bitstream"):
            continue
        if off & 3 or off < mlen or m_off + off + ln > len(img):
            errs.append("%s blob: offset %d length %d does not fit the image" % (what, off, ln))
            return errs, notes
    if v3:
        want = P.layout3(v["bit_len"], v["app_len"], v["cfg_len"], v["rec_len"], v["bit2_len"])
        got = (v["bit_off"], v["app_off"], v["cfg_off"], v["rec_off"], v["bit2_off"], m_off + want[5])
        want = want[:5] + (len(img),)
    else:
        want = P.layout(v["bit_len"], v["app_len"], v["cfg_len"], v["rec_len"])
        got = (v["bit_off"], v["app_off"], v["cfg_off"], v["rec_off"], m_off + want[4])
        want = want[:4] + (len(img),)
    if got != want:
        errs.append("blob layout is not manifest, bitstream, app, config, recovery%s with the image ending behind them" % (", second bitstream" if v3 else ""))
    rec = img[m_off + v["rec_off"]:m_off + v["rec_off"] + v["rec_len"]] if v["rec_len"] else b""
    bit = img[m_off + v["bit_off"]:m_off + v["bit_off"] + v["bit_len"]]
    app = img[m_off + v["app_off"]:m_off + v["app_off"] + v["app_len"]]
    cfg = img[m_off + v["cfg_off"]:m_off + v["cfg_off"] + v["cfg_len"]] if v["cfg_len"] else b""
    bit2 = img[m_off + v["bit2_off"]:m_off + v["bit2_off"] + v["bit2_len"]] if v["bit2_len"] else b""
    if P.bit_length_from_header(bit) != len(bit):
        errs.append("bitstream blob: .bit header length differs from the manifest")
    if bit2 and P.bit_length_from_header(bit2) != len(bit2):
        errs.append("second bitstream blob: .bit header length differs from the manifest")
    for what, b, part in (("bitstream", bit, v["bit_part"] if v3 else None), ("second bitstream", bit2, v["bit2_part"])):
        if b and part is not None and P.bit_idcode(b) != part:
            errs.append("%s: its IDCODE is %s, the manifest says 0x%08X" % (what, "missing" if P.bit_idcode(b) is None else "0x%08X" % P.bit_idcode(b), part))
        elif b and part is None and P.bit_idcode(b) not in (None, P.IDCODE_50T):
            errs.append("%s: a TRXPKG02 holds a bitstream for the XC7A50T, its IDCODE is 0x%08X" % (what, P.bit_idcode(b)))
    if restore and v["cfg_len"] not in (0, P.CFG_LEN):
        errs.append("config blob: %d bytes, expected %d" % (v["cfg_len"], P.CFG_LEN))
    if not restore and v["cfg_len"]:
        errs.append("config pages in a package that is not a restore bundle")
    notes.append("blobs: manifest @%d, bitstream %d bytes%s, app %d bytes, config %d bytes; fixed part %d bytes" %
                 (m_off, len(bit), (" (%s)" % P.PART_MAP[v["bit_part"]]["name"]) if v3 and v["bit_part"] in P.PART_MAP else "", len(app), len(cfg), m_off))
    if bit2:
        notes.append("second bitstream %d bytes (%s)" % (len(bit2), P.PART_MAP.get(v["bit2_part"], {"name": "?"})["name"]))
    if rec:
        # T265 D14: the installer writes this image into the recovery slot and the guard's record for the app blob behind the bitstream
        if restore:
            errs.append("recovery blob in a restore bundle")
        try:
            P.check_recovery_image(rec)
        except ValueError as e:
            errs.append("recovery blob: %s" % e)
        for what, b, part in (("bitstream", bit, v["bit_part"]), ("second bitstream", bit2, v["bit2_part"])):
            ra = P.PART_MAP.get(part, P.PART_MAP[P.IDCODE_50T])["rec_addr"]
            if b and len(b) > ra:
                errs.append("%s %d bytes runs into the recovery slot at 0x%X" % (what, len(b), ra))
        if rec_in is not None and rec != rec_in:
            errs.append("recovery blob differs from --recovery")
        elif rec_in is not None:
            notes.append("recovery byte-equal to the input")
        if P.crc32(rec) != v["rec_crc"] or P.chk(rec) != v["rec_chk"]:
            errs.append("recovery blob: CRC-32 or CHK differs from the manifest")
        notes.append("recovery %d bytes; guard record would be %s" % (len(rec), P.guard_record(v["app_len"], v["app_crc"]).hex()))
    elif rec_in is not None:
        errs.append("--recovery given but the package carries no recovery blob")
    if code_ref is not None and img[:m_off] != code_ref:
        errs.append("the updater code in front of the manifest differs from the reference package's")
    elif code_ref is not None:
        notes.append("updater code byte-equal to the reference package's")

    if bit_in is not None and bit != bit_in:
        errs.append("bitstream blob differs from --bitstream")
    elif bit_in is not None:
        notes.append("bitstream byte-equal to the input")
    if bit2_in is not None and bit2 != bit2_in:
        errs.append("second bitstream blob differs from --bitstream2")
    elif bit2_in is not None:
        notes.append("second bitstream byte-equal to the input")
    if app_in is not None and app != app_in:
        errs.append("app blob differs from --app")
    elif app_in is not None:
        notes.append("app byte-equal to the input")

    def cmp(what, got, want):
        if got != want:
            errs.append("%s: computed %08X, manifest %08X" % (what, got, want))
        return got == want

    ok = cmp("bitstream CRC-32", P.crc32(bit), v["bit_crc"])
    ok &= cmp("bitstream CHK", P.chk(bit), v["bit_chk"])
    if bit2:
        ok &= cmp("second bitstream CRC-32", P.crc32(bit2), v["bit2_crc"])
        ok &= cmp("second bitstream CHK", P.chk(bit2), v["bit2_chk"])
    ok &= cmp("app CRC-32", P.crc32(app), v["app_crc"])
    ok &= cmp("app CHK", P.chk(app), v["app_chk"])
    s, x = P.sum_xrot(app)
    ok &= cmp("app sum", s, v["app_sum"])
    ok &= cmp("app xrot", x, v["app_xrot"])
    if cfg:
        ok &= cmp("config CRC-32", P.crc32(cfg), v["cfg_crc"])
        ok &= cmp("config CHK", P.chk(cfg), v["cfg_chk"])
    pm1 = P.PART_MAP.get(v["bit_part"], P.PART_MAP[P.IDCODE_50T])
    ax = P.axss(bit)
    if ax is None and not restore:
        errs.append("bitstream: no AXSS found by the bootrom's walk")
    else:
        ok &= cmp("bitstream AXSS", ax or 0, v["bit_axss"])
    pm2 = P.PART_MAP.get(v["bit2_part"])
    if bit2 and pm2:
        ax2 = P.axss(bit2)
        if ax2 is None:
            errs.append("second bitstream: no AXSS found by the bootrom's walk")
        else:
            ok &= cmp("second bitstream AXSS", ax2, v["bit2_axss"])
    try:
        P.check_app_record(app, min(pm["app_slot"] for pm in (pm1, pm2) if pm) - 12)
    except ValueError as e:
        errs.append("app record: %s" % e)
    if raw and bit[:P.RAW_HDR] != P.raw_header(len(bit) - P.RAW_HDR):
        errs.append("raw bitstream blob does not start with its synthesized header")
    for what, b, pm in (("bitstream", bit, pm1), ("second bitstream", bit2, pm2)):
        if b and pm and len(b) - (P.RAW_HDR if raw else 0) > pm["bit_max"]:
            errs.append("%s %d bytes exceeds the slot 0x%X" % (what, len(b), pm["bit_max"]))
    if ok:
        notes.append("CRC-32, CHK, sum %08X, xrot %08X, AXSS %08X all match the manifest" % (s, x, ax or 0))
    return errs, notes


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--bitstream")
    ap.add_argument("--bitstream2", help="the second bitstream of a TRXPKG03")
    ap.add_argument("--app")
    ap.add_argument("--recovery", help="the recovery slot image the package must carry (T265 D14)")
    ap.add_argument("--code-of", help="package whose updater code (the bytes in front of the manifest) this one must repeat")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    bit_in = open(a.bitstream, "rb").read() if a.bitstream else None
    app_in = open(a.app, "rb").read() if a.app else None
    rec_in = open(a.recovery, "rb").read() if a.recovery else None
    bit2_in = open(a.bitstream2, "rb").read() if a.bitstream2 else None
    code_ref = None
    if a.code_of:
        code_ref = code_of(a.code_of)
    bad = 0
    for f in a.files:
        errs, notes = check_file(f, bit_in, app_in, code_ref, rec_in, bit2_in)
        print("%s: %s" % (f, "FAIL" if errs else "PASS"))
        for n in notes:
            print("  ok   %s" % n)
        for e in errs:
            print("  FAIL %s" % e)
        bad += bool(errs)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
