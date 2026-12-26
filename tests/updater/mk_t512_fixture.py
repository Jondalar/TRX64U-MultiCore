#!/usr/bin/env python3
"""T363 S8 fixtures for tests/updater/emu_t512.sh: four small made-up cores for the XC7A50T (a, b, c, e: the installer only reads the manifest's IDCODE), their source
records, and the SD card's content before the run. The emulator never runs the cores.

  mk_t512_fixture.py <outdir>   writes <outdir>/stick/{a,b,c,e}.cor, {a,b,e,d}.source (d has no d.cor) and <outdir>/sd/ (the card before the run)
  sd/cores/b.cor         the stick's b.cor, byte for byte (the copy says "same": the record on the card stays)
  sd/cores/b/b.source    another record than the stick's
  sd/cores/e.cor         another file than the stick's e.cor (the copy replaces it: the stick's record replaces the card's)
  sd/cores/e/e.source    another record than the stick's"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import cor_pack as C  # noqa: E402
import test_trx_pkg as T  # noqa: E402


def core(cid, seed):
    bit = T.bit_file(0x7265C265, 3000 + seed, idcode=0x0362C093)
    app = bytes((i * 13 + seed) & 0xFF for i in range(4096))
    return C.pack_large(cid, "Made-up " + cid, "0.0.%d" % seed, bit, app, fpga="xc7a50t")


def rec(cid, tag):
    return ("url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n# %s %s\n" % (cid, tag)).encode()


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(data)


def main():
    out = sys.argv[1]
    st, sd = os.path.join(out, "stick"), os.path.join(out, "sd")
    for n, cid in enumerate("abce"):
        put(os.path.join(st, cid + ".cor"), core(cid, n + 1))
    for cid in "abed":
        put(os.path.join(st, cid + ".source"), rec(cid, "stick"))
    put(os.path.join(sd, "cores", "b.cor"), open(os.path.join(st, "b.cor"), "rb").read())
    put(os.path.join(sd, "cores", "b", "b.source"), rec("b", "card"))
    put(os.path.join(sd, "cores", "e.cor"), core("e", 9))
    put(os.path.join(sd, "cores", "e", "e.source"), rec("e", "card"))


if __name__ == "__main__":
    main()
