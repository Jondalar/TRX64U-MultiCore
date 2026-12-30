#!/usr/bin/env python3
"""T321 M3: the surface of tools/cor_pack.py and tools/descrec.py that the registry (trx64-mc/registry) runs from every SDK release, on the real files.
The registry lists it at the top of its tools/sdkchild.py; its .cor check, the reading of a .txu (its vendored copy of tools/txu_pack.py) and its tests'
writers read nothing else of the SDK. A change here that breaks one of these is red in lint (group sdk) before an SDK release carries it to the registry.
Change both sides together.

  cor_pack.descrec, cor_pack.libtab   the modules cor_pack imports, beside it
  descrec.HOST_TOML_A                 the path of the host.toml descrec reads (gateware/host.toml in the SDK package)
  cor_pack.BIT_MAGIC                  bytes, the start of a .bit header
  cor_pack.IDCODE_XC7A50T             int; parse (parse_large) and pack_large read this module global at call time: the registry sets it to the part's IDCODE
  cor_pack.IDCODE_XC7A100T            int, the other part (T53 D6)
  cor_pack.PARTS                      {manifest `fpga`: (IDCODE, address of the application in that part's flash)}, "xc7a50t" and "xc7a100t"
  cor_pack.IDCODE_MASK                int
  cor_pack.parse(blob)                a 2-tuple (manifest dict, records); a large core's manifest: kind == KIND_LARGE, str id, name, version, idcode (8 lower-case
                                      hex digits), fpga; JSON-serialisable; a refused file raises CorError
  cor_pack.KIND_LARGE, cor_pack.CorError
  cor_pack.scan_config(data)          (idcode or None, axss or None)
  cor_pack.descrec.parse_desc(recs[6])  a dict of the description, record 6 of cor_pack.parse's records; `rom` a list and `romset` a dict, each absent
                                      without one (T394 D11: the registry counts the ROM rows)
  cor_pack.pack_large(cid, name, version, bit, app, fpga=, desc=, pre=, post=)   bytes
  the container the registry reads itself (its tools/corhooks.py): b"TRXCOR01", u32 length, records (u32 type, u32 length, bytes) in rising order; record 1
  the manifest first, 9 the pre hook, 10 the post hook, announced as pre_size, pre_sha256, post_size, post_sha256

  python3 -I tools/test_registry_contract.py
"""
import hashlib
import inspect
import json
import os
import struct
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import cor_pack as C  # noqa: E402
import descrec  # noqa: E402
import libtab  # noqa: E402
import test_cor_pack as TC  # noqa: E402

T50, T100 = 0x0362C093, 0x03631093
APP = bytes((i * 7 + 3) & 0xFF for i in range(4096))
PRE = b'[[step]]\ndo = "mkdir"\npath = "roms"\n'
POST = b'[[step]]\ndo = "ask"\ntext = "x"\n'


def records(blob):
    """[(type, bytes)] of the container, read as the registry's corhooks.split reads it."""
    assert blob[:8] == b"TRXCOR01" and struct.unpack("<I", blob[8:12])[0] == len(blob) - 12
    out, p, last = [], 12, 0
    while p < len(blob):
        t, n = struct.unpack("<II", blob[p:p + 8])
        p += 8
        assert t > last and p + n <= len(blob)
        out.append((t, blob[p:p + n]))
        last, p = t, p + n
    return out


class RegistryContract(unittest.TestCase):
    def test_the_modules_and_constants(self):
        self.assertIs(C.descrec, descrec)
        self.assertIs(C.libtab, libtab)
        for m in (C, C.descrec, C.libtab):
            self.assertEqual(os.path.dirname(os.path.abspath(m.__file__)), HERE)
        self.assertEqual((C.IDCODE_XC7A50T, C.IDCODE_XC7A100T), (T50, T100))
        self.assertEqual({k: v[0] for k, v in C.PARTS.items()}, {"xc7a50t": T50, "xc7a100t": T100})
        self.assertIsInstance(descrec.HOST_TOML_A, str)
        self.assertTrue(os.path.isfile(descrec.HOST_TOML_A), descrec.HOST_TOML_A)
        self.assertEqual(os.path.basename(descrec.HOST_TOML_A), "host.toml")
        self.assertIsInstance(C.BIT_MAGIC, bytes)
        self.assertIsInstance(C.BIT_MAGIC.hex(), str)
        for k in ("IDCODE_XC7A50T", "IDCODE_MASK"):
            self.assertIsInstance(getattr(C, k), int, k)
        self.assertEqual(C.IDCODE_XC7A50T, T50)
        self.assertIsInstance(C.KIND_LARGE, str)
        self.assertTrue(issubclass(C.CorError, Exception))
        params = inspect.signature(C.pack_large).parameters
        self.assertEqual(list(params)[:5], ["cid", "name", "version", "bit", "app"])
        for k in ("fpga", "desc", "pre", "post"):
            self.assertIn(k, params)
        print("PASS T321 M3: cor_pack.descrec, cor_pack.libtab, descrec.HOST_TOML_A, BIT_MAGIC, IDCODE_XC7A50T, IDCODE_MASK, KIND_LARGE, CorError and "
              "pack_large(cid, name, version, bit, app, fpga=, desc=, pre=, post=) are what the registry reads")

    def test_pack_large_and_parse_a_50t_core_with_hooks(self):
        blob = C.pack_large("demo", "Demo", "1.0.0", TC.full_bit(T50), APP, fpga="xc7a50t", desc=None, pre=PRE, post=POST)
        self.assertIsInstance(blob, bytes)
        got = C.parse(blob)
        self.assertIsInstance(got, tuple)
        self.assertEqual(len(got), 2)
        m = got[0]
        self.assertIsInstance(m, dict)
        self.assertEqual(m["kind"], C.KIND_LARGE)
        self.assertEqual((m["id"], m["name"], m["version"], m["idcode"], m["fpga"]), ("demo", "Demo", "1.0.0", "%08x" % T50, "xc7a50t"))
        json.dumps(m)
        recs = records(blob)
        self.assertEqual(recs[0][0], 1)
        self.assertEqual(json.loads(recs[0][1])["id"], "demo")
        hooks = {t: b for t, b in recs if t in (9, 10)}
        self.assertEqual(hooks, {9: PRE, 10: POST})
        self.assertEqual((m["pre_size"], m["pre_sha256"], m["post_size"], m["post_sha256"]),
                         (len(PRE), hashlib.sha256(PRE).hexdigest(), len(POST), hashlib.sha256(POST).hexdigest()))
        bad = bytearray(blob)
        bad[-5] ^= 0xFF
        with self.assertRaises(C.CorError):
            C.parse(bytes(bad))
        print("PASS T321 M3: pack_large and parse give a 2-tuple whose manifest has kind, id, name, version, idcode, fpga (JSON); the container holds the "
              "manifest first and the hooks as records 9 and 10 with pre_/post_size and _sha256; a damaged file raises CorError")

    def test_part_of_a_core(self):
        """T53, T239.4.4 P4: cor_pack knows both parts. The registry's tools/corcheck.py still sets IDCODE_XC7A50T to the entry's part for its call (its workaround from the
        time before) and compares the manifest's IDCODE with the part itself: both have to go on working."""
        bit = TC.full_bit(T100)
        with self.assertRaises(C.CorError):
            C.pack_large("demo", "Demo", "1.0.0", bit, APP, fpga="xc7a50t")
        blob = C.pack_large("demo", "Demo", "1.0.0", bit, APP, fpga="xc7a100t", desc=None, pre=None, post=None)
        m, _ = C.parse(blob)
        self.assertEqual((m["idcode"], m["fpga"]), ("%08x" % T100, "xc7a100t"))
        saved = C.IDCODE_XC7A50T
        try:
            C.IDCODE_XC7A50T = T100             # what the registry's child does for a 100T entry
            m2, _ = C.parse(blob)
        finally:
            C.IDCODE_XC7A50T = saved
        self.assertEqual(m2, m)
        print("PASS T321 M3: pack_large and parse know both parts; the registry's constant for the call changes nothing")

    def test_parse_desc_of_the_records_gives_the_rom_rows(self):
        golden = os.path.join(os.path.dirname(HERE), "tests", "coreapp", "golden")
        seen = set()
        for f in ("desc_romsums.toml", "desc_sections.toml"):
            with open(os.path.join(golden, f), encoding="utf-8") as h:
                doc = descrec.toml_loads(h.read())
            blob = C.pack_large("demo", doc["core"]["name"], "1.0.0", TC.full_bit(T50), APP, fpga="xc7a50t", desc=descrec.compile_desc(doc))
            d = C.descrec.parse_desc(C.parse(blob)[1][6])
            self.assertIsInstance(d, dict)
            self.assertEqual(len(d.get("rom") or []), len(doc.get("rom", [])), f)
            self.assertEqual("romset" in d, "romset" in doc, f)
            seen |= {k for k in ("rom", "romset") if k in d}
            if "romset" in d:
                self.assertIsInstance(d["romset"], dict)
        self.assertEqual(seen, {"rom", "romset"})
        print("PASS T394 D11: descrec.parse_desc of record 6 gives `rom` as a list and `romset` as a dict, absent without one")

    def test_scan_config(self):
        got = C.scan_config(TC.full_bit(T100, axss=0x553525D3))         # the registry passes a whole .bit (the host part of a .txu)
        self.assertIsInstance(got, tuple)
        self.assertEqual(got, (T100, 0x553525D3))
        self.assertEqual(C.scan_config(TC.full_bit(T50, axss=None)), (T50, None))
        with self.assertRaises(C.CorError):
            C.scan_config(b"\x00" * 64)
        print("PASS T321 M3: scan_config gives (idcode, axss) of a .bit, None for a missing AXSS word, CorError without a sync word")


if __name__ == "__main__":
    unittest.main()
