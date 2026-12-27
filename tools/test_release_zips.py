#!/usr/bin/env python3
"""tools/release_zips.py under test (T53 D6): one archive per FPGA with the files of that FPGA only, every core as <id>.cor; each way to be wrong is reported.
Made-up cores and updates.   python3 tools/test_release_zips.py"""
import io
import os
import shutil
import struct
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cor_pack as C  # noqa: E402
import release_zips as Z  # noqa: E402
import txu_pack as X  # noqa: E402
from test_cor_pack import full_bit  # noqa: E402

BIT = {"50T": full_bit(frames=60), "100T": full_bit(idcode=C.IDCODE_XC7A100T, frames=70)}
FPGA = {"50T": "xc7a50t", "100T": "xc7a100t"}


def cor(cid, part):
    return C.pack_large(cid, cid.upper(), "1.0.0", BIT[part], b"app" * 100, fpga=FPGA[part])


def txu(part):
    return X.pack(BIT[part], struct.pack("<III", 0x30000, 64, 0x30000) + b"a" * 64, "0.4.0", "0123abc", member=("registry.u2a", b"U2AP" + b"r" * 60))


def sdzip(names):
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        for n in names:
            z.writestr(n, n)
    return b.getvalue()


class ArchiveTest(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.files = {"both.cor": cor("both", "50T"), "both_100T.cor": cor("both", "100T"), "small.cor": cor("small", "50T"),
                      "trx64host_update_0.4.0_50T.txu": txu("50T"), "trx64host_update_0.4.0_100T.txu": txu("100T"), "trx64host_update_0.4.0.cfw": b"both hosts",
                      "both.source": b"url=u\n", "small.source": b"url=u\n", "NOTICE-both": b"n", "NOTICE-small": b"n", "INSTALL.md": b"text", "SHA256SUMS": b"flat",
                      "SD.zip": sdzip(["cores/both/a.txt", "cores/small/b.txt"])}

    def tearDown(self):
        shutil.rmtree(self.d)

    def make(self):
        return [p for p, _ in Z.make(self.files, "0.4.0", self.d)]

    def test_each_archive_has_its_own_files(self):
        a50, a100 = (Z.archive_files(self.files, p) for p in Z.PARTS)
        common = {"trx64host_update_0.4.0.cfw", "INSTALL.md", "SHA256SUMS", "SD.zip", "both.cor", "both.source", "NOTICE-both"}
        self.assertEqual(set(a50), common | {"small.cor", "small.source", "NOTICE-small", "trx64host_update_0.4.0_50T.txu"})
        self.assertEqual(set(a100), common | {"trx64host_update_0.4.0_100T.txu"})
        self.assertEqual((a50["both.cor"], a100["both.cor"]), (self.files["both.cor"], self.files["both_100T.cor"]))
        self.assertIn(b"  both.cor\n", a100["SHA256SUMS"])
        self.assertEqual(zipfile.ZipFile(io.BytesIO(a100["SD.zip"])).namelist(), ["cores/both/a.txt"])          # not the folder of a core that is not in the archive
        self.assertEqual(a50["SD.zip"], self.files["SD.zip"])

    def test_the_names_and_a_whole_archive_passes(self):
        zips = self.make()
        self.assertEqual([os.path.basename(z) for z in zips], ["trx64mc-0.4.0-50T.zip", "trx64mc-0.4.0-100T.zip"])
        self.assertEqual([Z.check_zip(self.files, z) for z in zips], [[], []])

    def test_a_file_whose_name_says_the_other_fpga_is_refused(self):
        for n, part in (("small.cor", "100T"), ("small_100T.cor", "50T")):
            with self.assertRaises(SystemExit):
                Z.archive_files({n: cor("small", part)}, "50T")

    def test_a_missing_another_and_a_changed_file_are_reported(self):
        z50, z100 = self.make()
        with zipfile.ZipFile(z50, "a") as z:
            z.writestr("trx64mc-0.4.0-50T/stray.bin", b"x")
        self.assertEqual(Z.check_zip(self.files, z50), ["trx64mc-0.4.0-50T.zip holds stray.bin, which is not part of it"])
        want = Z.archive_files(self.files, "100T")
        Z.write(z100, {n: b for n, b in want.items() if n != "both.cor"})
        self.assertEqual(Z.check_zip(self.files, z100), ["trx64mc-0.4.0-100T.zip is missing both.cor"])
        Z.write(z100, dict(want, **{"both.cor": self.files["both.cor"]}))          # the core of the other FPGA under the right name
        self.assertEqual(Z.check_zip(self.files, z100), ["trx64mc-0.4.0-100T.zip: both.cor is not the file of the bundle"])
        shutil.copy(z50, os.path.join(self.d, "trx64mc-0.4.0.zip"))
        self.assertIn("neither 50T nor 100T", Z.check_zip(self.files, os.path.join(self.d, "trx64mc-0.4.0.zip"))[0])


if __name__ == "__main__":
    unittest.main()
