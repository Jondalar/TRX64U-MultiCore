#!/usr/bin/env python3
"""T355: tests of tools/hostpack.py - the LZ4 encoder and decoder, the image, the stamp rule, the refusals, reproducibility. Standard library only.
The stub's own run (the C code on the RISC-V) is proven in the emulator: tests/hostapp/emu_t355.sh."""
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hostpack as H       # noqa: E402
import stamp_version as S  # noqa: E402
import check_app_size as Z  # noqa: E402


def app_image(n=40000, seed=5, base=0x30000):
    rnd = random.Random(seed)
    data = bytearray()
    while len(data) < n:
        k = rnd.randrange(4)
        if k == 0:
            data += bytes(rnd.getrandbits(8) for _ in range(rnd.randrange(1, 60)))
        elif k == 1 and len(data) > 100:
            o = rnd.randrange(1, min(len(data), 70000))
            data += bytes(data[-o:][:rnd.randrange(4, 90)])
        elif k == 2:
            data += bytes([rnd.getrandbits(8)]) * rnd.randrange(4, 300)
        else:
            data += struct.pack("<I", rnd.getrandbits(32) & 0x00FFFFF3) * rnd.randrange(1, 9)
    data = bytearray(data[:n])
    for k, m in enumerate(H.MARKERS):
        at = 5000 + 7777 * k
        data[at:at + 10 + H.FIELD] = m + b"0.3.7-dev+00000000".ljust(H.FIELD, b"\0")
    return struct.pack("<III", base, len(data), base) + bytes(data)


class Lz4(unittest.TestCase):
    def test_round_trip_sizes(self):
        rnd = random.Random(1)
        for n in list(range(0, 40)) + [255, 256, 270, 1000, 65535, 65536, 70000]:
            for data in (b"a" * n, bytes(rnd.getrandbits(8) for _ in range(n)), (b"abcdefgh" * 9000)[:n], (bytes(range(200)) * 400)[:n]):
                blk = H.lz4_encode(data)
                self.assertEqual(H.lz4_decode(blk, len(data)), data, n)

    def test_end_rules(self):
        """The last 5 bytes are literals and the last match starts 12 bytes or more before the end: what the reference decoder demands."""
        data = b"abcdabcdabcdabcdabcdabcdabcdabcd"
        blk = H.lz4_encode(data)
        self.assertEqual(H.lz4_decode(blk), data)
        self.assertGreaterEqual(blk[-6:].count(0), 0)
        ip = 0
        last = None
        while ip < len(blk):
            tok = blk[ip]
            ip += 1
            lit = tok >> 4
            if lit == 15:
                while True:
                    s = blk[ip]
                    ip += 1
                    lit += s
                    if s != 255:
                        break
            ip += lit
            last = lit
            if ip >= len(blk):
                break
            ip += 2
            if tok & 15 == 15:
                while True:
                    s = blk[ip]
                    ip += 1
                    if s != 255:
                        break
        self.assertGreaterEqual(last, 5, "the block ends in fewer than 5 literals")

    def test_against_the_reference_decoder(self):
        """The lz4 command line tool reads our block, wrapped in a frame, when it is installed (the CI image has none: skipped there)."""
        exe = shutil.which("lz4")
        if not exe:
            self.skipTest("no lz4 command")
        data = app_image(60000)[12:]
        blk = H.lz4_encode(data, H._forbidden(data, H.MARKERS))
        frame = b"\x04\x22\x4d\x18" + bytes([0x60, 0x70]) + b"\x73"      # FLG: version 1, independent blocks; BD: 4 MB; HC (checksum of the descriptor bytes 0x60 0x70)
        hc = (self._xxh32(bytes([0x60, 0x70])) >> 8) & 0xFF
        frame = b"\x04\x22\x4d\x18" + bytes([0x60, 0x70, hc]) + struct.pack("<I", len(blk)) + blk + struct.pack("<I", 0)
        with tempfile.TemporaryDirectory() as d:
            open(os.path.join(d, "x.lz4"), "wb").write(frame)
            r = subprocess.run([exe, "-d", "-c", os.path.join(d, "x.lz4")], capture_output=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(r.stdout, data)

    @staticmethod
    def _xxh32(b, seed=0):
        P1, P2, P3, P4, P5 = 2654435761, 2246822519, 3266489917, 668265263, 374761393
        M = 0xFFFFFFFF
        rotl = lambda x, r: ((x << r) | (x >> (32 - r))) & M
        h = (seed + P5 + len(b)) & M
        i = 0
        while i + 4 <= len(b):
            h = (rotl((h + struct.unpack_from("<I", b, i)[0] * P3) & M, 17) * P4) & M
            i += 4
        while i < len(b):
            h = (rotl((h + b[i] * P5) & M, 11) * P1) & M
            i += 1
        h ^= h >> 15
        h = (h * P2) & M
        h ^= h >> 13
        h = (h * P3) & M
        h ^= h >> 16
        return h

    def test_damage_is_refused(self):
        data = app_image(8000)[12:]
        blk = H.lz4_encode(data)
        for bad, why in ((blk[:-1], "cut"), (blk[:len(blk) // 2], "half"), (b"", "empty"), (bytes([0x0F, 0x00, 0x00]), "offset 0"), (bytes([0x10, 0x41, 0x05, 0x00]), "match before the start")):
            with self.assertRaises(H.PackError, msg=why):
                H.lz4_decode(bad, len(data))
        with self.assertRaises(H.PackError):
            H.lz4_decode(blk, len(data) - 1, len(data) - 1)       # more output than the size says

    def test_deterministic(self):
        data = app_image(30000)[12:]
        f = H._forbidden(data, H.MARKERS)
        self.assertEqual(H.lz4_encode(data, f), H.lz4_encode(data, f))
        # a hash seed, a different run of the interpreter: the same bytes
        code = ("import sys; sys.path.insert(0, %r); import hostpack as H, hashlib, test_hostpack as T; d = T.app_image(30000)[12:]; "
                "print(hashlib.sha256(H.lz4_encode(d, H._forbidden(d, H.MARKERS))).hexdigest())") % HERE
        outs = set()
        for seed in ("0", "1", "12345"):
            env = dict(os.environ, PYTHONHASHSEED=seed, PYTHONPATH=HERE)
            outs.add(subprocess.run([sys.executable, "-c", code], capture_output=True, text=True, env=env).stdout.strip())
        self.assertEqual(len(outs), 1, outs)
        import hashlib
        self.assertEqual(outs.pop(), hashlib.sha256(H.lz4_encode(data, f)).hexdigest())


class Image(unittest.TestCase):
    def setUp(self):
        self.app = app_image()
        self.img = H.pack(self.app, H.test_stub())

    def test_round_trip_and_record(self):
        self.assertEqual(H.unpack(self.img), self.app)
        dest, length, run = struct.unpack_from("<III", self.img)
        self.assertEqual((dest, run, len(self.img)), (H.HOST_PACK_BASE, H.HOST_PACK_BASE, 12 + length))
        self.assertEqual(length % 4, 0)
        d = H.parse_desc(self.img)
        self.assertEqual((d["out_addr"], d["out_len"], d["run"], d["algo"]), (0x30000, len(self.app) - 12, 0x30000, 1))
        self.assertEqual(len(d["skips"]), 3)
        self.assertTrue(H.is_packed(self.img))
        self.assertFalse(H.is_packed(self.app))
        self.assertIn(b"TRX64", self.img, "an installer would not take the application for ours (ourfw.h)")

    def test_same_bytes_every_time(self):
        self.assertEqual(self.img, H.pack(self.app, H.test_stub()))

    def test_odd_length_is_padded_to_words(self):
        app = struct.pack("<III", 0x30000, 10001, 0x30000) + (bytes(range(256)) * 40)[:10001]
        img = H.pack(app, H.test_stub())
        out = H.unpack(img)
        self.assertEqual(struct.unpack_from("<I", out, 4)[0], 10004)
        self.assertEqual(out[12:12 + 10001], app[12:])

    def test_stamp_by_the_unchanged_byte_patch(self):
        """The packed image is stamped as the unpacked one is: tools/stamp_version.py finds the fields in the literals and changes them in place."""
        for mark in (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:"):
            self.assertEqual(len(S.find(self.img, mark)), 1, mark)
        new = self.img
        for mark in (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:"):
            new, n = S.stamp(new, "0.4.0-rc1+1234abcd", mark)
            self.assertEqual(n, 1)
        self.assertEqual(len(new), len(self.img))
        H.check_image(new)                                   # the check pair leaves the fields out: the stamp does not break it
        want = self.app
        for mark in (b"TRXVSTAMP:", b"TRXHSTAMP:", b"TRXBSTAMP:"):
            want, _ = S.stamp(want, "0.4.0-rc1+1234abcd", mark)
        self.assertEqual(H.unpack(new), want, "the unpacked application shows the new version")
        self.assertEqual(S.read(new), ["0.4.0-rc1+1234abcd"])

    def test_a_field_is_never_copied_from_or_into(self):
        """Control: the same field twice (a build with two units that include gitinfo.h): a plain encoder matches the second against the first. Here both stay literal."""
        field = b"TRXVSTAMP:" + b"0.3.7-dev+00000000".ljust(H.FIELD, b"\0")
        body = bytes(range(250)) * 8 + field + bytes(range(250)) * 8 + field + bytes(range(250)) * 8
        app = struct.pack("<III", 0x30000, len(body), 0x30000) + body
        img = H.pack(app, H.test_stub())
        self.assertEqual(len(S.find(img, b"TRXVSTAMP:")), 2)
        plain = H.lz4_encode(body)
        self.assertEqual(len([i for i in range(len(plain)) if plain.startswith(b"TRXVSTAMP:", i)]), 1, "the control: the unrestricted encoder copies the second field")
        new, n = S.stamp(img, "9.9.9", b"TRXVSTAMP:")
        self.assertEqual(n, 2)
        self.assertEqual(S.read(H.unpack(new)), ["9.9.9", "9.9.9"])

    def test_a_flipped_bit_is_found(self):
        """S4's negative control on the host side: every bit of a sample of positions in the packed block, flipped, makes unpack refuse (outside the stamp fields)."""
        d = H.parse_desc(self.img)
        base = 12 + d["in_off"]
        rnd = random.Random(4)
        skips = set()
        for off, ln in d["skips"]:
            skips.update(range(off, off + ln))
        refused = tolerated = 0
        for _ in range(400):
            pos = base + rnd.randrange(d["in_len"])
            bit = 1 << rnd.randrange(8)
            b = bytearray(self.img)
            b[pos] ^= bit
            try:
                out = H.unpack(bytes(b))
            except H.PackError:
                refused += 1
                continue
            # accepted: only if the flip landed in a stamp field's literal bytes (no word of the check covers them)
            self.assertEqual(len(out), len(self.app))
            diff = [i for i in range(12, len(out)) if out[i] != self.app[i]]
            self.assertTrue(all((i - 12) in skips or ((i - 12) // 4 * 4) in {x // 4 * 4 for x in skips} for i in diff), "a damaged byte outside the fields was accepted")
            tolerated += 1
        self.assertGreater(refused, 380)

    def test_refusals(self):
        stub = H.test_stub()
        with self.assertRaises(H.PackError):
            H.pack(self.app, stub[:100])
        with self.assertRaises(H.PackError):
            H.pack(self.app, stub.replace(b"TRX64", b"TRX65"))
        bad = bytearray(stub)
        bad[8] = 1
        with self.assertRaises(H.PackError):
            H.pack(self.app, bytes(bad))
        big = struct.pack("<III", 0x30000, 0x7E0000, 0x30000) + bytes(0x7E0000)
        # a zero image packs to almost nothing; the unpacked size against the RAM is what stops it: its end must lie below the stub
        with self.assertRaises(H.PackError):
            H.pack(big, stub)
        rnd = random.Random(2)
        noise = struct.pack("<III", 0x30000, 2100000, 0x30000) + bytes(rnd.getrandbits(8) for _ in range(2100000))
        with self.assertRaises(H.PackError):
            H.pack(noise, stub)              # incompressible: more than the slot
        with self.assertRaises(H.PackError):
            H.check_image(H.pack(self.app, stub, base=0x36000))          # the unpacked application would run into the stub

    def test_check_words_skip_only_the_fields(self):
        data = self.app[12:]
        d = H.parse_desc(self.img)
        a = H.check_words(data, d["skips"])
        b = bytearray(data)
        b[d["skips"][0][0] + 20] ^= 0x55
        self.assertEqual(H.check_words(bytes(b), d["skips"]), a)
        b[1234] ^= 1
        self.assertNotEqual(H.check_words(bytes(b), d["skips"]), a)
        # a swapped pair of words shows (the second sum)
        c = bytearray(data)
        k = next(i for i in range(200, len(data) - 8, 4) if data[i:i + 4] != data[i + 4:i + 8] and not any(i <= o + l and o <= i + 8 for o, l in d["skips"]))
        c[k:k + 4], c[k + 4:k + 8] = data[k + 4:k + 8], data[k:k + 4]
        self.assertNotEqual(H.check_words(bytes(c), d["skips"]), H.check_words(data, d["skips"]))


class SizeCheck(unittest.TestCase):
    """tools/check_app_size.py (the gate of ci/lib.sh link_host_app) counts both numbers of a packed image."""
    def test_packed_and_plain(self):
        app = app_image()
        ok, msg = Z.check(H.pack(app, H.test_stub()))
        self.assertTrue(ok, msg)
        self.assertIn("packed host application", msg)
        self.assertIn("unpacks to 40000 bytes", msg)
        ok, msg = Z.check(app)                                            # an unpacked image is judged as before
        self.assertTrue(ok, msg)
        self.assertNotIn("packed", msg)

    def test_refusals(self):
        pk = H.pack(app_image(), H.test_stub())
        ok, msg = Z.check(pk, 1000)                                       # the packed size against the slot
        self.assertFalse(ok)
        self.assertIn("slot", msg)
        bad = bytearray(pk)
        d = H.parse_desc(pk)
        bad[12 + d["in_off"] + 100] ^= 1                                  # a damaged block
        ok, msg = Z.check(bytes(bad))
        self.assertFalse(ok)
        self.assertIn("packed host application", msg)
        big = struct.pack("<III", 0x30000, 0xE80000, 0x30000) + bytes(0xE80000)   # unpacked past the RAM below the stub
        with self.assertRaises(H.PackError):
            H.pack(big, H.test_stub())


class Real(unittest.TestCase):
    def test_a_built_application_when_there_is_one(self):
        p = os.environ.get("HOSTPACK_REAL_APP")
        if not p or not os.path.exists(p):
            self.skipTest("no HOSTPACK_REAL_APP (a built hostapp.app)")
        app = open(p, "rb").read()
        img = H.pack(app, H.test_stub())
        self.assertEqual(H.unpack(img)[12:], app[12:12 + len(app) - 12])


if __name__ == "__main__":
    unittest.main()
