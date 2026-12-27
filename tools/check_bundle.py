#!/usr/bin/env python3
"""The content check of a MultiCore installer bundle before hand-over (T172 S5).

  tools/check_bundle.py DIR [DIR...]      DIR holds the package files: manifest.json, c64_basic.bit, c64_basic_100t.bit, hostapp.app, recovery_slot.app, registry.u2a, netdrives.u2a,
                                          trx64host_update_<sha8>_50T.txu and _100T.txu and trx64host_update_<sha8>_<date>.cfw/.ue2, of a release build (tag,
                                          manifest version x.y.z) trx64host_update_<x.y.z>_50T.txu/_100T.txu and <x.y.z>.cfw/.ue2 (several DIRs are one set,
                                          ci/update.sh passes the downloaded inputs and the freshly built update files)
  tools/check_bundle.py cors DIR [DIR...] only the .cor check (ci/package.sh, before the manifest is written)
  tools/check_bundle.py selftest          a good fixture passes, every fault below turns it red

What it asserts, from the files and not from their names:
  - manifest.json: the SHA-256 and size of each of the four inputs it lists; commit, branch and version are present
  - the host bitstream (c64_basic.bit, the one full bitstream of the host, T284): a design with a name, part XC7A50T and a host key (AXSS),
    and that key is the one the manifest names (layers.host.host_key); the same for c64_basic_100t.bit (XC7A100T, layers.host100.host_key, T53 D6)
  - every .cor beside them: its FPGA is the one its name says (<id>_100T.cor the XC7A100T, <id>.cor the XC7A50T)
  - the .txu: parses and verifies (txu_pack), host part == c64_basic.bit, app part == hostapp.app, host key == AXSS of c64_basic.bit,
    version field == the bundle version of manifest.json (T221 D17), commit == the manifest's trx64_commit, and its member is registry.u2a byte for byte
    (T239.4.2 D9: the host writes it to /Flash/trx; a .txu without it leaves the registry client off the board)
  - the .cfw and the .ue2 (both must exist): tools/trx_pkg_check.py with the bitstream and app (byte-equal, CRC, CHK, AXSS, app record), the
    manifest id of the package names the same <sha8> as the manifest.json; a release build's id is its version
  - the names (Alex 2026-11-18, translated: "with a tag it becomes the tag name, everywhere"): a release build's three update files are named
    after its version alone (ci/lib.sh file_id); any other build's .txu carries the commit
  - the host app: the versions it carries are the manifest.json ones: TRXVSTAMP = parts.host_menu, TRXHSTAMP = parts.host_gateware, TRXBSTAMP = version, every field
Exit 0 when everything holds, 1 with one line per fault.
"""
import glob
import hashlib
import json
import os
import re
import struct
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import trx_pkg as P            # noqa: E402
import trx_pkg_check as K      # noqa: E402
import txu_pack as X           # noqa: E402
import stamp_version as S      # noqa: E402
import hostpack as HP          # noqa: E402

INPUTS = ("c64_basic.bit", "c64_basic_100t.bit", "hostapp.app", "recovery_slot.app", "registry.u2a", "netdrives.u2a")


def bit_header(bit):
    """(design, part) strings of a .bit's header fields a and b, '' when it has none."""
    if P.bit_length_from_header(bit) != len(bit):
        return "", ""
    p, out = 13, []
    for key in b"ab":
        n = (bit[p + 1] << 8) | bit[p + 2]
        out.append(bit[p + 3:p + 3 + n].split(b"\0")[0].decode("ascii", "replace"))
        p += 3 + n
    return out[0], out[1]


def find(dirs, pattern):
    hits = []
    for d in dirs:
        hits += glob.glob(os.path.join(d, pattern))
    return sorted(set(hits))


def cor_faults(dirs):
    """A .cor is for one FPGA and its name says which: <id>_100T.cor the XC7A100T, <id>.cor the XC7A50T (T53 D6)."""
    import cor_pack as C
    out = []
    for f in find(dirs, "*.cor"):
        n = os.path.basename(f)
        want = "xc7a100t" if n.endswith("_100T.cor") else "xc7a50t"
        try:
            m, _ = C.parse(open(f, "rb").read())
        except C.CorError as e:
            out.append("%s: %s" % (n, e))
            continue
        if m.get("fpga") != want:
            out.append("%s: the name says the %s, the core is for the %s" % (n, want.upper(), str(m.get("fpga")).upper()))
    return out


def check(dirs):
    errs = []

    def err(m):
        errs.append(m)

    mfs = find(dirs, "manifest.json")
    if len(mfs) != 1:
        return ["manifest.json: %d found, expected 1" % len(mfs)]
    man = json.load(open(mfs[0]))
    for k in ("trx64_commit", "branch", "version"):
        if not man.get(k):
            err("manifest.json has no %s" % k)
    if errs:
        return errs
    sha8 = man["trx64_commit"][:8]
    # a release build (tag v*, T221: the manifest version is a plain x.y.z) names its update files after that version (ci/lib.sh file_id)
    release = re.match(r"^\d+\.\d+\.\d+$", man["version"]) is not None
    fid = man["version"] if release else sha8
    data = {}
    for n in INPUTS:
        f = find(dirs, n)
        if len(f) != 1:
            err("%s: %d found, expected 1" % (n, len(f)))
            continue
        data[n] = open(f[0], "rb").read()
        ent = man.get("files", {}).get(n)
        if ent is None:
            err("manifest.json lists no %s" % n)
        elif ent["sha256"] != hashlib.sha256(data[n]).hexdigest() or ent["size"] != len(data[n]):
            err("%s differs from manifest.json (sha256/size)" % n)
    if errs:
        return errs
    bit, app, rec = data["c64_basic.bit"], data["hostapp.app"], data["recovery_slot.app"]
    # T265 D14: the recovery program the installer writes is the one the host application carries and writes itself (guard_provision compares them byte for byte)
    # T355: the application in the package is the packed image the boot ROM starts; it must be whole, and what lies inside the application is looked at unpacked
    appu = app
    try:
        if not HP.is_packed(app):
            err("hostapp.app is not a packed host application (T355: the image the boot ROM starts holds the stub and the packed application)")
        else:
            HP.check_image(app)
            appu = HP.unpack(app)
    except HP.PackError as e:
        err("hostapp.app: %s" % e)
    if rec not in appu:
        err("recovery_slot.app is not the image hostapp.app carries: the installer and the host would disagree about the recovery slot")

    # the host: a design with a name, the XC7A50T, a host key
    dn, dp = bit_header(bit)
    if not dn:
        err("c64_basic.bit has no design name in its header")
    if not dp.startswith("7a50t"):
        err("c64_basic.bit part '%s' is not the XC7A50T" % dp)
    ax = P.axss(bit)
    if ax is None:
        err("c64_basic.bit carries no host key (AXSS)")
    hk = (man.get("layers", {}).get("host", {}) or {}).get("host_key", "")
    if ax is not None and hk and not hk.lower().startswith("%08x" % ax):
        err("host key %08x is not the manifest's layers.host.host_key %s" % (ax, hk))

    # T53 D6: the same host for the XC7A100T
    bit100 = data["c64_basic_100t.bit"]
    dn1, dp1 = bit_header(bit100)
    if not dn1 or not dp1.startswith("7a100t"):
        err("c64_basic_100t.bit: design '%s', part '%s', not the XC7A100T" % (dn1, dp1))
    ax100 = P.axss(bit100)
    if ax100 is None:
        err("c64_basic_100t.bit carries no host key (AXSS)")
    hk100 = (man.get("layers", {}).get("host100", {}) or {}).get("host_key", "")
    if not hk100:
        err("manifest.json has no layers.host100.host_key (the host for the XC7A100T, T53 D6)")
    elif ax100 is not None and not hk100.lower().startswith("%08x" % ax100):
        err("host key %08x of c64_basic_100t.bit is not the manifest's layers.host100.host_key %s" % (ax100, hk100))
    errs.extend(cor_faults(dirs))

    # the app's version
    vers = []
    try:
        vers = S.read(app)
    except Exception as e:     # noqa: BLE001
        err("hostapp.app: %s" % e)
    if not vers:
        err("hostapp.app carries no TRXVSTAMP version field")
    parts = man.get("parts") or {}
    for k in ("host_gateware", "host_menu", "core_app"):
        if not parts.get(k):
            err("manifest.json parts has no %s (T221 D6)" % k)
    for v in vers:
        if v != parts.get("host_menu"):
            err("hostapp.app shows version '%s', the host menu of the package is '%s'" % (v, parts.get("host_menu")))
    # T221: the host gateware version of the "host" chip and the bundle version ride in the same image
    for mark, want, what in ((b"TRXHSTAMP:", parts.get("host_gateware"), "host gateware"), (b"TRXBSTAMP:", man["version"], "bundle")):
        got = S.read(app, mark)
        if not got or any(v != want for v in got):
            err("hostapp.app shows %s version %s, the package says %s" % (what, got, want))

    # the .txu
    txus = find(dirs, "trx64host_update_*.txu")
    if len(txus) != 2:
        err(".txu: %d found, expected 2 (one per FPGA)" % len(txus))
    for t in txus:
        # T53 D6: _50T and _100T; the name and the part inside must agree
        big = os.path.basename(t).endswith("_100T.txu")
        tag, tbit, tax, tbn = ("100T", bit100, ax100, "c64_basic_100t.bit") if big else ("50T", bit, ax, "c64_basic.bit")
        blob = open(t, "rb").read()
        try:
            m = X.parse(blob)
            X.verify(blob, m)
        except X.TxuError as e:
            err("%s: %s" % (os.path.basename(t), e))
            continue
        if release and os.path.basename(t) != "trx64host_update_%s_%s.txu" % (fid, tag):
            err("%s: a release names it trx64host_update_%s_%s.txu" % (os.path.basename(t), fid, tag))
        elif not os.path.basename(t).endswith("_%s.txu" % tag):
            err("%s: the file name does not say 50T or 100T" % os.path.basename(t))
        elif m["part"] != tag.lower():
            err("%s: it is for the %s" % (os.path.basename(t), m["part"]))
        elif not release and sha8 not in os.path.basename(t):
            err("%s: the file name does not carry the commit %s" % (os.path.basename(t), sha8))
        parts = {q["kind"]: blob[q["off"]:q["off"] + q["size"]] for q in m["parts"]}
        if parts.get(X.KIND_HOST) != tbit:
            err(".txu: host part is not %s" % tbn)
        if parts.get(X.KIND_APP) != app:
            err(".txu: app part is not hostapp.app")
        if tax is not None and m["host_key"] != tax:
            err(".txu: host key %08x, %s %08x" % (m["host_key"], tbn, tax))
        want = man["version"]                      # T221 D17: the .txu carries the bundle version
        if m["version"] != want:
            err(".txu: version '%s', expected '%s'" % (m["version"], want))
        if not man["trx64_commit"].startswith(m["commit"]):
            err(".txu: commit '%s' is not the package's %s" % (m["commit"], man["trx64_commit"]))
        mem = X.member_of(blob, m)                 # T239.4.2 D9
        if mem is None:
            err(".txu: carries no member: the host would not get registry.u2a")
        elif mem != ("registry.u2a", data["registry.u2a"]):
            err(".txu: its member %s differs from the package's registry.u2a" % mem[0])
        mem2 = X.member_of(blob, m, "member2")     # T352 D1
        if mem2 is None:
            err(".txu: carries no second member: the host would not get netdrives.u2a")
        elif mem2 != ("netdrives.u2a", data["netdrives.u2a"]):
            err(".txu: its second member %s differs from the package's netdrives.u2a" % mem2[0])

    # the .cfw and the .ue2
    for ext in ("cfw", "ue2"):
        fs = find(dirs, "trx64host_update_*.%s" % ext)
        if len(fs) != 1:
            err(".%s: %d found, expected 1" % (ext, len(fs)))
        for f in fs:
            if release and os.path.basename(f) != "trx64host_update_%s.%s" % (fid, ext):
                err("%s: a release names it trx64host_update_%s.%s" % (os.path.basename(f), fid, ext))
            e, _notes = K.check_file(f, bit, app, None, rec, bit100)
            for x in e:
                err("%s: %s" % (os.path.basename(f), x))
            if not e:
                d = open(f, "rb").read()
                img = d[(36 if d[:4] == P.PRE_FINGERPRINT else 0) + 12:]
                _off, v, _why = K.find_manifest(img)
                if release and v["id"] != fid:
                    err("%s: manifest id '%s', a release's is its version %s" % (os.path.basename(f), v["id"], fid))
                elif not release and not v["id"].endswith("-" + sha8):
                    err("%s: manifest id '%s' does not end in -%s" % (os.path.basename(f), v["id"], sha8))
    return errs


# ---- selftest: a bundle on fixtures, then one fault at a time ----------------------------------

def _fixture(root, branch="t172", sha="0123456789abcdef0123456789abcdef01234567", ver=None):
    import test_cor_pack as TC
    sha8 = sha[:8]
    ver = ver or "0.2.0-dev+%s" % sha8
    bit = TC.full_bit(frames=3000)
    bit100 = TC.full_bit(idcode=0x03631093, frames=3100)          # T53 D6: the host for the XC7A100T
    app = struct.pack("<III", 0x30000, 70000, 0x30000) + (b"TRXVSTAMP:" + b"\0" * 54 + b"TRXHSTAMP:" + b"\0" * 54 + b"TRXBSTAMP:" + b"\0" * 54).ljust(70000, b"\x5a")
    app, _ = S.stamp(app, ver)
    app, _ = S.stamp(app, ver, b"TRXHSTAMP:")
    app, _ = S.stamp(app, ver, b"TRXBSTAMP:")
    body = struct.pack("<III", 0x01800000, 4000, 0x01800000) + bytes((i * 3) & 0xFF for i in range(4000))
    recovery = body + struct.pack("<I", P.crc32(body))
    app = app[:30000] + recovery + app[30000 + len(recovery):]        # the host application carries its recovery image as a blob
    app = HP.pack(app, HP.test_stub())                                  # T355: what the package holds is the packed image
    os.makedirs(root, exist_ok=True)
    reg = b"U2AP" + bytes((i * 5) & 0xFF for i in range(3001))          # registry.u2a (T239.4.2 D9): the .txu carries it as its member
    ndl = b"U2AP" + bytes((i * 11) & 0xFF for i in range(2501))         # netdrives.u2a (T352 D1): the .txu's second member
    files = {"c64_basic.bit": bit, "c64_basic_100t.bit": bit100, "hostapp.app": app, "recovery_slot.app": recovery, "registry.u2a": reg, "netdrives.u2a": ndl}
    for n, b in files.items():
        open(os.path.join(root, n), "wb").write(b)
    man = {"trx64_commit": sha, "branch": branch, "version": ver, "parts": {"host_gateware": ver, "host_menu": ver, "core_app": ver, "cores": {}},
           "layers": {"host": {"host_key": "%08x" % P.axss(bit) + "00000000"}, "host100": {"host_key": "%08x" % P.axss(bit100) + "00000000"}},
           "files": {n: {"sha256": hashlib.sha256(b).hexdigest(), "size": len(b)} for n, b in files.items()}}
    json.dump(man, open(os.path.join(root, "manifest.json"), "w"))
    release = re.match(r"^\d+\.\d+\.\d+$", ver) is not None      # a tag build: its files and the id carry the version (ci/lib.sh file_id)
    stem = "trx64host_update_%s" % (ver if release else sha8)
    for tag, b in (("50T", bit), ("100T", bit100)):
        open(os.path.join(root, "%s_%s.txu" % (stem, tag)), "wb").write(X.pack(b, app, ver, sha[:15], member=("registry.u2a", reg), member2=("netdrives.u2a", ndl)))
    code = bytes(range(256)) * 4
    blobs = P.build_blobs(bit, app, ver if release else "%s-%s" % (branch, sha8), sha[:15], sha[:15], rec=recovery, bit2=bit100)
    img = code + blobs
    rec = struct.pack("<III", P.RECORD_LOAD, len(img), P.RECORD_LOAD) + img
    if not release:
        stem += "_20261107"
    open(os.path.join(root, stem + ".cfw"), "wb").write(
        P.PRE_FINGERPRINT + b"U64MK2".ljust(16, b"\0") + b"\0" * 16 + rec)
    open(os.path.join(root, stem + ".ue2"), "wb").write(rec)
    return sha8, files


def selftest():
    import shutil
    import test_cor_pack as TC
    fails = []
    W = tempfile.mkdtemp()
    try:
        good = os.path.join(W, "good")
        sha8, files = _fixture(good)
        e = check([good])
        if e:
            fails += ["the good fixture is refused: %s" % e]
        else:
            print("good bundle: PASS (txu and its members registry.u2a and netdrives.u2a, cfw, ue2, versions, host key, design)")
        rel = os.path.join(W, "release")
        _fixture(rel, branch="v0.2.0", ver="0.2.0")
        e = check([rel])
        if e:
            fails += ["the good release fixture (a tag build, its files named 0.2.0) is refused: %s" % e]
        else:
            print("good release bundle: PASS (files and id named after the version 0.2.0)")
        d = os.path.join(W, "release_commit_name")      # a release whose .txu still carries the commit
        shutil.copytree(rel, d)
        os.rename(os.path.join(d, "trx64host_update_0.2.0_50T.txu"), os.path.join(d, "trx64host_update_%s_50T.txu" % sha8))
        e = check([d])
        if not any("a release names it trx64host_update_0.2.0_50T.txu" in x for x in e):
            fails.append("release_commit_name: expected the name fault, got %s" % e)
        else:
            print("control %-22s FAIL as it must: %s" % ("release_commit_name", [x for x in e if "a release names it" in x][0]))

        def mutant(name, edit, want):
            d = os.path.join(W, name)
            shutil.copytree(good, d)
            edit(d)
            e = check([d])
            if not any(want in x for x in e):
                fails.append("%s: expected a fault containing '%s', got %s" % (name, want, e))
            else:
                print("control %-22s FAIL as it must: %s" % (name, [x for x in e if want in x][0]))

        def rw(d, n, f):
            p = os.path.join(d, n)
            b = open(p, "rb").read()
            open(p, "wb").write(f(b))

        def update_manifest(d, f):
            p = os.path.join(d, "manifest.json")
            m = json.load(open(p))
            f(m)
            json.dump(m, open(p, "w"))

        def cfw_other_bitstream(d):   # a package whose .cfw carries a different bitstream (not c64_basic.bit), well formed otherwise
            n = glob.glob(os.path.join(d, "*.cfw"))[0]
            u = glob.glob(os.path.join(d, "*.ue2"))[0]
            app = open(os.path.join(d, "hostapp.app"), "rb").read()
            bit = TC.full_bit(frames=3300)
            img = bytes(range(256)) * 4 + P.build_blobs(bit, app, "t172-" + sha8, "x", "x", rec=open(os.path.join(d, "recovery_slot.app"), "rb").read())
            rec = struct.pack("<III", P.RECORD_LOAD, len(img), P.RECORD_LOAD) + img
            open(n, "wb").write(P.PRE_FINGERPRINT + b"U64MK2".ljust(16, b"\0") + b"\0" * 16 + rec)
            open(u, "wb").write(rec)

        def txu_other_app(d):
            n = glob.glob(os.path.join(d, "*_50T.txu"))[0]
            bit = open(os.path.join(d, "c64_basic.bit"), "rb").read()
            app = open(os.path.join(d, "hostapp.app"), "rb").read()
            app2, _ = S.stamp(app, "other@deadbeef")
            open(n, "wb").write(X.pack(bit, app2, "t172-" + sha8, "0123456789abcde"))

        def txu_other_bit(d):
            n = glob.glob(os.path.join(d, "*_50T.txu"))[0]
            app = open(os.path.join(d, "hostapp.app"), "rb").read()
            open(n, "wb").write(X.pack(TC.full_bit(frames=3300), app, "t172-" + sha8, "0123456789abcde"))

        def txu_member(d, member):   # the package's .txu packed again with another member, or none (T239.4.2 D9: check_bundle is red without it)
            n = glob.glob(os.path.join(d, "*_50T.txu"))[0]
            b = open(n, "rb").read()
            m = X.parse(b)
            parts = {q["kind"]: b[q["off"]:q["off"] + q["size"]] for q in m["parts"]}
            open(n, "wb").write(X.pack(parts[X.KIND_HOST], parts[X.KIND_APP], m["version"], m["commit"], member=member))

        mutant("cfw_wrong_bitstream", cfw_other_bitstream, "differs from --bitstream")
        def cfw_no_recovery(d):   # an installer that writes no recovery program and no record: the gap of issue #196
            n = glob.glob(os.path.join(d, "*.cfw"))[0]
            u = glob.glob(os.path.join(d, "*.ue2"))[0]
            bit = open(os.path.join(d, "c64_basic.bit"), "rb").read()
            app = open(os.path.join(d, "hostapp.app"), "rb").read()
            img = bytes(range(256)) * 4 + P.build_blobs(bit, app, "t172-" + sha8, "x", "x", bit2=open(os.path.join(d, "c64_basic_100t.bit"), "rb").read())
            rec = struct.pack("<III", P.RECORD_LOAD, len(img), P.RECORD_LOAD) + img
            open(n, "wb").write(P.PRE_FINGERPRINT + b"U64MK2".ljust(16, b"\0") + b"\0" * 16 + rec)
            open(u, "wb").write(rec)

        mutant("cfw_no_recovery", cfw_no_recovery, "carries no recovery blob")
        def recovery_other(d):
            rw(d, "recovery_slot.app", lambda b: b[:-5] + b"\x01\x02\x03\x04\x05")
            b = open(os.path.join(d, "recovery_slot.app"), "rb").read()
            update_manifest(d, lambda m: m["files"].update({"recovery_slot.app": {"sha256": hashlib.sha256(b).hexdigest(), "size": len(b)}}))

        mutant("recovery_not_in_app", recovery_other, "is not the image hostapp.app carries")
        mutant("txu_wrong_app", txu_other_app, ".txu: app part is not hostapp.app")
        mutant("txu_wrong_bitstream", txu_other_bit, ".txu: host part is not c64_basic.bit")
        def txu_swapped(d):          # the two .txu under each other's name
            a, b = glob.glob(os.path.join(d, "*_50T.txu"))[0], glob.glob(os.path.join(d, "*_100T.txu"))[0]
            os.rename(a, a + ".x"); os.rename(b, a); os.rename(a + ".x", b)

        mutant("txu_swapped", txu_swapped, "it is for the 100t")
        mutant("txu_no_member", lambda d: txu_member(d, None), ".txu: carries no member")
        def old_version(d):   # the cache hit of 2026-11-01: an app image stamped by an earlier commit, listed in the manifest as it is
            rw(d, "hostapp.app", lambda b: S.stamp(b, "old@1234abcd")[0])
            b = open(os.path.join(d, "hostapp.app"), "rb").read()
            update_manifest(d, lambda m: m["files"].update({"hostapp.app": {"sha256": hashlib.sha256(b).hexdigest(), "size": len(b)}}))

        mutant("app_old_version", old_version, "hostapp.app shows version")
        def set_app(d, fn):
            rw(d, "hostapp.app", fn)
            b = open(os.path.join(d, "hostapp.app"), "rb").read()
            update_manifest(d, lambda m: m["files"].update({"hostapp.app": {"sha256": hashlib.sha256(b).hexdigest(), "size": len(b)}}))

        mutant("app_not_packed", lambda d: set_app(d, HP.unpack), "is not a packed host application")     # T355: the image the boot ROM starts holds the stub
        def damaged(b):
            dd = HP.parse_desc(b)
            k = 12 + dd["in_off"] + dd["in_len"] // 2
            return b[:k] + bytes([b[k] ^ 0x10]) + b[k + 1:]

        mutant("app_packed_damaged", lambda d: set_app(d, damaged), "hostapp.app: ")
        mutant("txu_missing", lambda d: os.remove(glob.glob(os.path.join(d, "*_50T.txu"))[0]), ".txu: 1 found")
        mutant("ue2_missing", lambda d: os.remove(glob.glob(os.path.join(d, "*.ue2"))[0]), ".ue2: 0 found")
        mutant("input_changed", lambda d: rw(d, "c64_basic.bit", lambda b: b + b"\0"), "differs from manifest.json")
        mutant("other_host_key", lambda d: (rw(d, "c64_basic.bit", lambda b: TC.full_bit(frames=3200, axss=0x11111111)),
                                            update_manifest(d, lambda m: m["files"].update({"c64_basic.bit": {
                                                "sha256": hashlib.sha256(TC.full_bit(frames=3200, axss=0x11111111)).hexdigest(),
                                                "size": len(TC.full_bit(frames=3200, axss=0x11111111))}}))), "is not the manifest's layers.host.host_key")
        mutant("other_host_key_100t", lambda d: update_manifest(d, lambda m: m["layers"]["host100"].update({"host_key": "11111111" + "00000000"})),
               "of c64_basic_100t.bit is not the manifest's layers.host100.host_key")
        mutant("no_host_key_100t", lambda d: update_manifest(d, lambda m: m["layers"].pop("host100")), "has no layers.host100.host_key")

        def put_cor(d, name, idcode, fpga):
            open(os.path.join(d, name), "wb").write(TC.make_large(bit=TC.full_bit(idcode=idcode), fpga=fpga))

        d = os.path.join(W, "cors_good")                 # a core for each part, each under its own name
        shutil.copytree(good, d)
        put_cor(d, "x.cor", 0x0362C093, "xc7a50t")
        put_cor(d, "x_100T.cor", 0x03631093, "xc7a100t")
        e = check([d])
        if e:
            fails.append("cors_good: refused: %s" % e)
        else:
            print("good cors: PASS (x.cor for the XC7A50T, x_100T.cor for the XC7A100T)")
        mutant("cor_100t_under_50t_name", lambda d: put_cor(d, "x.cor", 0x03631093, "xc7a100t"), "x.cor: the name says the XC7A50T, the core is for the XC7A100T")
        mutant("cor_50t_under_100t_name", lambda d: put_cor(d, "x_100T.cor", 0x0362C093, "xc7a50t"), "x_100T.cor: the name says the XC7A100T, the core is for the XC7A50T")
        mutant("other_design", lambda d: (rw(d, "c64_basic.bit", lambda b: TC.full_bit(frames=3200, name=b"c64_monolith;UserID=0XFFFFFFFF")),
                                          update_manifest(d, lambda m: m["files"].update({"c64_basic.bit": {
                                              "sha256": hashlib.sha256(TC.full_bit(frames=3200, name=b"c64_monolith;UserID=0XFFFFFFFF")).hexdigest(),
                                              "size": len(TC.full_bit(frames=3200, name=b"c64_monolith;UserID=0XFFFFFFFF"))}}))), ".txu: host part is not c64_basic.bit")
    finally:
        shutil.rmtree(W, ignore_errors=True)
    for f in fails:
        print("FAIL " + f)
    if fails:
        return 1
    print("check_bundle selftest ok")
    return 0


def main(a):
    if a[:1] == ["selftest"]:
        return selftest()
    if not a:
        sys.exit(__doc__)
    if a[0] == "cors":
        errs = cor_faults(a[1:])
        for e in errs:
            print("FAIL " + e)
        return 1 if errs else 0
    errs = check(a)
    for e in errs:
        print("FAIL " + e)
    print("bundle %s" % ("FAIL" if errs else "PASS"))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
