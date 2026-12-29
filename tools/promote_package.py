#!/usr/bin/env python3
"""T276 P1, P1a: the package of a commit made again for another commit or a tag by stamping its version - nothing is built, nothing is fetched.

  tools/promote_package.py --mode main|tag --package DIR --update DIR --out-package DIR --out-update DIR --sha SHA40 --branch NAME
                           [--date YYYYMMDD] [--expect bundle=X.Y.Z host=.. hostapp=.. coreapp=..] [--policy release/imports/release.txt] [--root DIR]

  main  DIR is the package (and its update files) of the integration run of the same tree: every `X.Y.Z-dev+<old sha8>` becomes `X.Y.Z-dev+<sha8 of --sha>`, the
        update files are named after the new commit (trx64host_update_<sha8>[_<date>]), the installer id is <branch>-<sha8>.
  tag   DIR is the package of the main run of the same commit (--sha is that commit): `X.Y.Z-dev+<sha8>` becomes `X.Y.Z`, the update files are named
        trx64host_update_<X.Y.Z>.*, the installer id is X.Y.Z (ci/lib.sh file_id, tools/check_bundle.py).

What is rewritten (the version is the only difference; tools/test_promote_package.py unstamps the result and compares it with the source byte for byte):
  hostapp.app/.elf     TRXVSTAMP, TRXHSTAMP, TRXBSTAMP (tools/stamp_version.py)      hostrecovery.bin   again a copy of hostapp.app (ci/prerelease.sh compares it with the .txu)
  coreapp.bin/.elf     TRXVSTAMP
  *.cor                the manifest `version` and the application's TRXVSTAMP (tools/cor_pack.py retag); an import (release/imports/*.pin) only as the policy file says
                       (`<id> keep|strip`, default keep = byte for byte; a tag strips the dev suffix of an import that says strip - its file is not ours, only its version string)
  trx64host_update_*_50T.txu, _100T.txu   again packed (tools/txu_pack.py), each from the host bitstream of its FPGA (T53 D6): version, commit; the members as they were
  trx64host_update_*.cfw/.ue2     the updater code of the source file as it is (a compile), the blobs again (tools/trx_pkg.py build_blobs, both bitstreams): the installer id, the bit commit
  manifest.json        version, branch, trx64_commit, parts, files (sha256, size)     SHA256SUMS again as ci/package.sh writes it
What is left alone: every bitstream, report, log, the SDK package, the .u2a files, ROMS.txt, SD/, and the .cor bit/app commit fields (the commit the core was built from).
Then the result is checked: tools/check_bundle.py over package and update files, tools/cor_pack.py check of every .cor, the pinned imports against their COR_SHA256.
"""
import argparse
import hashlib
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import check_bundle as B   # noqa: E402
import cor_pack as C   # noqa: E402
import hostpack as HP   # noqa: E402
import stamp_version as S   # noqa: E402
import trx_pkg as P   # noqa: E402
import trx_pkg_check as K   # noqa: E402
import txu_pack as X   # noqa: E402

DEV = re.compile(r"-dev\+[0-9a-f]{8}$")
SEMVER = re.compile(r"^\d+\.\d+\.\d+$")
MARKERS = (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:")


class PromoteError(Exception):
    pass


class Promoter:
    def __init__(self, mode, sha, branch, date=None, policy=None, root=ROOT):
        if mode not in ("main", "tag"):
            raise PromoteError("mode is main or tag")
        if not re.match(r"^[0-9a-f]{40}$", sha):
            raise PromoteError("--sha is the 40 digit commit")
        self.mode, self.sha, self.sha8, self.branch, self.root = mode, sha, sha[:8], branch, root
        self.date = date or time.strftime("%Y%m%d", time.gmtime())
        self.policy = read_policy(policy) if policy else {}

    def v(self, version):
        """the version string of the new package: a dev build's `X.Y.Z-dev+<sha8>` becomes X.Y.Z (tag) or the same with this commit's sha8 (main); anything else stays"""
        if not DEV.search(version):
            return version
        return DEV.sub("", version) if self.mode == "tag" else DEV.sub("-dev+" + self.sha8, version)

    def stamp_all(self, data, markers=MARKERS):
        """every field of the given markers present in the image, each stamped with the new form of its own value"""
        for mark in markers:
            olds = S.read(data, mark)
            if not olds:
                continue
            if len(set(olds)) != 1:
                raise PromoteError("the fields %s of the image differ: %s" % (mark.decode(), olds))
            data, _ = S.stamp(data, self.v(olds[0]), mark)
        return data

    def promote(self, pkg, upd, out_pkg, out_upd):
        man = json.load(open(os.path.join(pkg, "manifest.json")))
        src_ver = man["version"]
        if not DEV.search(src_ver):
            raise PromoteError("the source package shows %r: not a dev build version X.Y.Z-dev+<sha8>, nothing to promote" % src_ver)
        old8 = man["trx64_commit"][:8]
        if src_ver[-8:] != old8:
            raise PromoteError("the source package version %s does not end in its commit %s" % (src_ver, old8))
        if self.mode == "tag" and man["trx64_commit"] != self.sha:
            raise PromoteError("a tag takes the package of its own commit: the package is of %s, the tag is %s" % (man["trx64_commit"][:12], self.sha[:12]))
        for d in (out_pkg, out_upd):
            if os.path.exists(d):
                shutil.rmtree(d)
        shutil.copytree(pkg, out_pkg)
        os.makedirs(out_upd)
        W = out_pkg
        rd = lambda n, d=W: open(os.path.join(d, n), "rb").read()      # noqa: E731

        def wr(n, b, d=W):
            open(os.path.join(d, n), "wb").write(b)

        parts = man["parts"]
        bundle, host, menu, capp = self.v(src_ver), self.v(parts["host_gateware"]), self.v(parts["host_menu"]), self.v(parts["core_app"])
        # the host app and the core app: their stamps
        for n in ("hostapp.app", "hostapp.elf"):
            if os.path.exists(os.path.join(W, n)):
                wr(n, self.stamp_all(rd(n)))
        if HP.is_packed(rd("hostapp.app")):
            HP.check_image(rd("hostapp.app"))                     # T355: the stamp was a byte patch of the packed image; it is whole still
        wr("hostrecovery.bin", rd("hostapp.app"))                 # T265 P2 (S10): the recovery is the host app, byte for byte
        for n in ("coreapp.bin", "coreapp.elf"):
            if os.path.exists(os.path.join(W, n)):
                wr(n, self.stamp_all(rd(n), (b"TRXVSTAMP:",)))
        # the .cor files
        cores = {}
        for f in sorted(os.listdir(W)):
            if not f.endswith(".cor"):
                continue
            big = f.endswith("_100T.cor")                          # T53 D6: the same core for the XC7A100T, stamped by the same rule
            cid = f[:-9] if big else f[:-4]
            blob = rd(f)
            m, _ = C.parse(blob)
            if cid in self.imports():                              # an import is not ours: byte for byte, but for the policy `strip` on a tag
                new = C.retag(blob, DEV.sub("", m["version"])) if self.mode == "tag" and self.policy.get(cid) == "strip" else blob
            else:
                try:
                    new = C.retag(blob, self.v(m["version"]), self.stamp_all_app)
                except ValueError:                                 # no TRXVSTAMP field: not our app
                    new = C.retag(blob, self.v(m["version"]))
            wr(f, new)
            if not big:
                cores[cid] = C.parse(new)[0]["version"]
        # the update files of the package
        fid = bundle if self.mode == "tag" else self.sha8
        null_bit, bit100, app = rd("c64_basic.bit"), rd("c64_basic_100t.bit"), rd("hostapp.app")
        member = member2 = None                                              # T239.4.2 D9: the member (registry.u2a) rides along unchanged
        for f in [f for f in os.listdir(W) if re.match(r"^trx64host_update_.*\.txu$", f)]:
            old = rd(f)
            member = X.member_of(old, X.parse(old))
            member2 = X.member_of(old, X.parse(old), "member2")        # T352 D1: the network drive library
            os.remove(os.path.join(W, f))
        for tag, b in (("50T", null_bit), ("100T", bit100)):
            txu = X.pack(b, app, bundle, self.sha[:15], member=member, member2=member2)
            X.verify(txu, X.parse(txu))
            wr("trx64host_update_%s_%s.txu" % (fid, tag), txu)
        # .cfw/.ue2: the updater code of the source file, the blobs of the bitstreams and the new app
        iid = bundle if self.mode == "tag" else "%s-%s" % (self.branch, self.sha8)
        appc = (man.get("trxapps_commit") or man["trx64_commit"])[:8]
        for ext in ("cfw", "ue2"):
            src = [f for f in os.listdir(upd) if re.match(r"^trx64host_update_.*\.%s$" % ext, f)]
            if len(src) != 1:
                raise PromoteError("the update artifact holds %d .%s files, expected 1" % (len(src), ext))
            d = open(os.path.join(upd, src[0]), "rb").read()
            pre = d[:36] if d[:4] == P.PRE_FINGERPRINT else b""
            load, _length, start = struct.unpack_from("<III", d, len(pre))
            code = K.code_of(os.path.join(upd, src[0]))
            img = code + P.build_blobs(null_bit, app, iid, self.sha8, appc, rec=rd("recovery_slot.app"), bit2=bit100)
            name = "trx64host_update_%s%s.%s" % (fid, "" if self.mode == "tag" else "_" + self.date, ext)
            wr(name, pre + struct.pack("<III", load, len(img), start) + img, out_upd)
        # manifest.json, SHA256SUMS
        man["version"], man["branch"], man["trx64_commit"] = bundle, self.branch, self.sha
        man["parts"] = {"host_gateware": host, "host_menu": menu, "core_app": capp, "cores": cores}
        man["promoted"] = {"mode": self.mode, "from_commit": pkg_commit(pkg), "from_version": src_ver}
        names = sorted(f for f in os.listdir(W) if f not in ("manifest.json", "SHA256SUMS") and os.path.isfile(os.path.join(W, f)))
        for d in sorted(f for f in os.listdir(W) if os.path.isdir(os.path.join(W, f))):
            names += sorted(os.path.relpath(os.path.join(r, x), W) for r, _, xs in os.walk(os.path.join(W, d)) for x in xs)
        man["files"] = {n: {"sha256": hashlib.sha256(rd(n)).hexdigest(), "size": os.path.getsize(os.path.join(W, n))} for n in names}
        json.dump(man, open(os.path.join(W, "manifest.json"), "w"), indent=2)
        write_sums(W)
        return {"version": bundle, "from": src_ver, "cores": cores}

    def stamp_all_app(self, app):
        """a core's application image inside its .cor: its TRXVSTAMP field in the new form"""
        return self.stamp_all(app, (b"TRXVSTAMP:",))

    _imports = None

    def imports(self):
        if self._imports is None:
            self._imports = {cid for cid, _, _ in import_pins(self.root)}
        return self._imports


def import_pins(root):
    """[(id, pin file, pin)] of release/imports/*.pin of the tree `root`, read with this tree's ci/imports.py"""
    sys.path.insert(0, os.path.join(ROOT, "ci"))
    import imports as I   # noqa: E402
    return I.pins(root)


def read_policy(path):
    """release/imports/release.txt: `<import id> keep|strip` per line, # comments; an import not named keeps its bytes"""
    out = {}
    for line in open(path):
        line = line.split("#")[0].strip()
        if not line:
            continue
        w = line.split()
        if len(w) != 2 or w[1] not in ("keep", "strip"):
            raise PromoteError("%s: %r is not `<id> keep|strip`" % (path, line))
        out[w[0]] = w[1]
    return out


def pkg_commit(pkg):
    return json.load(open(os.path.join(pkg, "manifest.json")))["trx64_commit"]


def write_sums(W):
    """SHA256SUMS as ci/package.sh writes it: every file but itself, by path"""
    rows = []
    for r, _, xs in os.walk(W):
        for x in xs:
            p = os.path.relpath(os.path.join(r, x), W)
            if p != "SHA256SUMS" and not p.startswith("."):
                rows.append((p, hashlib.sha256(open(os.path.join(W, p), "rb").read()).hexdigest()))
    open(os.path.join(W, "SHA256SUMS"), "w").write("".join("%s  %s\n" % (h, p) for p, h in sorted(rows)))


def gate(pr, out_pkg, out_upd, expect, root=ROOT):
    """what must hold before the promoted package is handed on: every error is one line; the list is empty when it passes"""
    errs = B.check([out_pkg, out_upd])
    man = json.load(open(os.path.join(out_pkg, "manifest.json")))
    # the versions are the ones the tree of this commit says (ci/version.sh in its tag form)
    for k, got in (("bundle", re.sub(DEV, "", man["version"])),
                   ("host", re.sub(DEV, "", man["parts"]["host_gateware"])), ("hostapp", re.sub(DEV, "", man["parts"]["host_menu"])),
                   ("coreapp", re.sub(DEV, "", man["parts"]["core_app"]))):
        if k in expect and expect[k] != got:
            errs.append("%s version of the package %s, of this tree %s (the tree differs from the one the package was built from)" % (k, got, expect[k]))
    if pr.mode == "tag" and not SEMVER.match(man["version"]):
        errs.append("the tag's bundle version %r is not X.Y.Z" % man["version"])
    for f in sorted(os.listdir(out_pkg)):
        if f.endswith(".cor"):
            r = subprocess.run([sys.executable, os.path.join(HERE, "cor_pack.py"), "check", os.path.join(out_pkg, f)], capture_output=True, text=True)
            if r.returncode != 0:
                errs.append("tools/cor_pack.py check %s: %s" % (f, (r.stdout + r.stderr).strip()[-200:]))
    for cid, _, pin in import_pins(root):
        p = os.path.join(out_pkg, cid + ".cor")
        changed = pr.mode == "tag" and pr.policy.get(cid) == "strip"
        if os.path.exists(p) and pin.get("COR_SHA256") and not changed and hashlib.sha256(open(p, "rb").read()).hexdigest() != pin["COR_SHA256"]:
            errs.append("%s.cor is not the pinned file (COR_SHA256 of release/imports/%s.pin)" % (cid, cid))
    return errs


def source_check(pkg, root=ROOT):
    """the imports of the source package are the pinned files (as ci/imports.py finish checked them)"""
    errs = []
    for cid, _, pin in import_pins(root):
        p = os.path.join(pkg, cid + ".cor")
        if os.path.exists(p) and pin.get("COR_SHA256") and hashlib.sha256(open(p, "rb").read()).hexdigest() != pin["COR_SHA256"]:
            errs.append("the source package's %s.cor is not the pinned file" % cid)
    return errs


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mode", required=True, choices=("main", "tag"))
    ap.add_argument("--package", required=True)
    ap.add_argument("--update", required=True)
    ap.add_argument("--out-package", required=True)
    ap.add_argument("--out-update", required=True)
    ap.add_argument("--sha", required=True)
    ap.add_argument("--branch", required=True, help="main, or the tag name")
    ap.add_argument("--date")
    ap.add_argument("--policy", default=None)
    ap.add_argument("--root", default=ROOT)
    ap.add_argument("--expect", nargs="*", default=[], help="bundle=X.Y.Z host=.. hostapp=.. coreapp=.. : ci/version.sh in its tag form")
    a = ap.parse_args(argv)
    policy = a.policy or os.path.join(a.root, "release", "imports", "release.txt")
    expect = dict(e.split("=", 1) for e in a.expect)
    try:
        pr = Promoter(a.mode, a.sha, a.branch, a.date, policy if os.path.exists(policy) else None, a.root)
        errs = source_check(a.package, a.root)
        if errs:
            raise PromoteError("; ".join(errs))
        r = pr.promote(a.package, a.update, a.out_package, a.out_update)
        errs = gate(pr, a.out_package, a.out_update, expect, a.root)
    except (PromoteError, ValueError, KeyError, OSError, C.CorError, X.TxuError) as e:
        print("promote_package: %s" % e, file=sys.stderr)
        return 1
    for e in errs:
        print("promote_package: FAIL %s" % e, file=sys.stderr)
    if errs:
        return 1
    print("promote_package: %s -> %s (%s mode), %d cores, gate passed" % (r["from"], r["version"], a.mode, len(r["cores"])))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
