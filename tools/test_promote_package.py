#!/usr/bin/env python3
"""T276 S1: tools/promote_package.py on a fixture package. A package of a dev build is promoted to a tag (X.Y.Z) and to main (another commit's -dev+<sha8>); the result is
then unstamped again with the source's own version strings, and every file must equal the source byte for byte (the files that are made again from the stamped parts - .txu,
.cfw, .ue2 - are made again from the unstamped parts and must equal the source's). The pinned import stays byte for byte, trx64uk.cor shows X.Y.Z on a tag (T276 P3), and the
gate (tools/check_bundle.py) passes. Unit and happy path."""
import hashlib
import json
import os
import shutil
import struct
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import check_bundle as B   # noqa: E402
import cor_pack as C   # noqa: E402
import promote_package as PP   # noqa: E402
import stamp_version as S
import hostpack as HP   # noqa: E402
import test_cor_pack as TC   # noqa: E402
import trx_pkg as P   # noqa: E402
import trx_pkg_check as K   # noqa: E402
import txu_pack as X   # noqa: E402

SHA_A = "0123456789abcdef0123456789abcdef01234567"       # the commit the package was built from (integration, or main for a tag)
SHA_B = "fedcba9876543210fedcba9876543210fedcba98"       # the commit of the main run that takes it over
SHA_OLD = "0f0f0f0f1234567890abcdef1234567890abcdef"     # an older commit: a core taken from the base's package (T239.5 D24)


def blank(m):
    return m + b":" + b"\0" * 54


class PromoteTest(unittest.TestCase):
    def setUp(self):
        self.W = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.W, True)
        self.root = os.path.join(self.W, "root")           # the tree the pins and the policy are read from
        os.makedirs(os.path.join(self.root, "release", "imports"))
        self.dv = lambda base, sha=SHA_A: "%s-dev+%s" % (base, sha[:8])
        self.src, self.upd = self.make_source()

    def make_source(self):
        W, dv = self.W, self.dv
        pkg, upd = os.path.join(W, "src-package"), os.path.join(W, "src-update")
        sha8 = SHA_A[:8]
        os.makedirs(pkg)
        os.makedirs(upd)
        # B._fixture writes the host files and a manifest; its .cfw/.ue2 are replaced below by files made as ci/lib.sh build_update_host makes them
        B._fixture(pkg, branch="integration", sha=SHA_A, ver=dv("0.3.0"))
        for f in os.listdir(pkg):
            if f.endswith((".cfw", ".ue2", ".txu")):
                os.remove(os.path.join(pkg, f))
        man = json.load(open(os.path.join(pkg, "manifest.json")))
        man["trxapps_commit"] = "c" * 40
        app = open(os.path.join(pkg, "hostapp.app"), "rb").read()
        null = open(os.path.join(pkg, "c64_basic.bit"), "rb").read()
        big = open(os.path.join(pkg, "c64_basic_100t.bit"), "rb").read()
        elf = b"ELF" + blank(b"TRXVSTAMP") + blank(b"TRXHSTAMP") + blank(b"TRXBSTAMP") + b"\x11" * 300
        for m in (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:"):
            elf, _ = S.stamp(elf, dv("0.3.0"), m)
        open(os.path.join(pkg, "hostapp.elf"), "wb").write(elf)
        open(os.path.join(pkg, "hostrecovery.bin"), "wb").write(app)
        capp = S.stamp(blank(b"TRXVSTAMP") + b"\x33" * 700, dv("0.3.0"))[0]
        open(os.path.join(pkg, "coreapp.bin"), "wb").write(capp)
        open(os.path.join(pkg, "coreapp.elf"), "wb").write(S.stamp(b"E" + blank(b"TRXVSTAMP") + b"\x22" * 50, dv("0.3.0"))[0])
        # cores: one of this build, one of the base's package (an older commit), the two imports
        part = TC.full_bit(frames=40)

        def cor(name, version, app_img):
            return C.pack_large(name.lower(), name, version, part, app_img)
        open(os.path.join(pkg, "vc20.cor"), "wb").write(cor("VC20", dv("0.9.0"), capp))
        open(os.path.join(pkg, "vc20_100T.cor"), "wb").write(                                      # T53 D6: the same core for the XC7A100T
            C.pack_large("vc20", "VC20", dv("0.9.0"), TC.full_bit(idcode=C.IDCODE_XC7A100T, frames=41), capp, fpga="xc7a100t"))
        old_app = S.stamp(blank(b"TRXVSTAMP") + b"\x44" * 700, dv("0.3.0", SHA_OLD))[0]
        open(os.path.join(pkg, "zx_next.cor"), "wb").write(cor("ZX", dv("0.4.0", SHA_OLD), old_app))
        plain = b"\x55" * 800
        u = cor("TRX64U", "u18", plain)
        g = cor("TRX64UK", dv("0.3.1", "82fe1b90" + "0" * 32), plain + b"g")
        open(os.path.join(pkg, "trx64u.cor"), "wb").write(u)
        open(os.path.join(pkg, "trx64uk.cor"), "wb").write(g)
        for cid, b in (("trx64u", u), ("trx64uk", g)):
            open(os.path.join(self.root, "release", "imports", cid + ".pin"), "w").write(
                "ID=%s\nPACKAGE=fw-package\nVERSION=u18\nCOR_FILE=%s.cor\nCOR_SHA256=%s\nCOR_SIZE=%d\n" % (cid, cid, hashlib.sha256(b).hexdigest(), len(b)))
        self.policy = os.path.join(self.root, "release", "imports", "release.txt")
        open(self.policy, "w").write("# T276 P3\ntrx64u keep\ntrx64uk strip\n")
        # the files that are not touched
        os.makedirs(os.path.join(pkg, "SD", "cores", "vc20"))
        open(os.path.join(pkg, "SD", "cores", "vc20", "rom.txt"), "wb").write(b"sd file")
        for n, b in (("unzip.u2a", b"u2a"), ("ROMS.txt", b"roms"), ("trx64-sdk-1.0.tar.gz", b"sdk"), ("host.rpt", b"report"), ("host.vivado.log.gz", b"log")):
            open(os.path.join(pkg, n), "wb").write(b)
        # .txu and the update files as the pipeline makes them
        sha8 = SHA_A[:8]
        reg = ("registry.u2a", open(os.path.join(pkg, "registry.u2a"), "rb").read())          # T239.4.2 D9: the member rides along
        for tag, b in (("50T", null), ("100T", big)):
            open(os.path.join(pkg, "trx64host_update_%s_%s.txu" % (sha8, tag)), "wb").write(X.pack(b, app, dv("0.3.0"), SHA_A[:15], member=reg, member2=("netdrives.u2a", open(os.path.join(pkg, "netdrives.u2a"), "rb").read())))
        code = bytes(range(256)) * 4
        img = code + P.build_blobs(null, app, "integration-" + sha8, sha8, "c" * 8, rec=open(os.path.join(pkg, "recovery_slot.app"), "rb").read(), bit2=big)
        rec = struct.pack("<III", P.RECORD_LOAD, len(img), P.RECORD_LOAD) + img
        open(os.path.join(upd, "trx64host_update_%s_20261130.cfw" % sha8), "wb").write(P.PRE_FINGERPRINT + b"U64MK2".ljust(16, b"\0") + b"\0" * 16 + rec)
        open(os.path.join(upd, "trx64host_update_%s_20261130.ue2" % sha8), "wb").write(rec)
        man["parts"]["cores"] = {c: C.parse(open(os.path.join(pkg, c + ".cor"), "rb").read())[0]["version"] for c in ("vc20", "zx_next", "trx64u", "trx64uk")}
        PP.Promoter  # (the names list below is made by the promoter's own rule: every file but manifest.json and SHA256SUMS)
        names = sorted(f for f in os.listdir(pkg) if f != "manifest.json" and os.path.isfile(os.path.join(pkg, f)))
        names += sorted(os.path.relpath(os.path.join(r, x), pkg) for r, _, xs in os.walk(os.path.join(pkg, "SD")) for x in xs)
        man["files"] = {n: {"sha256": hashlib.sha256(open(os.path.join(pkg, n), "rb").read()).hexdigest(), "size": os.path.getsize(os.path.join(pkg, n))} for n in names}
        json.dump(man, open(os.path.join(pkg, "manifest.json"), "w"), indent=2)
        PP.write_sums(pkg)
        return pkg, upd

    def promote(self, mode, sha, branch, expect=None):
        pr = PP.Promoter(mode, sha, branch, "20261201", self.policy, self.root)
        out, outu = os.path.join(self.W, "out-package-" + mode), os.path.join(self.W, "out-update-" + mode)
        r = pr.promote(self.src, self.upd, out, outu)
        self.assertEqual(PP.gate(pr, out, outu, expect or {}, self.root), [])
        return pr, out, outu, r

    # ---- the inverse: the stamps of the source put back, every file compared with the source -------------------------------------------------
    def unstamp(self, out, outu, mode):
        """returns {path: bytes} of the promoted package made into the source again, using only the source's own version strings"""
        sp = lambda n: open(os.path.join(self.src, n), "rb").read()   # noqa: E731
        op = lambda n: open(os.path.join(out, n), "rb").read()        # noqa: E731
        res = {}
        for n in ("hostapp.app", "hostapp.elf"):
            b = op(n)
            for m in (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:"):
                b, _ = S.stamp(b, S.read(sp(n), m)[0], m)
            res[n] = b
        res["hostrecovery.bin"] = res["hostapp.app"]
        for n in ("coreapp.bin", "coreapp.elf"):
            res[n] = S.stamp(op(n), S.read(sp(n))[0])[0]
        for f in sorted(os.listdir(out)):
            if not f.endswith(".cor"):
                continue
            sm, srecs = C.parse(sp(f))
            if f in ("trx64u.cor", "trx64uk.cor"):
                res[f] = C.retag(op(f), sm["version"])
            else:
                res[f] = C.retag(op(f), sm["version"], lambda a: S.stamp(a, S.read(srecs[C.T_APP])[0])[0])
        # the files made again from the stamped parts: made again from the source's parts they equal the source's
        sm = json.load(open(os.path.join(self.src, "manifest.json")))
        sha8 = SHA_A[:8]
        for tag, bn in (("50T", "c64_basic.bit"), ("100T", "c64_basic_100t.bit")):
            res["trx64host_update_%s_%s.txu" % (sha8, tag)] = X.pack(op(bn), res["hostapp.app"], sm["version"], SHA_A[:15], member=("registry.u2a", op("registry.u2a")), member2=("netdrives.u2a", op("netdrives.u2a")))
        for ext in ("cfw", "ue2"):
            new = [f for f in os.listdir(outu) if f.endswith("." + ext)][0]
            d = open(os.path.join(outu, new), "rb").read()
            pre = d[:36] if d[:4] == P.PRE_FINGERPRINT else b""
            load, _l, start = struct.unpack_from("<III", d, len(pre))
            img = K.code_of(os.path.join(outu, new)) + P.build_blobs(op("c64_basic.bit"), res["hostapp.app"], "integration-" + sha8, sha8, "c" * 8, rec=op("recovery_slot.app"), bit2=op("c64_basic_100t.bit"))
            res["upd." + ext] = pre + struct.pack("<III", load, len(img), start) + img
        return res

    def check_equal_to_source(self, out, outu, mode):
        res = self.unstamp(out, outu, mode)
        sha8 = SHA_A[:8]
        for n, b in res.items():
            if n.startswith("upd."):
                src = open(os.path.join(self.upd, "trx64host_update_%s_20261130.%s" % (sha8, n[4:])), "rb").read()
            else:
                src = open(os.path.join(self.src, n), "rb").read()
            self.assertEqual(b, src, n + " differs from the source after unstamping")
        touched = set(res) | {"manifest.json", "SHA256SUMS"} | {f for f in os.listdir(out) if f.endswith(".txu")}
        for r, _, xs in os.walk(out):
            for x in xs:
                n = os.path.relpath(os.path.join(r, x), out)
                if n not in touched:
                    self.assertEqual(open(os.path.join(out, n), "rb").read(), open(os.path.join(self.src, n), "rb").read(), n + " must not change")
        self.assertEqual(sorted(os.path.relpath(os.path.join(r, x), out) for r, _, xs in os.walk(out) for x in xs if not x.endswith(".txu")),
                         sorted(os.path.relpath(os.path.join(r, x), self.src) for r, _, xs in os.walk(self.src) for x in xs if not x.endswith(".txu")))

    def test_tag_unstamp_equals_source(self):                                  # S1
        pr, out, outu, r = self.promote("tag", SHA_A, "v0.3.0", {"bundle": "0.3.0", "host": "0.3.0", "hostapp": "0.3.0", "coreapp": "0.3.0"})
        self.assertEqual(r["version"], "0.3.0")
        self.check_equal_to_source(out, outu, "tag")
        man = json.load(open(os.path.join(out, "manifest.json")))
        self.assertEqual((man["version"], man["branch"], man["trx64_commit"]), ("0.3.0", "v0.3.0", SHA_A))
        self.assertEqual(man["parts"]["cores"], {"vc20": "0.9.0", "zx_next": "0.4.0", "trx64u": "u18", "trx64uk": "0.3.1"})
        self.assertEqual(sorted(os.listdir(outu)), ["trx64host_update_0.3.0.cfw", "trx64host_update_0.3.0.ue2"])
        self.assertEqual(sorted(f for f in os.listdir(out) if f.endswith(".txu")), ["trx64host_update_0.3.0_100T.txu", "trx64host_update_0.3.0_50T.txu"])
        self.assertEqual(C.parse(open(os.path.join(out, "vc20_100T.cor"), "rb").read())[0]["version"], "0.9.0")
        self.assertEqual(open(os.path.join(out, "hostrecovery.bin"), "rb").read(), open(os.path.join(out, "hostapp.app"), "rb").read())
        # T355 S5: the host app of the package is the packed image; the promotion's stamp (a byte patch) left it whole and the unpacked application shows the release's text
        pk = open(os.path.join(out, "hostapp.app"), "rb").read()
        self.assertTrue(HP.is_packed(pk))
        HP.check_image(pk)
        for mk in (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:"):
            self.assertEqual(S.read(HP.unpack(pk), mk), ["0.3.0"], mk)
        # P3: the pinned trx64u.cor is the file of its pin; trx64uk.cor shows its own X.Y.Z
        self.assertEqual(open(os.path.join(out, "trx64u.cor"), "rb").read(), open(os.path.join(self.src, "trx64u.cor"), "rb").read())
        self.assertEqual(C.parse(open(os.path.join(out, "trx64uk.cor"), "rb").read())[0]["version"], "0.3.1")
        # every file of SHA256SUMS and manifest.json matches the file
        for line in open(os.path.join(out, "SHA256SUMS")):
            h, n = line.rstrip("\n").split("  ", 1)
            self.assertEqual(hashlib.sha256(open(os.path.join(out, n), "rb").read()).hexdigest(), h)

    def test_main_unstamp_equals_source(self):                                 # S2
        pr, out, outu, r = self.promote("main", SHA_B, "main", {"bundle": "0.3.0"})
        self.assertEqual(r["version"], "0.3.0-dev+" + SHA_B[:8])
        self.check_equal_to_source(out, outu, "main")
        man = json.load(open(os.path.join(out, "manifest.json")))
        self.assertEqual((man["branch"], man["trx64_commit"]), ("main", SHA_B))
        self.assertEqual(man["parts"]["cores"]["zx_next"], "0.4.0-dev+" + SHA_B[:8])
        self.assertEqual(sorted(os.listdir(outu)), ["trx64host_update_%s_20261201.cfw" % SHA_B[:8], "trx64host_update_%s_20261201.ue2" % SHA_B[:8]])
        # the imports are not ours: main leaves both as they are, even trx64uk (the policy `strip` is the tag's)
        for n in ("trx64u.cor", "trx64uk.cor"):
            self.assertEqual(open(os.path.join(out, n), "rb").read(), open(os.path.join(self.src, n), "rb").read())
        # the .cor bit/app commit fields keep the commit they were built from
        m = C.parse(open(os.path.join(out, "vc20.cor"), "rb").read())[0]
        self.assertEqual(m, {**m, "version": "0.9.0-dev+" + SHA_B[:8]})

    def test_an_import_the_policy_does_not_name_keeps_its_bytes_on_a_tag(self):        # S6, P3: the default is keep
        open(self.policy, "w").write("trx64u keep\n")
        pr, out, outu, r = self.promote("tag", SHA_A, "v0.3.0")
        for n in ("trx64u.cor", "trx64uk.cor"):
            self.assertEqual(open(os.path.join(out, n), "rb").read(), open(os.path.join(self.src, n), "rb").read())

    def test_the_policy_file_of_the_repository(self):                                   # S6, P3
        pol = PP.read_policy(os.path.join(os.path.dirname(HERE), "release", "imports", "release.txt"))
        self.assertEqual(pol, {"trx64u": "keep", "trx64uk": "keep"})
        self.assertEqual(set(pol), {cid for cid, _, _ in PP.import_pins(os.path.dirname(HERE))})      # every import is named, every name is an import

    def test_a_tag_of_another_commit_is_refused(self):
        pr = PP.Promoter("tag", SHA_B, "v0.3.0", None, self.policy, self.root)
        with self.assertRaises(PP.PromoteError):
            pr.promote(self.src, self.upd, os.path.join(self.W, "o1"), os.path.join(self.W, "o2"))


if __name__ == "__main__":
    unittest.main()
