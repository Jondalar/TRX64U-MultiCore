#!/usr/bin/env python3
"""Host test for tools/make_release_mc.sh (T94 P5/P6): the bundle takes the update file the pipeline
built, and refuses half a pair.

The negative control is `--update` without `--update-ue2`: a release that ships a .cfw and no .ue2
would install on our firmware and not on stock, and nothing downstream would notice.

  python3 tools/test_make_release_mc.py     (also collected by python3 -m pytest)
"""
import os
import struct
import subprocess
import sys
import re
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import cor_pack as C  # noqa: E402
import release_notes_mc as N  # noqa: E402

KEY = 0x820EDED2


def bitstream(key=KEY):
    """A .bit of the host (no cor_pack function reads it): header, sync, one type-1 write of
    USR_ACCESS, then DESYNC."""
    hdr = C.BIT_MAGIC
    for k in b"abcd":
        txt = b"x" * 5 + b"\0"
        hdr += bytes([k]) + struct.pack(">H", len(txt)) + txt
    body = struct.pack(">I", C.AXSS_SYNC)
    body += struct.pack(">I", (1 << 29) | (2 << 27) | (C.REG_AXSS << 13) | 1) + struct.pack(">I", key)
    body += struct.pack(">I", (1 << 29) | (2 << 27) | (C.REG_CMD << 13) | 1) + struct.pack(">I", C.CMD_DESYNC)
    return hdr + b"e" + struct.pack(">I", len(body)) + body


def core(path, name, fpga="xc7a50t"):
    from test_cor_pack import full_bit as fb
    app = bytes((i * 7) & 0xFF for i in range(4096))
    blob = C.pack_large(cid=re.sub(r"[^a-z0-9]", "", name.lower()), name=name, version="0.1", bit=fb(idcode=C.PARTS[fpga][0]), app=app, fpga=fpga)
    open(path, "wb").write(blob)


def dotapp(n=2048):
    body = bytes((i * 3) & 0xFF for i in range(n))
    return struct.pack("<III", 0x220000, len(body), 0x220000) + body


class ReleaseBundleTest(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.bit = os.path.join(self.d, "c64_basic.bit")
        open(self.bit, "wb").write(bitstream())
        self.app = os.path.join(self.d, "hostapp.app")
        open(self.app, "wb").write(dotapp())
        self.cor = os.path.join(self.d, "vc20.cor")
        core(self.cor, "VIC-20")
        self.cfw = os.path.join(self.d, "trx64host_update_deadbeef_20261015.cfw")
        self.ue2 = os.path.join(self.d, "trx64host_update_deadbeef_20261015.ue2")
        open(self.cfw, "wb").write(b"CFW" * 100)
        open(self.ue2, "wb").write(b"UE2" * 100)
        self.out = os.path.join(self.d, "dist")

    def run_it(self, *extra, cors=None):
        cmd = ["bash", os.path.join(HERE, "make_release_mc.sh"), "--id", "main-deadbeef",
               "--bit", self.bit, "--app", self.app, "--bit-commit", "a" * 40,
               "--app-commit", "b" * 40, "--out", self.out] + list(extra)
        for c in [self.cor] if cors is None else cors:
            cmd += ["--cor", c]
        return subprocess.run(cmd, capture_output=True, text=True)

    def test_takes_the_pipeline_update(self):
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        for f in ("trx64host_update_deadbeef_20261015.cfw", "trx64host_update_deadbeef_20261015.ue2",
                  "vc20.cor", "INSTALL.md", "SHA256SUMS"):
            self.assertTrue(os.path.exists(os.path.join(d, f)), f)
        # the name in INSTALL.md follows the file, not the default of the day
        self.assertIn("trx64host_update_deadbeef_20261015.cfw", open(os.path.join(d, "INSTALL.md")).read())
        self.assertEqual(open(os.path.join(d, "trx64host_update_deadbeef_20261015.cfw"), "rb").read(),
                         open(self.cfw, "rb").read())

    def test_recovery_file_ships_as_the_app_and_the_text_says_where_it_goes(self):
        # T265 S10: hostrecovery.bin is the bundle's host app byte for byte; INSTALL.md says to copy it to the ROOT of a stick or the SD card
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertEqual(open(os.path.join(d, "hostrecovery.bin"), "rb").read(), open(self.app, "rb").read())
        txt = open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read()
        self.assertIn("| `hostrecovery.bin` |", txt)
        self.assertIn("root of the stick or the SD card", txt)
        self.assertRegex(txt, r"[0-9a-f]{64}  hostrecovery\.bin")
        self.assertIn("The board stays dark after an updater of another firmware", txt)

    def test_unzip_ships_and_the_install_text_says_where_it_goes(self):
        # T180 D9: unzip.u2a rides along beside the .cor files; INSTALL.md names /cores/apps/ and lists it in the checksums
        u2a = os.path.join(self.d, "unzip.u2a")
        open(u2a, "wb").write(b"U2A" * 50)
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--u2a", u2a)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertEqual(open(os.path.join(d, "unzip.u2a"), "rb").read(), b"U2A" * 50)
        txt = open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read()
        self.assertIn("/cores/apps/unzip.u2a", txt)
        self.assertIn("| `unzip.u2a` |", txt)
        self.assertRegex(txt, r"[0-9a-f]{64}  unzip\.u2a")
        self.assertIn("unzip.u2a", open(os.path.join(d, "SHA256SUMS")).read())

    def test_the_terminal_ships_with_its_own_words(self):
        # T386 W4: a second application beside Unzip; each one's text comes with its own file
        u2a = os.path.join(self.d, "terminal.u2a")
        open(u2a, "wb").write(b"TRM" * 50)
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--u2a", u2a)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        txt = open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read()
        self.assertIn("| `terminal.u2a` |", txt)
        self.assertIn("- **Terminal:**", txt)
        self.assertNotIn("**Unzip (all cores):**", txt)

    def test_no_u2a_no_unzip_text(self):
        # the control: without --u2a the bundle says nothing about Unzip, so the line above comes from the file and not from the template
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertFalse(os.path.exists(os.path.join(d, "unzip.u2a")))
        self.assertNotIn("unzip.u2a", open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read())

    def test_missing_u2a_is_refused(self):
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--u2a", os.path.join(self.d, "nope.u2a"))
        self.assertNotEqual(r.returncode, 0)

    def test_registry_ships_for_the_flash_drive(self):
        # T239.4.2 D9: registry.u2a rides beside the installer, which writes it to apps in the cores folder (T383); INSTALL.md says so and does not list it among the Unzip apps
        reg = os.path.join(self.d, "registry.u2a")
        open(reg, "wb").write(b"REG" * 40)
        u2a = os.path.join(self.d, "unzip.u2a")
        open(u2a, "wb").write(b"U2A" * 50)
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--u2a", u2a, "--registry", reg)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertEqual(open(os.path.join(d, "registry.u2a"), "rb").read(), b"REG" * 40)
        txt = open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read()
        self.assertIn("| `registry.u2a` |", txt)
        self.assertIn("(F5 Download): the installer writes it to `apps` in the cores folder", txt)
        self.assertNotIn("`unzip.u2a`, `registry.u2a`", txt)
        self.assertRegex(txt, r"[0-9a-f]{64}  registry\.u2a")
        print("registry PASS: registry.u2a beside the installer, INSTALL.md names apps")

    def _diag_inputs(self):
        # T239.5 D21: a package as ci/package.sh makes it: diag.cor next to vc20.cor and the SD/ tree the core lanes delivered (diag's, and one of another core)
        diag = os.path.join(self.d, "diag.cor")
        core(diag, "Port Diagnostics")
        sd = os.path.join(self.d, "SD")
        for rel, body in (("cores/diag/tests/avprobe.toml", b"a=1\n"), ("cores/diag/presets/p.toml", b"b=2\n"), ("cores/vc20/extra/x.toml", b"c=3\n")):
            os.makedirs(os.path.dirname(os.path.join(sd, rel)), exist_ok=True)
            open(os.path.join(sd, rel), "wb").write(body)
        return diag, sd

    def _sd_names(self, d):
        import zipfile
        z = os.path.join(d, "SD.zip")
        return sorted(zipfile.ZipFile(z).namelist()) if os.path.exists(z) else []

    def test_pre_release_carries_diag_and_its_sd_folder(self):
        diag, sd = self._diag_inputs()
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--cor", diag, "--sd", sd)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertTrue(os.path.exists(os.path.join(d, "diag.cor")))
        self.assertIn("cores/diag/tests/avprobe.toml", self._sd_names(d))
        self.assertIn("cores/vc20/extra/x.toml", self._sd_names(d))
        txt = open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read()
        self.assertIn("SD.zip", txt)
        self.assertNotIn("by FTP", txt.split("Port Diagnostics", 1)[-1][:3000])

    def test_release_bundle_has_neither_diag_nor_its_sd_folder(self):
        diag, sd = self._diag_inputs()
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--cor", diag, "--sd", sd, "--release")
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertFalse(os.path.exists(os.path.join(d, "diag.cor")))
        self.assertTrue(os.path.exists(os.path.join(d, "vc20.cor")))                 # another core is unchanged
        self.assertEqual(self._sd_names(d), ["cores/vc20/extra/x.toml"])         # the other core's SD files stay, diag's go
        self.assertNotIn("avprobe", open(os.path.join(d, "SHA256SUMS")).read())
        self.assertNotIn("diag.cor", open(os.path.join(d, "INSTALL.md"), encoding="utf-8").read())

    def test_release_bundle_without_any_core_is_made(self):
        # T239.4 D21: the package of a tag holds diag alone, which stays out of a release; the bundle is made all the same
        diag, sd = self._diag_inputs()
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--sd", sd, "--release", cors=[diag])
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        d = os.path.join(self.out, "trx64mc-main-deadbeef")
        self.assertEqual([f for f in os.listdir(d) if f.endswith(".cor")], [])
        self.assertTrue(os.path.exists(os.path.join(d, "INSTALL.md")))
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, cors=[])      # a pre-release without a core stays an error
        self.assertNotEqual(r.returncode, 0)

    def test_only_a_core_with_the_sd_key_delivers_a_folder(self):
        # the lane delivers cores/<id>/<[app] sd> only when the key is set
        def sdk(c):
            return subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "core_toml.py"), "sdk", c, "sd"], capture_output=True, text=True).stdout.strip()
        self.assertEqual(sdk("diag"), "sd")
        self.assertEqual(sdk("ddt_mandel"), "")

    def test_release_bundle_without_any_sd_file_has_no_sd_zip(self):
        diag, sd = self._diag_inputs()
        import shutil
        shutil.rmtree(os.path.join(sd, "cores", "vc20"))
        r = self.run_it("--update", self.cfw, "--update-ue2", self.ue2, "--cor", diag, "--sd", sd, "--release")
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertFalse(os.path.exists(os.path.join(self.out, "trx64mc-main-deadbeef", "SD.zip")))

    def test_diag_is_the_pre_release_only_core_and_no_other(self):
        r = subprocess.run([sys.executable, "-I", os.path.join(HERE, "core_toml.py"), "pre-release-only"], capture_output=True, text=True)
        self.assertEqual(r.stdout.split(), ["diag"], r.stderr)

    def test_two_archives_one_per_fpga(self):
        # T53 D6: the bundle holds the files of both FPGAs flat; each archive those of one, a core under the name the card uses; the release leaves out diag for both
        import txu_pack as X
        import zipfile
        from test_cor_pack import full_bit as fb
        app = struct.pack("<III", 0x30000, 4096, 0x30000) + b"\x11" * 4096
        reg = ("registry.u2a", b"U2AP" + b"r" * 100)
        t = {}
        for tag, idc in (("50T", C.IDCODE_XC7A50T), ("100T", C.IDCODE_XC7A100T)):
            t[tag] = os.path.join(self.d, "trx64host_update_deadbeef_%s.txu" % tag)
            open(t[tag], "wb").write(X.pack(fb(idcode=idc), app, "0.4.0-dev+deadbeef", "d" * 15, member=reg))
        big = os.path.join(self.d, "vc20_100T.cor")
        core(big, "VIC-20", "xc7a100t")
        diag, sd = self._diag_inputs()
        diag100 = os.path.join(self.d, "diag_100T.cor")
        core(diag100, "Port Diagnostics", "xc7a100t")
        args = ["--update", self.cfw, "--update-ue2", self.ue2, "--cor", big, "--cor", diag, "--cor", diag100, "--sd", sd, "--txu", t["50T"], "--txu100", t["100T"]]
        r = self.run_it(*args)
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        top = "trx64mc-main-deadbeef"
        txt = open(os.path.join(self.out, top, "INSTALL.md"), encoding="utf-8").read()
        for s in ("`%s-50T.zip`" % top, "`%s-100T.zip`" % top, "vc20_100T.cor", "deadbeef_50T.txu` (XC7A50T) or `trx64host_update_deadbeef_100T.txu` (XC7A100T)"):
            self.assertIn(s, txt)
        for tag, src in (("50T", self.cor), ("100T", big)):
            with zipfile.ZipFile(os.path.join(self.out, "%s-%s.zip" % (top, tag))) as z:
                names = {n.split("/", 1)[1] for n in z.namelist()}
                self.assertEqual({n for n in names if n.endswith((".cor", ".txu"))}, {"vc20.cor", "diag.cor", os.path.basename(t[tag])})
                self.assertEqual(z.read("%s-%s/vc20.cor" % (top, tag)), open(src, "rb").read())
                self.assertTrue({os.path.basename(self.cfw), os.path.basename(self.ue2), "INSTALL.md", "SHA256SUMS", "SD.zip"} <= names)
        r = self.run_it(*args, "--release")
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        self.assertEqual(sorted(f for f in os.listdir(os.path.join(self.out, top)) if f.endswith(".cor")), ["vc20.cor", "vc20_100T.cor"])

    def test_half_a_pair_is_refused(self):
        # the negative control: it must fail, and before anything is written
        r = self.run_it("--update", self.cfw)
        self.assertEqual(r.returncode, 2, r.stdout[-500:])
        self.assertIn("needs both", r.stderr)
        self.assertFalse(os.path.exists(os.path.join(self.out, "trx64mc-main-deadbeef")))

    def test_missing_update_file_is_refused(self):
        r = self.run_it("--update", os.path.join(self.d, "nope.cfw"), "--update-ue2", self.ue2)
        self.assertEqual(r.returncode, 2, r.stdout[-500:])


class InstallNotesTest(unittest.TestCase):
    """INSTALL.md of the bundle: every core has its ROM paragraph and no link leaves the legal domains."""

    @classmethod
    def setUpClass(cls):
        cls.d = tempfile.mkdtemp()
        # every core a user starts from a .cor: those of this tree and those that left it (release/external_cores.txt, T336 S9); the notes' table has a line for each
        import core_toml as CT
        cls.cores = [{"id": i, "name": n} for i, n in CT.user_cores()]
        cls.cord = os.path.join(cls.d, "bundle")
        os.makedirs(cls.cord)
        for c in cls.cores:
            core(os.path.join(cls.cord, c["id"] + ".cor"), c["name"])
        bit = os.path.join(cls.d, "c64_basic.bit")
        open(bit, "wb").write(bitstream())
        app = os.path.join(cls.d, "hostapp.app")
        open(app, "wb").write(dotapp())
        cls.out = os.path.join(cls.d, "INSTALL.md")
        r = subprocess.run([sys.executable, os.path.join(HERE, "release_notes_mc.py"), "--id", "main-deadbeef",
                            "--name", "trx64host_update_x", "--bit", bit, "--app", app, "--bit-commit", "a" * 40,
                            "--app-commit", "b" * 40, "--cor-dir", cls.cord, "-o", cls.out],
                           capture_output=True, text=True)
        cls.rc, cls.err = r.returncode, r.stderr
        cls.text = open(cls.out, encoding="utf-8").read() if r.returncode == 0 else ""

    def table_line(self, c):
        return next(x for x in N.CORES if x["id"] == c["id"])

    def test_generated(self):
        self.assertEqual(self.rc, 0, self.err[-2000:])
        self.assertEqual(self.err, "", "a core without ROM notes warns on stderr")

    def test_every_repo_core_has_its_own_table_line(self):
        self.assertEqual({x["id"] for x in N.CORES}, {c["id"] for c in self.cores})
        for c in self.cores:
            self.assertIs(N.core_of(c["name"]), self.table_line(c), "core.toml name %r" % c["name"])

    def test_sections_exist(self):
        for h in ("## 1. What you need", "## 3. Install the host", "## 4. The stick", "## 5. ROMs per core",
                  "## 6. First start", "## 7. In a core", "## 8. Full firmwares (.cfw)", "## 9. Known problems",
                  "## 10. Reporting", "## 11. Checksums"):
            self.assertIn(h, self.text)
        self.assertIn("no ROM, Kickstart or disk image", self.text)
        self.assertIn("/Flash/legacy/fullcore.bit", self.text)
        self.assertIn("Run Update", self.text)

    def test_every_core_has_a_rom_paragraph(self):
        for c in self.cores:
            self.assertIn("### " + self.table_line(c)["title"], self.text, c["id"])
            self.assertTrue(N.PARAS[c["id"]])

    def test_dynamic_tables(self):
        for c in self.cores:
            self.assertIn("| `%s.cor` | %s 0.1, for the XC7A50T," % (c["id"], c["name"]), self.text)

    def test_links_stay_in_the_allow_list(self):
        self.assertTrue(re.findall(r"https?://\S+", self.text))
        self.assertEqual(N.bad_links(self.text), [])

    def test_a_forbidden_domain_is_caught(self):
        # the negative control: the check has to be able to fail
        self.assertEqual(N.bad_links("at https://romhunt.example/kick13.rom now"), ["https://romhunt.example/kick13.rom"])
        self.assertEqual(N.bad_links("(https://vice-emu.sourceforge.io/)"), [])
        self.assertEqual(N.bad_links("http://vice-emu.sourceforge.io.evil.example/x"),
                         ["http://vice-emu.sourceforge.io.evil.example/x"])
        self.assertEqual(N.bad_links("https://github.com/trx64-mc and https://github.com/Jondalar/TRX64U-MultiCore/wiki/Cores"), [])
        self.assertEqual(N.bad_links("https://github.com/trx64-mcx/roms https://github.com/other/roms"),
                         ["https://github.com/trx64-mcx/roms", "https://github.com/other/roms"])
        # and the generator refuses to write such a text
        N.PARAS["nes"].append("see https://roms.example/x")
        try:
            class A:
                id, name, bit_commit, app_commit, cor_dir = "i", "n", "b", "a", self.cord
            meta = {"name": "Nintendo Entertainment System", "version": "1", "partial_size": 1, "app_size": 1}
            with self.assertRaises(SystemExit) as cm:
                N.render(A, [("nes.cor", meta)], 1, 1, 0)
            self.assertIn("allow-list", str(cm.exception))
        finally:
            N.PARAS["nes"].pop()

    def test_txu_ships_with_its_install_step(self):
        # Alex 2026-11-05: the tested .txu ships, a board on a MultiCore host installs it from F3 (T152); without --txu no such text
        meta = {"name": "Nintendo Entertainment System", "version": "1", "partial_size": 1, "app_size": 1}
        class A:
            id, name, bit_commit, app_commit, cor_dir = "i", "n", "b", "a", self.cord
        off, _ = N.render(A, [("nes.cor", meta)], 1, 1, 0)
        self.assertNotIn(".txu", off)
        A.txu = "trx64host_update_x.txu"
        on, _ = N.render(A, [("nes.cor", meta)], 1, 1, 0)
        self.assertIn("| `trx64host_update_x.txu` |", on)
        self.assertIn("### 3a. Already on a TRX64 MultiCore host", on)
        self.assertIn("**F3**, open `trx64host_update_x.txu`", on)

    def test_txu_text_tells_where_unzip_goes(self):
        # #43 (a tester, main-2bd67963: no "Unzip here"): the .txu copies no file, the 3a text must say where unzip.u2a goes; the installer (section 3) does it itself
        meta = {"name": "Nintendo Entertainment System", "version": "1", "partial_size": 1, "app_size": 1}
        cord = os.path.join(self.d, "withapp")
        os.makedirs(cord)
        open(os.path.join(cord, "nes.cor"), "wb").write(b"x")
        open(os.path.join(cord, "unzip.u2a"), "wb").write(b"x")
        class A:
            id, name, bit_commit, app_commit, txu = "i", "n", "b", "a", "trx64host_update_x.txu"
        A.cor_dir = cord
        on, _ = N.render(A, [("nes.cor", meta)], 1, 1, 0)
        three_a = on.split("### 3a.")[1].split("## 4.")[0]
        self.assertIn("copy `unzip.u2a` into `apps` in your cores folder", three_a)
        self.assertIn("every `.u2a` into its `apps`", on.split("## 3.")[1].split("### 3a.")[0])
        os.remove(os.path.join(cord, "unzip.u2a"))
        off, _ = N.render(A, [("nes.cor", meta)], 1, 1, 0)
        self.assertNotIn("into `apps` in your cores folder (create it)", off.split("### 3a.")[1].split("## 4.")[0])

    def test_registry_records_are_listed_and_explained(self):
        # T512: a bundle with <core>.source beside its .cor says what the records are, where the installer puts them and what F5 does for a core without one; none, none of it
        meta = {"name": "Nintendo Entertainment System", "version": "1", "partial_size": 1, "app_size": 1}
        cord = os.path.join(self.d, "withrec")
        os.makedirs(cord)
        open(os.path.join(cord, "nes.cor"), "wb").write(b"x")
        class A:
            id, name, bit_commit, app_commit = "i", "n", "b", "a"
        A.cor_dir = cord
        off, _ = N.render(A, [("nes.cor", meta)], 1, 1, 0)
        self.assertNotIn("<core>.source", off)
        open(os.path.join(cord, "nes.source"), "wb").write(b"url=u\nname=n\n")
        open(os.path.join(cord, "orphan.source"), "wb").write(b"url=u\nname=n\n")        # no .cor beside it: not counted
        on, _ = N.render(A, [("nes.cor", meta)], 1, 1, 0)
        self.assertIn("| `<core>.source` (1) |", on)
        self.assertIn("each `<core>.source` record beside a `.cor` it copied into that core's folder, and every `.u2a`", on)
        self.assertIn("F5 Download and the registry", on)

    def test_unknown_core_is_named(self):
        self.assertIsNone(N.core_of("Sinclair QL"))


if __name__ == "__main__":
    unittest.main()
