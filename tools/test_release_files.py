#!/usr/bin/env python3
"""tools/release_files.py: what a host release holds and what each archive holds. Made-up files.   python3 tools/test_release_files.py"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import release_files as R  # noqa: E402

V = "1.2.3"
U2A = ("registry.u2a", "netdrives.u2a", "trex_crt.u2a", "unzip.u2a")


class ReleaseFilesTest(unittest.TestCase):
    def setUp(self):
        names = ["trx64host_update_%s%s" % (V, x) for x in (".ue2", ".cfw", "_50T.txu", "_100T.txu")] + ["hostrecovery.bin", "ROMS.txt", "trx64u.cor", "SHA256SUMS", "INSTALL.md"] + list(U2A)
        self.src = {n: n.encode() for n in names}
        self.part_of = R.Z.part_of_cor
        R.Z.part_of_cor = lambda n, b: b.decode()

    def tearDown(self):
        R.Z.part_of_cor = self.part_of

    def test_loose_files_have_no_core_and_the_new_installer_name(self):
        loose, v = R.loose_files(self.src)
        self.assertEqual(v, V)
        self.assertEqual(sorted(loose), sorted(["TRX64-MC-Install-1.2.3.ue2", "TRX64-MC-Install-1.2.3.cfw", "trx64host_update_1.2.3_50T.txu", "trx64host_update_1.2.3_100T.txu",
                                                "hostrecovery.bin", "ROMS.txt"] + list(U2A)))
        self.assertEqual(loose["TRX64-MC-Install-1.2.3.ue2"], b"trx64host_update_1.2.3.ue2")       # the same bytes under the new name

    def test_an_archive_holds_the_installer_and_the_diag_core_of_its_fpga(self):
        loose, _ = R.loose_files(self.src)
        diag = {"diag.cor": b"50T", "diag_100T.cor": b"100T"}
        for part in ("50T", "100T"):
            a = R.archive(loose, b"guide", diag, b"sd", part)
            self.assertEqual(sorted(a), sorted(["TRX64-MC-Install-1.2.3.ue2", "TRX64-MC-Install-1.2.3.cfw", "hostrecovery.bin", "INSTALL.md", "diag.cor", "SD.zip", "SHA256SUMS"] + list(U2A)))
            self.assertEqual(a["diag.cor"], part.encode())
        with self.assertRaises(SystemExit):
            R.archive(loose, b"guide", {"diag.cor": b"100T", "diag_100T.cor": b"50T"}, b"sd", "50T")

    def test_a_missing_file_or_a_build_without_a_version_is_refused(self):
        with self.assertRaises(SystemExit):
            R.loose_files({n: b for n, b in self.src.items() if n != "unzip.u2a"})
        with self.assertRaises(SystemExit):
            R.loose_files({"trx64host_update_deadbeef_20261230.ue2": b""})


if __name__ == "__main__":
    unittest.main()
