#!/usr/bin/env python3
"""T355 S2: the measuring program of speed against space for the packed host application. It packs one application three ways (unpacked, LZ4, raw Deflate), runs each as
the app part of a .txu in ue2emu and reads the timing the host application prints (guard.h BootTime), and prints the sizes with the board estimate.

  tools/packbench.py run --app hostapp.app --stub-lz4 STUB.bin [--stub-deflate STUB_DEFLATE.bin] --out DIR [--seconds 60]
  tools/packbench.py model [--bytes N --lz4 N --deflate N --instr N ...]   the board estimate alone

The stubs: tools/hoststub_build.sh OUT.bin (LZ4). The Deflate stub is the comparison variant of commit c9f63280d (host/hoststub/hoststub.c there, built with
HOSTSTUB_CFLAGS="-DHPK_DEFLATE -Wno-unused-function"; a Deflate decoder bit by bit after tinf, 4560 bytes of stub); it was measured and left out of the tree (docs/specs/T355 5.3). The emulator takes 4 clocks per instruction of its 100 MHz and has no flash time, no DDR2
wait and no caches (the stub's "unpack +N ms" is instructions x 4 / 100 MHz); the board estimate adds what the emulator leaves out (docs/specs/T355 5.3).

The Deflate image is made by Python's zlib (level 9, raw stream): zlib versions differ in their bytes, so it is a measurement and never a build step.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hostpack as H   # noqa: E402
import txu_pack as X   # noqa: E402

CLK_PER_INSN = 4                         # ue2emu's default, --clocks-per-insn
CLK_MHZ = 100.0

# The board model. SPI: host/ultimate_sys.vhd i_flash g_init_rate 1 = 25 MHz SCK; vendor spi.vhd: one byte is 16 half bits of 2 clocks (32) plus the idle, done and gap states
# (about 6): 38 clocks on the wire; the IO bridge, the flash gate and spi_peripheral_io's own handshake add about 5 to 10 per byte (not measured: the low and the high of the range);
# the boot ROM's loop per 32-bit word (read, store, sum, xrot, CRC-32 over 4 bytes) is about 45 instructions, 11 per byte, run from the boot BRAM. Instructions of the stub:
# CPI between 1.2 (every access hits the caches) and 2.5 (data stores to DDR2 wait).
FLASH_CLK_PER_BYTE = (38 + 5, 38 + 10)
BOOTROM_INSN_PER_BYTE = 11
BOOTROM_CPI = (1.0, 1.5)
STUB_CPI = (1.2, 2.5)


def model(raw_bytes, packed_bytes, instr):
    """(flash+copy ms of the unpacked image, flash+copy ms of the packed image, stub ms) as (low, high) pairs on the board."""
    def rd(n):
        lo = n * (FLASH_CLK_PER_BYTE[0] + BOOTROM_INSN_PER_BYTE * BOOTROM_CPI[0]) / (CLK_MHZ * 1000)
        hi = n * (FLASH_CLK_PER_BYTE[1] + BOOTROM_INSN_PER_BYTE * BOOTROM_CPI[1]) / (CLK_MHZ * 1000)
        return lo, hi
    st = (instr * STUB_CPI[0] / (CLK_MHZ * 1000), instr * STUB_CPI[1] / (CLK_MHZ * 1000))
    return rd(raw_bytes), rd(packed_bytes), st


def parse_log(path):
    t = open(path, errors="replace").read()
    r = {}
    m = re.search(r"boot \(ITU ms\): (?:packed image (\d+) -> (\d+) bytes; stub entry (\d+), unpacked \+(\d+), checked \+(\d+), cache \+(\d+), )?(?:unpacked image; )?application first line (\d+)", t)
    if m:
        r["unpack"], r["check"], r["cache"], r["first"] = (int(m.group(4) or 0), int(m.group(5) or 0), int(m.group(6) or 0), int(m.group(7)))
    m = re.search(r"boot \(ITU ms\): scheduler (\d+), picture (\d+), menu built (\d+), first frame (\d+), reader idle (\d+)", t)
    if m:
        r["sched"], r["picture"], r["built"], r["frame"], r["idle"] = (int(m.group(i)) for i in range(1, 6))
    return r


def cmd_run(a):
    app = open(a.app, "rb").read()
    if H.is_packed(app):
        app = H.unpack(app)
    os.makedirs(a.out, exist_ok=True)
    data = app[12:]
    imgs = {"raw": app, "lz4": H.pack(app, open(a.stub_lz4, "rb").read())}
    if a.stub_deflate:
        co = zlib.compressobj(9, zlib.DEFLATED, -15)
        enc = lambda d, f: co.compress(d) + co.flush()                       # noqa: E731
        dec = lambda b, n: zlib.decompressobj(-15).decompress(b)            # noqa: E731
        imgs["deflate"] = H.pack(app, open(a.stub_deflate, "rb").read(), codec=(2, enc, dec))
    rows = {}
    U = os.path.expanduser(a.emu_dir)
    for name, img in imgs.items():
        d = os.path.join(a.out, name)
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "hostapp.app"), "wb").write(img)
        open(os.path.join(d, "t.txu"), "wb").write(X.pack(None, img, "0.3.7-t355-" + name, "abcdef0"))
        shutil.copy(os.path.join(U, "run", "flash.bin"), os.path.join(d, "flash.bin"))
        with open(os.path.join(d, "emu.log"), "w") as lf:
            subprocess.run(["nice", "-n", "15", os.path.join(U, "target/release/ue2emu"), "run", "--board", "c64u", "--trx-io=on", "--firmware", os.path.join(d, "t.txu"),
                            "--roms", os.path.join(U, "firmware/1541ultimate/roms"), "--flash", os.path.join(d, "flash.bin"), "--headless", "--speed", "max", "--max-seconds", str(a.seconds)],
                           stdout=lf, stderr=subprocess.STDOUT)
        rows[name] = (len(img), parse_log(os.path.join(d, "emu.log")))
    print("%-8s %9s %7s | emulator (ITU ms): %7s %6s %6s %9s %9s" % ("image", "bytes", "%", "unpack", "check", "cache", "1st line", "1st frame"))
    for name, (n, r) in rows.items():
        print("%-8s %9d %6.1f%% | %27s %6s %6s %9s %9s" % (name, n, 100.0 * n / len(app), r.get("unpack", "-"), r.get("check", "-"), r.get("cache", "-"), r.get("first", "-"), r.get("frame", "-")))
    import lzma
    print("%d bytes unpacked; zlib -9: %d, lzma extreme (not built): %d" % (len(data), len(zlib.compress(data, 9)), len(lzma.compress(data, preset=9 | lzma.PRESET_EXTREME))))
    print("board estimate (ms; low .. high), flash copy of the whole image by the boot ROM, then the stub:")
    for name, (n, r) in rows.items():
        instr = (r.get("unpack", 0) + r.get("check", 0) + r.get("cache", 0)) * CLK_MHZ * 1000 / CLK_PER_INSN
        raw, pk, st = model(len(app), n, instr)
        c = raw if name == "raw" else pk
        print("  %-8s copy %5.0f .. %5.0f, stub %5.0f .. %5.0f (%.1f M instructions), together %5.0f .. %5.0f" % (name, c[0], c[1], st[0] if name != "raw" else 0, st[1] if name != "raw" else 0,
                                                                       instr / 1e6, c[0] + (st[0] if name != "raw" else 0), c[1] + (st[1] if name != "raw" else 0)))


def cmd_model(a):
    for cpi in STUB_CPI:
        print("CPI %.1f: the stub's %.1f M instructions take %.0f ms" % (cpi, a.instr / 1e6, a.instr * cpi / (CLK_MHZ * 1000)))
    raw, pk, st = model(a.bytes, a.lz4, a.instr)
    print("raw %.0f..%.0f ms, packed %.0f..%.0f ms, stub %.0f..%.0f ms" % (raw + pk + st))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("run")
    r.add_argument("--app", required=True)
    r.add_argument("--stub-lz4", required=True)
    r.add_argument("--stub-deflate")
    r.add_argument("--out", required=True)
    r.add_argument("--seconds", type=int, default=60)
    r.add_argument("--emu-dir", default="~/Development/u64-emulator")
    m = sub.add_parser("model")
    m.add_argument("--bytes", type=int, default=1913984)
    m.add_argument("--lz4", type=int, default=1143796)
    m.add_argument("--instr", type=float, default=18e6)
    a = ap.parse_args()
    {"run": cmd_run, "model": cmd_model}[a.cmd](a)


if __name__ == "__main__":
    main()
