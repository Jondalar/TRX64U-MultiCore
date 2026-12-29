#!/usr/bin/env python3
"""Host test for tools/trx_pkg.py and tools/trx_pkg_check.py: a normal package and a restore bundle
(T49, ADR-0050) built from a synthetic flash, the way update_trx.cc backup_cfw builds it on the board
(trx_pkg.restore_blobs is its host twin), then damaged in the ways the checker has to catch.

  python3 tools/test_trx_pkg.py
"""
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import trx_pkg as P  # noqa: E402
import trx_pkg_check as C  # noqa: E402

PKG_REAL = os.environ.get("TRX_REAL_PKG", "/path/to/.claude/jobs/259f244b/tmp/upd/trx64-integ-m1-49847451/trx64_update.cfw")
CODE = bytes((i * 7) & 0xFF for i in range(0x1000))       # stands in for the updater: it is only copied


def bit_file(axss=None, body_words=2000, idcode=None):
    """A .bit file: the header fields a-e, then sync, optionally the IDCODE and the USR_ACCESS write, then filler."""
    hdr = bytes([0x00, 0x09, 0x0F, 0xF0, 0x0F, 0xF0, 0x0F, 0xF0, 0x0F, 0xF0, 0x00, 0x00, 0x01])
    for key in b"abcd":
        txt = b"x" * 5 + b"\0"
        hdr += bytes([key]) + struct.pack(">H", len(txt)) + txt
    data = struct.pack(">I", 0xFFFFFFFF) + struct.pack(">I", P.SYNC_WORD)
    if idcode is not None:
        data += struct.pack(">I", 0x30000000 | (2 << 27) | (0x0C << 13) | 1) + struct.pack(">I", idcode)
    if axss is not None:
        data += struct.pack(">I", 0x30000000 | (2 << 27) | (P.REG_AXSS << 13) | 1) + struct.pack(">I", axss)
    data += struct.pack(">I", 0x30000000 | (2 << 27) | (P.REG_CMD << 13) | 1) + struct.pack(">I", P.CMD_DESYNC)
    data += bytes((i * 31) & 0xFF for i in range(body_words * 4))
    return hdr + b"e" + struct.pack(">I", len(data)) + data


def raw_image(axss=None, body_words=2000):
    """A raw 7-series image as openFPGALoader writes it: FF padding, bus-width words, sync, config packets, no .bit header."""
    data = b"\xFF" * 16 + bytes([0, 0, 0, 0xBB, 0x11, 0x22, 0, 0x44]) + b"\xFF" * 8 + struct.pack(">I", P.SYNC_WORD)
    if axss is not None:
        data += struct.pack(">I", 0x30000000 | (2 << 27) | (P.REG_AXSS << 13) | 1) + struct.pack(">I", axss)
    data += struct.pack(">I", 0x30000000 | (2 << 27) | (P.REG_CMD << 13) | 1) + struct.pack(">I", P.CMD_DESYNC)
    return data + bytes(((i * 31) & 0xFF) | 1 for i in range(body_words * 4)) + struct.pack(">I", 0x20000000) * 4


def app_file(dlen=0x20000):
    data = bytes((i * 13) & 0xFF for i in range(dlen))
    return struct.pack("<III", 0x30000, dlen, 0x30000) + data


def package(blobs, pre=True):
    rec = struct.pack("<III", P.RECORD_LOAD, len(CODE) + len(blobs), P.RECORD_LOAD) + CODE + blobs
    return (P.PRE_FINGERPRINT + b"U64MK2" + b"\0" * 26 + rec) if pre else rec


def softboot_scan(pkg, flash_bit):
    """apps/softboot/src/softboot.c: find_probe (the flash's first 4096 bytes, 4-aligned), then find_app
    (the app record within 16 bytes behind the bitstream the flash's .bit header describes).
    Returns (bitstream offset, app offset) or None."""
    probe = flash_bit[:4096]
    blen = P.bit_length_from_header(flash_bit[:512])
    at = next((i for i in range(0, len(pkg) - 4096, 4) if pkg[i:i + 4096] == probe), -1)
    if at < 0 or not blen:
        return None
    end = at + blen
    for a in range((end + 3) & ~3, end + 17, 4):
        load, ln, start = struct.unpack_from("<III", pkg, a)
        if load == 0x30000 and 0x10000 <= ln <= 0xA00000 and load <= start < load + ln and a + 12 + ln <= len(pkg):
            return at, a
    return None


def fake_flash(bit, app, part=P.IDCODE_50T):
    f = bytearray(b"\xFF" * 0x1000000)
    at = P.PART_MAP[part]["bit_slot"]
    f[:len(bit)] = bit
    f[at:at + len(app)] = app
    f[P.CFG_ADDR:P.CFG_ADDR + P.CFG_LEN] = bytes((i * 3 + 1) & 0xFF for i in range(P.CFG_LEN))
    return bytes(f)


class T(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.d.cleanup()

    def check(self, data, name="x.cfw", **kw):
        p = os.path.join(self.d.name, name)
        open(p, "wb").write(data)
        return C.check_file(p, kw.get("bit"), kw.get("app"), kw.get("code"), kw.get("rec"))

    def test_recovery_blob_and_guard_record(self):
        """T265 D14: the package carries the recovery slot image; the checker reads it back and names the record the installer writes."""
        import zlib
        bit, app = bit_file(0x12345678), app_file()
        body = struct.pack("<III", 0x01800000, 1001, 0x01800000) + bytes(range(256)) * 4 + b"\0" * 4
        body = body[:12 + 1004]
        rec = body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)
        pkg = package(P.build_blobs(bit, app, "main-abcd1234", "b" * 15, "a" * 15, rec=rec))
        errs, notes = self.check(pkg, bit=bit, app=app, rec=rec)
        self.assertEqual(errs, [])
        v = P.parse_manifest(pkg[36 + 12 + len(CODE):][:P.MANIFEST_LEN])
        self.assertEqual(P.guard_record(v["app_len"], v["app_crc"])[:4], b"TRXG")
        self.assertTrue(any("guard record would be" in n for n in notes))
        # negative controls: a damaged blob, a trailer that does not match, another image than the input, none where one is demanded
        bad = bytearray(pkg)
        bad[-10] ^= 1
        self.assertTrue(self.check(bytes(bad), bit=bit, app=app, rec=rec)[0])
        with self.assertRaises(ValueError):
            P.build_blobs(bit, app, "id", "b", "a", rec=rec[:-4] + b"\0\0\0\0")
        self.assertTrue(self.check(pkg, bit=bit, app=app, rec=rec + b"\0\0\0\0")[0])
        self.assertTrue(self.check(package(P.build_blobs(bit, app, "id", "b", "a")), bit=bit, app=app, rec=rec)[0])

    def test_two_parts_in_one_package(self):
        """T53 section 8: TRXPKG03 holds a bitstream for the XC7A100T, or for both parts; a package of the 50T stays a TRXPKG02."""
        app, rec = app_file(0x1C0000 - 12), None
        b50 = bit_file(0x11111111, 700, idcode=0x1362C093)       # the top nibble is the silicon version: the part is its low 28 bits
        b100 = bit_file(0x22222222, 900, idcode=0x03631093)
        old = P.build_blobs(b50, app_file(), "main-abcd1234", "b", "a")
        self.assertEqual(old[:8], b"TRXPKG02")                  # a 50T package is what it was
        self.assertEqual(P.parse_manifest(old)["bit_part"], P.IDCODE_50T)
        only100 = P.build_blobs(b100, app, "t53-abcd1234", "b", "a", flags=P.FLAG_TESTMENU)
        v = P.parse_manifest(only100)
        self.assertEqual((v["version"], v["bit_part"], v["bit2_len"], v["mlen"]), (3, P.IDCODE_100T, 0, 200))
        self.assertEqual(self.check(package(only100), bit=b100, app=app)[0], [])
        both = P.build_blobs(b50, app, "t53-abcd1234", "b", "a", flags=P.FLAG_TESTMENU, bit2=b100)
        v = P.parse_manifest(both)
        self.assertEqual((v["bit_part"], v["bit2_part"], v["bit2_len"], v["flags"]), (P.IDCODE_50T, P.IDCODE_100T, len(b100), P.FLAG_TESTMENU))
        self.assertEqual(both[v["bit2_off"]:v["bit2_off"] + v["bit2_len"]], b100)
        errs, notes = self.check(package(both), bit=b50, app=app)
        self.assertEqual(errs, [])
        self.assertTrue(any("second bitstream" in n for n in notes))
        # the test menu asks for a TRXPKG03 also over a 50T bitstream
        t50 = P.build_blobs(b50, app_file(), "t53-abcd1234", "b", "a", flags=P.FLAG_TESTMENU)
        self.assertEqual(t50[:8], b"TRXPKG03")
        self.assertEqual(self.check(package(t50))[0], [])
        # refusals of the packer: two bitstreams of one part, a part that is none of ours, one without an IDCODE
        with self.assertRaises(ValueError):
            P.build_blobs(b50, app, "id", "b", "a", bit2=bit_file(0x33333333, 100, idcode=0x0362C093))
        with self.assertRaises(ValueError):
            P.build_blobs(bit_file(0x44444444, 100, idcode=0x0362D093), app, "id", "b", "a", flags=P.FLAG_TESTMENU)
        with self.assertRaises(ValueError):
            P.build_blobs(bit_file(0x44444444, 100), app, "id", "b", "a", flags=P.FLAG_TESTMENU)
        # slots: the 100T bitstream takes up to 0x380000 and the application 0x1C0000 - 12; the 50T's stay 0x1E0000 and 0x1E0000 - 12
        P.build_blobs(bit_file(0x22222222, (0x380000 - 600) // 4, idcode=0x03631093), app_file(), "id", "b", "a", rec=b"", flags=P.FLAG_TESTMENU)
        with self.assertRaises(ValueError):
            P.build_blobs(bit_file(0x22222222, 0x380000 // 4 + 8, idcode=0x03631093), app_file(), "id", "b", "a", flags=P.FLAG_TESTMENU)
        with self.assertRaises(ValueError):
            P.build_blobs(b100, app_file(0x1C0000 - 8), "id", "b", "a", flags=P.FLAG_TESTMENU)                 # an application the 100T's slot does not take
        with self.assertRaises(ValueError):
            P.build_blobs(b50, app_file(0x1C0000 - 8), "id", "b", "a", flags=P.FLAG_TESTMENU, bit2=b100)   # nor a package for both parts
        P.build_blobs(b50, app_file(0x1E0000 - 12), "id", "b", "a")
        # negative controls of the checker: the manifest names another part than the bitstream carries; a damaged second bitstream
        bad = bytearray(both)
        struct.pack_into("<I", bad, 192, P.IDCODE_50T)           # bit2_part = the first part's
        struct.pack_into("<I", bad, 196, P.crc32(bytes(bad[:196])))
        self.assertTrue(self.check(package(bytes(bad)), bit=b50, app=app)[0])
        bad = bytearray(both)
        bad[-5] ^= 1
        self.assertTrue(self.check(package(bytes(bad)), bit=b50, app=app)[0])
        # one bitstream that is no part of this manifest: a 100T bitstream the TRXPKG03 names as the 50T's
        bad = bytearray(only100)
        struct.pack_into("<I", bad, 168, P.IDCODE_50T)
        struct.pack_into("<I", bad, 196, P.crc32(bytes(bad[:196])))
        self.assertTrue(self.check(package(bytes(bad)))[0])

    def test_the_package_of_a_release(self):
        """T53 D6: both bitstreams, no test menu, in either order; the packer's own command line makes it; the test menu stays an option."""
        import subprocess
        app = app_file(0x1C0000 - 12)
        b50, b100 = bit_file(0x11111111, 700, idcode=0x0362C093), bit_file(0x22222222, 900, idcode=0x03631093)
        for one, two in ((b50, b100), (b100, b50)):
            blobs = P.build_blobs(one, app, "id", "b", "a", bit2=two)
            v = P.parse_manifest(blobs)
            self.assertEqual((v["version"], v["flags"], v["bit2_len"]), (3, 0, len(two)))
            self.assertEqual(self.check(package(blobs), bit=one, app=app)[0], [])
        self.assertEqual(self.check(package(P.build_blobs(b100, app, "id", "b", "a")), bit=b100, app=app)[0], [])     # the 100T alone
        f = {n: os.path.join(self.d.name, n) for n in ("b50", "b100", "app", "out")}
        for n, d in (("b50", b50), ("b100", b100), ("app", app)):
            open(f[n], "wb").write(d)
        cmd = [sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "trx_pkg.py"), "blobs", f["b50"], f["app"], "-o", f["out"], "--id", "id", "--bit-commit", "b", "--app-commit", "a"]
        for extra, want in (([], (2, 0, 0)), (["--bitstream2", f["b100"]], (3, 0, len(b100))), (["--bitstream2", f["b100"], "--test-menu"], (3, P.FLAG_TESTMENU, len(b100)))):
            subprocess.run(cmd + extra, check=True, stdout=subprocess.DEVNULL)
            v = P.parse_manifest(open(f["out"], "rb").read()[:200])
            self.assertEqual((v["version"], v["flags"], v["bit2_len"]), want)

    def test_the_largest_package_fits_the_updaters_ram(self):
        """T53 D6: every blob at the end of its place, both bitstreams, and room for the updater's code stay below the updater's data area, which is the linker script's; one byte more is refused by the checker."""
        import re
        import zlib
        ld = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "vendor", "gideon", "target", "u64ii", "riscv", "update_trx", "linker.x")).read()
        mem, ram = (re.search(r"^\s*%s\s*: ORIGIN = (0x\w+), LENGTH = (0x\w+)" % n, ld, re.M) for n in ("memory", "ram"))
        self.assertEqual(int(ram.group(1), 16), P.IMAGE_LIMIT)
        self.assertEqual(int(mem.group(1), 16), P.RECORD_LOAD)
        self.assertEqual(int(ram.group(1), 16) + int(ram.group(2), 16), int(mem.group(1), 16) + int(mem.group(2), 16))
        def long_bit(idc):
            size = P.PART_MAP[idc]["bit_max"]
            return bit_file(0x11111111, (size - len(bit_file(0x11111111, 0, idcode=idc))) // 4, idcode=idc)
        b50, b100, app = long_bit(P.IDCODE_50T), long_bit(P.IDCODE_100T), app_file(0x1C0000 - 12)
        body = struct.pack("<III", 0x01800000, P.REC_SLOT - 16, 0x01800000) + b"\x5A" * (P.REC_SLOT - 16)
        rec = body + struct.pack("<I", zlib.crc32(body))
        blobs = P.build_blobs(b50, app, "id", "b", "a", rec=rec, bit2=b100)
        worst = P.image_worst()
        self.assertGreaterEqual(worst - P.CODE_MAX, len(blobs))
        self.assertLess(worst - P.CODE_MAX - len(blobs), 16)                 # image_worst is that package, not a guess
        self.assertLessEqual(P.RECORD_LOAD + worst, P.IMAGE_LIMIT)
        self.assertLessEqual(worst, P.PKG_MAX)
        self.assertEqual(self.check(package(blobs), bit=b50, app=app, rec=rec)[0], [])
        room = P.IMAGE_LIMIT - P.RECORD_LOAD - len(blobs)
        img = CODE + b"\0" * (room + 4 - len(CODE)) + blobs
        errs = self.check(struct.pack("<III", P.RECORD_LOAD, len(img), P.RECORD_LOAD) + img, "x.ue2")[0]
        self.assertTrue(any("data area" in e for e in errs), errs)
        # an application the 50T's slot takes and the 100T's does not is refused for both parts and stays right for the 50T alone
        with self.assertRaises(ValueError):
            P.build_blobs(b50, app_file(0x1C0000), "id", "b", "a", bit2=b100)
        P.build_blobs(b50, app_file(0x1C0000), "id", "b", "a")

    def test_restore_bundle_of_the_100t(self):
        """T53 D6: the bundle of an XC7A100T is a TRXPKG03 that names the part; a stock bitstream (no stamp, past bit_max) with and without its header."""
        idc = P.IDCODE_100T
        stock = bit_file(None, 0x3A6000 // 4, idcode=idc)
        app = app_file(0x30004)
        for bit in (stock, raw_image(None)):
            flash = fake_flash(bit, app, idc)
            blobs = P.restore_blobs(flash, "TRXBK007", idc)
            v = P.parse_manifest(blobs[:P.MANIFEST_LEN3])
            raw = P.FLAG_RAWBIT if bit is not stock else 0
            self.assertEqual((v["version"], v["bit_part"], v["bit2_len"], v["flags"], v["cfg_len"]), (3, idc, 0, P.FLAG_RESTORE | raw, P.CFG_LEN))
            if not raw:                                      # the synthetic raw image has no IDCODE; the installer makes no bundle of such a flash on the XC7A100T
                self.assertEqual(self.check(package(blobs), code=CODE)[0], [])
            self.assertEqual(blobs[v["app_off"]:v["app_off"] + v["app_len"]], app)
        with self.assertRaises(ValueError):
            P.build_blobs(stock, app, "id", "b", "a", flags=P.FLAG_RESTORE | P.FLAG_TESTMENU, part=idc)
        # the bundle of an XC7A50T with Commodore's bitstream, longer than bit_max, stays a TRXPKG02 and passes
        blobs = P.restore_blobs(fake_flash(bit_file(None, 0x217000 // 4), app), "TRXBK008")
        self.assertEqual(blobs[:8], P.MAGIC)
        self.assertEqual(self.check(package(blobs), code=CODE)[0], [])

    def test_stamp_walk_stops_where_the_boot_rom_stops(self):
        """T53 F3: BOOTROM_STAMP_LIMIT is the limit of host/bootrom/bootrom.c flash_axss (read from the ROM source), the same on both parts; a stamp behind it is not found, so no package carries it."""
        import re
        rom = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "host", "bootrom", "bootrom.c")).read()
        lim = re.search(r"static int flash_axss\(uint32_t \*val\)\s*\{\s*const uint32_t limit = (\w+);", rom).group(1)
        self.assertEqual(int(re.search(r"#define %s\s+(0x[0-9A-Fa-f]+)" % lim, rom).group(1), 16), P.BOOTROM_STAMP_LIMIT)
        def late(idcode):
            # the stamp behind a long type-2 packet that ends past the limit: the ROM stops before it
            data = struct.pack(">I", 0xFFFFFFFF) + struct.pack(">I", P.SYNC_WORD)
            data += struct.pack(">I", 0x30000000 | (2 << 27) | (0x0C << 13) | 1) + struct.pack(">I", idcode)
            n = (P.BOOTROM_STAMP_LIMIT >> 2) - 2
            data += struct.pack(">I", 0x50000000 | n) + bytes(4 * n)
            data += struct.pack(">I", 0x30000000 | (2 << 27) | (P.REG_AXSS << 13) | 1) + struct.pack(">I", 0x55555555)
            data += struct.pack(">I", 0x30000000 | (2 << 27) | (P.REG_CMD << 13) | 1) + struct.pack(">I", P.CMD_DESYNC) + bytes(64)
            hdr = bit_file(0, 1, idcode)[:bit_file(0, 1, idcode).index(b"e") + 1]
            return hdr + struct.pack(">I", len(data)) + data
        for idc, tm in ((P.IDCODE_50T, 0), (P.IDCODE_100T, P.FLAG_TESTMENU)):
            b = late(idc)
            self.assertGreater(len(b), P.BOOTROM_STAMP_LIMIT - 0x1000)
            self.assertIsNone(P.axss(b))
            self.assertEqual(P.axss(b, 0x3C0000), 0x55555555)       # a walk to the slot's end (what the packer did) would have taken it
            with self.assertRaises(ValueError):
                P.build_blobs(b, app_file(0x1C0000 - 12), "id", "b", "a", flags=tm)

    def test_real_100t_bitstream_and_the_region_table(self):
        """A genuine 100T bitstream (TRX_REAL_100T, never committed) packs and checks; the table of PART_MAP equals host/app/lib/flashregion.h when that file is in the tree (the host branch)."""
        real = os.environ.get("TRX_REAL_100T")
        if real and os.path.exists(real):
            b = open(real, "rb").read()
            pkg = P.build_blobs(b, app_file(0x10000), "id", "b", "a", flags=P.FLAG_TESTMENU)
            v = P.parse_manifest(pkg)
            self.assertEqual((v["bit_part"], v["bit_axss"] != 0), (P.IDCODE_100T, True))
            self.assertEqual(self.check(package(pkg), bit=b)[0], [])
        fr = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "host", "app", "lib", "flashregion.h")
        if os.path.exists(fr):
            import re
            t = open(fr).read()
            rows = re.findall(r"FwRegions t(\d+) = \{ [^,]+, (0x[0-9A-F]+)u, (0x[0-9A-F]+)u, (0x[0-9A-F]+)u, (0x[0-9A-F]+)u, (0x[0-9A-F]+)u, (0x[0-9A-F]+)u, (0x[0-9A-F]+)u", t)
            self.assertEqual(len(rows), 2)
            for name, bit_slot, full, rec, record, app, slot, drive in rows:
                pm = P.PART_MAP[P.IDCODE_50T if name == "50" else P.IDCODE_100T]
                self.assertEqual([int(x, 16) for x in (bit_slot, full, rec, record, app, slot, drive)],
                                 [pm["bit_max"], pm["bit_slot"], pm["rec_addr"], pm["record_addr"], pm["bit_slot"], pm["app_slot"], pm["low_len"]])

    def test_normal_package(self):
        bit, app = bit_file(0x12345678), app_file()
        pkg = package(P.build_blobs(bit, app, "main-abcd1234", "b" * 15, "a" * 15))
        errs, _ = self.check(pkg, bit=bit, app=app)
        self.assertEqual(errs, [])
        errs, _ = self.check(package(P.build_blobs(bit, app, "main-abcd1234", "b", "a"), pre=False), "x.ue2")
        self.assertEqual(errs, [])

    def test_bitstream_slot_ends_where_the_recovery_starts(self):
        # T265 D2: 0x1E0000-0x21FFFF is the recovery program and the guard's record
        self.assertEqual(P.BIT_MAX, 0x1E0000)
        app = app_file()
        P.build_blobs(bit_file(0x12345678, body_words=(P.BIT_MAX - 400) // 4), app, "main-abcd1234", "b", "a")
        with self.assertRaises(ValueError):
            P.build_blobs(bit_file(0x12345678, body_words=P.BIT_MAX // 4 + 8), app, "main-abcd1234", "b", "a")

    def test_softboot_still_finds_bitstream_and_app(self):
        bit, app = bit_file(0x12345678), app_file()
        rec = package(P.build_blobs(bit, app, "main-abcd1234", "b", "a"), pre=False)
        found = softboot_scan(rec[12:], bit)
        self.assertIsNotNone(found)
        self.assertEqual(rec[12:][found[1]:found[1] + len(app)], app)
        flash = fake_flash(bit_file(None), app)          # a restore bundle of the flash is softbootable too
        rec = package(P.restore_blobs(flash, "TRXBK000"), pre=False)
        self.assertIsNotNone(softboot_scan(rec[12:], flash[:P.bit_length_from_header(flash[:512])]))

    def test_normal_package_needs_axss(self):
        with self.assertRaises(ValueError):
            P.build_blobs(bit_file(None), app_file(), "id", "b", "a")

    def test_restore_bundle_of_a_stock_bitstream(self):
        bit, app = bit_file(None), app_file(0x30004)
        flash = fake_flash(bit, app)
        blobs = P.restore_blobs(flash, "TRXBK003")
        self.assertIsNotNone(blobs)
        errs, notes = self.check(package(blobs), code=CODE)
        self.assertEqual(errs, [])
        self.assertTrue(any("restore bundle" in n for n in notes))
        v = P.parse_manifest(blobs[:P.MANIFEST_LEN])
        self.assertEqual((v["flags"], v["bit_axss"], v["cfg_len"], v["id"]), (P.FLAG_RESTORE, 0, P.CFG_LEN, "TRXBK003"))
        end = P.layout(v["bit_len"], v["app_len"], v["cfg_len"])[4]
        self.assertEqual(len(blobs), end)
        self.assertEqual(blobs[v["bit_off"]:v["bit_off"] + v["bit_len"]], bit)
        self.assertEqual(blobs[v["app_off"]:v["app_off"] + v["app_len"]], app)
        self.assertEqual(blobs[v["cfg_off"]:], flash[P.CFG_ADDR:])

    def test_restore_bundle_of_a_stamped_bitstream(self):
        bit, app = bit_file(0xCAFE0001, 777), app_file()
        blobs = P.restore_blobs(fake_flash(bit, app), "TRXBK000")
        self.assertEqual(P.parse_manifest(blobs[:P.MANIFEST_LEN])["bit_axss"], 0xCAFE0001)
        self.assertEqual(self.check(package(blobs))[0], [])

    def test_restore_bundle_of_a_raw_bitstream(self):
        for ax in (None, 0xCAFE0002):
            raw, app = raw_image(ax), app_file(0x30004)
            self.assertEqual(P.bit_length_from_header(raw[:512]), 0)
            self.assertTrue(P.raw_detect(raw[:256]))
            flash = fake_flash(raw, app)
            blobs = P.restore_blobs(flash, "TRXBK004")
            self.assertIsNotNone(blobs)
            errs, notes = self.check(package(blobs), code=CODE)
            self.assertEqual(errs, [])
            v = P.parse_manifest(blobs[:P.MANIFEST_LEN])
            self.assertEqual(v["flags"], P.FLAG_RESTORE | P.FLAG_RAWBIT)
            self.assertEqual(v["bit_axss"], ax or 0)
            bit = blobs[v["bit_off"]:v["bit_off"] + v["bit_len"]]
            self.assertEqual(P.bit_length_from_header(bit), len(bit))          # the existing manifest check accepts it
            self.assertEqual(bit[P.RAW_HDR:], raw)                              # exactly the bytes the flash held
            self.assertEqual(len(raw) % 4, 0)

    def test_raw_length_is_the_last_non_ff_byte(self):
        raw = raw_image(None)
        slot = raw + b"\xFF" * (P.BIT_MAX - len(raw))
        self.assertEqual(P.raw_length(slot), len(raw))
        slot = bytearray(slot)
        slot[len(raw) + 100] = 0x12                                             # a stale tail byte is kept
        self.assertEqual(P.raw_length(bytes(slot)), len(raw) + 104)
        self.assertEqual(P.raw_length(b"\xFF" * 64), 0)

    def test_raw_detection_needs_both_markers(self):
        raw = raw_image(None)
        self.assertFalse(P.raw_detect(b"\xFF" * 256))
        self.assertFalse(P.raw_detect(raw[:24]))                                # bus width but no sync inside
        self.assertFalse(P.raw_detect(raw[:16] + raw[24:]))                     # sync but no bus width
        self.assertEqual(P.restore_blobs(fake_flash(b"\xFF" * 100, app_file()), "TRXBK000"), None)

    def test_raw_flag_only_with_a_matching_header(self):
        raw = raw_image(5)
        with self.assertRaises(ValueError):
            P.build_blobs(P.raw_header(len(raw)) + raw, app_file(), "id", "b", "a", flags=P.FLAG_RAWBIT)         # not restore
        with self.assertRaises(ValueError):
            P.build_blobs(P.raw_header(len(raw) + 4) + raw, app_file(), "id", "b", "a", flags=P.FLAG_RESTORE | P.FLAG_RAWBIT)

    @unittest.skipUnless(os.path.exists(PKG_REAL), "package integ-m1-49847451 not on this machine")
    def test_raw_bundle_of_the_real_bitstream(self):
        """The .bit of the real package with its header stripped, as openFPGALoader leaves it in the flash."""
        d = open(PKG_REAL, "rb").read()
        img = d[(36 if d[:4] == P.PRE_FINGERPRINT else 0) + 12:]
        m_off, v, why = C.find_manifest(img)
        self.assertGreater(m_off, 0, why)
        bit = img[m_off + v["bit_off"]:m_off + v["bit_off"] + v["bit_len"]]
        p = 13
        for _ in b"abcd":
            p += 3 + ((bit[p + 1] << 8) | bit[p + 2])
        raw = bit[p + 5:]
        self.assertEqual(len(raw), struct.unpack_from(">I", bit, p + 1)[0])
        self.assertTrue(P.raw_detect(raw[:256]))
        slot = raw + b"\xFF" * (P.BIT_MAX - len(raw))
        self.assertEqual(P.raw_length(slot), len(raw))
        flash = fake_flash(slot, app_file(0x30004))
        blobs = P.restore_blobs(flash, "TRXBK001")
        self.assertEqual(self.check(package(blobs))[0], [])
        w = P.parse_manifest(blobs[:P.MANIFEST_LEN])
        self.assertEqual(blobs[w["bit_off"] + P.RAW_HDR:w["bit_off"] + w["bit_len"]], raw)
        self.assertEqual(w["bit_axss"], v["bit_axss"])

    def test_nothing_to_restore(self):
        flash = bytearray(fake_flash(bit_file(1), app_file()))
        flash[P.FLASH_APPL:P.FLASH_APPL + 12] = b"\xFF" * 12
        self.assertIsNone(P.restore_blobs(bytes(flash), "TRXBK000"))
        self.assertIsNone(P.restore_blobs(b"\xFF" * 0x1000000, "TRXBK000"))

    def test_damage_is_caught(self):
        bit, app = bit_file(None), app_file()
        blobs = bytearray(P.restore_blobs(fake_flash(bit, app), "TRXBK000"))
        v = P.parse_manifest(bytes(blobs[:P.MANIFEST_LEN]))
        for what, off in (("config", v["cfg_off"] + 100), ("app", v["app_off"] + 500), ("bitstream", v["bit_off"] + 300)):
            bad = bytearray(blobs)
            bad[off] ^= 1
            self.assertNotEqual(self.check(package(bytes(bad)))[0], [], what)
        self.assertNotEqual(self.check(package(bytes(blobs[:-4])))[0], [], "truncated")
        self.assertNotEqual(self.check(package(bytes(blobs) + b"\0\0\0\0"))[0], [], "trailing bytes")
        other = bytearray(CODE)
        other[5] ^= 1
        self.assertNotEqual(self.check(package(bytes(blobs)), code=bytes(other))[0], [], "different updater code")

    def test_config_only_in_a_restore_bundle(self):
        bit, app = bit_file(7), app_file()
        with self.assertRaises(ValueError):
            P.build_blobs(bit, app, "id", "b", "a", cfg=b"\0" * P.CFG_LEN)
        with self.assertRaises(ValueError):
            P.build_blobs(bit, app, "id", "b", "a", cfg=b"\0" * 100, flags=P.FLAG_RESTORE)

    def test_a_full_sha_does_not_fit_a_commit_field(self):
        # The manifest keeps 16 bytes NUL-terminated per commit (FIELDS), so a caller has to shorten.
        # ci/lib.sh build_update_host passed the whole sha once and the update stage of run 51 died on it.
        bit, app = bit_file(7), app_file()
        full = "696d5cdd20d7304764d8cc13304c4c983130b89f"
        with self.assertRaises(ValueError):
            P.build_blobs(bit, app, "id", full, "a")
        with self.assertRaises(ValueError):
            P.build_blobs(bit, app, "id", "b", full)
        P.build_blobs(bit, app, "id", full[:8], full[:8])           # eight digits, as every caller sends
        P.build_blobs(bit, app, "id", "f" * 15, "f" * 15)           # the last length that still fits

    def test_flags_other_than_restore_are_refused(self):
        blobs = P.build_blobs(bit_file(7), app_file(), "id", "b", "a", flags=P.FLAG_CONFIG_RESET)
        self.assertNotEqual(self.check(package(blobs))[0], [])


if __name__ == "__main__":
    unittest.main()
