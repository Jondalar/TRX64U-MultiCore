#!/usr/bin/env python3
"""tools/check_release_flash.py under test (T53 D6): an installer with the bitstreams of both FPGAs against the two .txu; every way to differ is a FAIL.
Made-up files.   python3 tools/test_check_release_flash.py"""
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import trx_pkg as P  # noqa: E402
import txu_pack as X  # noqa: E402
from test_cor_pack import full_bit  # noqa: E402

A, B = full_bit(frames=200), full_bit(idcode=P.IDCODE_100T, frames=220)
OTHER = full_bit(idcode=P.IDCODE_100T, frames=221)


def app(fill=0x5A):
    return struct.pack("<III", 0x30000, 5000, 0x30000) + bytes([fill]) * 5000


class FlashTest(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.d)

    def w(self, name, data):
        p = os.path.join(self.d, name)
        with open(p, "wb") as f:
            f.write(data)
        return p

    def txu(self, name, bit, a):
        return self.w(name, X.pack(bit, a, "0.4.0", "0123abc", member=("registry.u2a", b"U2AP" + b"r" * 60)))

    def run_it(self, txus, **kw):
        img = bytes(range(256)) * 4 + P.build_blobs(kw.pop("bit", A), app(), "0.4.0", "x", "x", bit2=kw.pop("bit2", B))
        f = self.w("i.ue2", struct.pack("<III", P.RECORD_LOAD, len(img), P.RECORD_LOAD) + img)
        r = subprocess.run([sys.executable, os.path.join(HERE, "check_release_flash.py")] + [x for t in txus for x in ("--txu", t)] + [f], capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr

    def test_both(self):
        t50, t100 = self.txu("a_50T.txu", A, app()), self.txu("a_100T.txu", B, app())
        rc, o = self.run_it([t50, t100])
        self.assertEqual(rc, 0, o)
        self.assertIn("PASS (bitstream of the XC7A100T and the XC7A50T", o)
        self.assertEqual(o.count("fails as it must"), 3, o)                      # a wrong bitstream of each part, a wrong app
        for txus, kw, text in (([t50], {}, "a bitstream for the XC7A100T, and no .txu"),
                               ([t50, t100], {"bit2": b""}, "no bitstream for the XC7A100T"),
                               ([t50, t100], {"bit2": OTHER}, "XC7A100T bitstream"),
                               ([t50, t50], {}, "a second .txu for the XC7A50T"),
                               ([t50, self.txu("b_100T.txu", B, app(0x33))], {}, "its app part is not the one")):
            rc, o = self.run_it(txus, **kw)
            self.assertEqual(rc, 1, o)
            self.assertIn(text, o)


if __name__ == "__main__":
    unittest.main()
