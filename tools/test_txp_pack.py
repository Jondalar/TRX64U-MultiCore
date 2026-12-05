#!/usr/bin/env python3
"""Host test for tools/txp_pack.py (T271 S1): a round trip, and every refusal the format section names.

  python3 tools/test_txp_pack.py
"""
import hashlib
import json
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cor_pack as C  # noqa: E402
import test_cor_pack as TC  # noqa: E402
import txp_pack as T  # noqa: E402

APP = bytes((i * 7 + 3) & 0xFF for i in range(5000))
BIT50 = TC.full_bit(0x0362C093, 0x11111111)
BIT100 = TC.full_bit(0x03631093, 0x22222222)


def make(**kw):
    a = dict(name="prkl", version="1.2.1s2p19", author="a", base_product="C64 Ultimate", base_version="1.2.1",
             bits=[BIT50, BIT100], app=APP, esp_version="1.14")
    a.update(kw)
    return T.pack(a["name"], a["version"], a["author"], a["base_product"], a["base_version"], a["bits"], a["app"],
                  a["esp_version"], a.get("esp_tested"), a.get("app_commit"))


def rebuild(blob, **changes):
    """The same file with manifest keys changed (None removes one): the damaged files of the refusals."""
    m, app = T.parse(blob)
    for k, v in changes.items():
        if v is None:
            m.pop(k, None)
        else:
            m[k] = v
    return T._build(m, app)


class PackTest(unittest.TestCase):
    def test_round_trip(self):
        blob = make(app_commit="abc")
        m, app = T.parse(blob)
        self.assertEqual(app, APP)
        self.assertEqual(m["app_sha256"], hashlib.sha256(APP).hexdigest())
        self.assertEqual([b["idcode"] for b in m["bits"]], ["0362c093", "03631093"])
        self.assertEqual(m["bits"][0]["sha256"], hashlib.sha256(BIT50).hexdigest())
        self.assertEqual((m["app_load"], m["app_entry"], m["esp_tested"], m["app_commit"]), (0x30000, 0x30000, "1.14", "abc"))
        self.assertEqual(blob[:8], b"TRXTXP01")

    def test_bytes_stable(self):
        self.assertEqual(make(), make())

    def test_wrong_magic(self):
        with self.assertRaisesRegex(T.TxpError, "magic"):
            T.parse(b"TRXCOR01" + make()[8:])

    def test_app_sha_mismatch(self):
        b = bytearray(make())
        b[-1] ^= 1
        with self.assertRaisesRegex(T.TxpError, "SHA-256"):
            T.parse(bytes(b))

    def test_no_bits(self):
        with self.assertRaisesRegex(T.TxpError, "no bitstream"):
            make(bits=[])
        with self.assertRaisesRegex(T.TxpError, "no bits entry"):
            T.parse(rebuild(make(), bits=None))
        with self.assertRaisesRegex(T.TxpError, "no bits entry"):
            T.parse(rebuild(make(), bits=[]))

    def test_bits_entry_malformed(self):
        with self.assertRaisesRegex(T.TxpError, "idcode"):
            T.parse(rebuild(make(), bits=[{"idcode": "0x0362c093", "sha256": "0" * 64}]))
        with self.assertRaisesRegex(T.TxpError, "sha256"):
            T.parse(rebuild(make(), bits=[{"idcode": "0362c093", "sha256": "AB"}]))

    def test_app_size_not_record_length(self):
        with self.assertRaisesRegex(T.TxpError, "app_size"):
            T.parse(rebuild(make(), app_size=len(APP) + 1))

    def test_load_entry(self):
        with self.assertRaisesRegex(T.TxpError, "load"):
            T.parse(rebuild(make(), app_load=0x40000))
        with self.assertRaisesRegex(T.TxpError, "entry"):
            T.parse(rebuild(make(), app_entry=0x30004))

    def test_unknown_format(self):
        with self.assertRaisesRegex(T.TxpError, "format"):
            T.parse(rebuild(make(), format=2))
        with self.assertRaisesRegex(T.TxpError, "format"):
            T.parse(rebuild(make(), format=None))

    def test_length_field_and_records(self):
        blob = make()
        with self.assertRaisesRegex(T.TxpError, "length field"):
            T.parse(blob[:-1])
        with self.assertRaisesRegex(T.TxpError, "order|missing"):
            body = blob[12:]
            n = struct.unpack("<I", body[4:8])[0]
            T.parse(blob[:8] + struct.pack("<I", len(body) - 8 - n) + body[8 + n:])   # only the app record

    def test_header_app_refused_by_packer(self):
        with self.assertRaisesRegex(T.TxpError, "12-byte header"):
            make(app=struct.pack("<III", 0x30000, len(APP), 0x30000) + APP)

    def test_not_a_full_bitstream(self):
        with self.assertRaises(T.TxpError):
            make(bits=[b"junk" * 100])

    def test_esp_version_form(self):
        with self.assertRaisesRegex(T.TxpError, "major"):
            T.parse(rebuild(make(), esp_version="1.14.2"))
        with self.assertRaisesRegex(T.TxpError, "major"):
            T.parse(rebuild(make(), esp_version="new"))

    def test_key_twice(self):
        blob = make()
        m, app = T.parse(blob)
        man = json.dumps(m, sort_keys=True, separators=(",", ":")).encode()
        man = man[:-1] + b',"name":"other"}'
        body = C.rec(C.T_MANIFEST, man) + C.rec(C.T_APP, app)
        with self.assertRaisesRegex(T.TxpError, "not JSON"):
            T.parse(T.MAGIC + struct.pack("<I", len(body)) + body)

    def test_manifest_text_fields(self):
        with self.assertRaisesRegex(T.TxpError, "name"):
            T.parse(rebuild(make(), name=""))
        with self.assertRaisesRegex(T.TxpError, "esp_version"):
            T.parse(rebuild(make(), esp_version=None))


class RealFileTest(unittest.TestCase):
    """TXP_REAL=<file>: the file an outside author built is accepted (never in the repository)."""

    @unittest.skipUnless(os.environ.get("TXP_REAL"), "no real file given")
    def test_real(self):
        m, app = T.parse(open(os.environ["TXP_REAL"], "rb").read())
        self.assertEqual(m["format"], 1)


if __name__ == "__main__":
    unittest.main()
