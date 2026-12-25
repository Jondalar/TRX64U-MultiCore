#!/usr/bin/env python3
"""T512 S9: the made-up registry and the card for tests/hostapp/emu_t512.sh. No real release, no network: three cores of three names packed by tools/cor_pack.py, an index
of a registry that lists them (with `older` as the registry's tools/indexgen.py writes it) in the form of the kept index file F5 shows at once (apps/registry/src/regclient.cc
KEEP_MAGIC: D10), and an SD card with the three cores in cores/.

  mk_t512_fixture.py OUTDIR HOST_VERSION [PART]      writes OUTDIR/registry.idx and OUTDIR/sd.img (via tests/hostapp/mkemusd.py)

  alpha  0.1.0 with the record a release bundle carries            -> installed from the registry, update 0.2.0
  beta   0.1.0 of an earlier release, no record                    -> F5 compares it by size, then SHA-256 (the index lists it as older): record written, update 0.2.0
  gamma  0.1.0 of the size of an earlier file, other bytes, no record -> stays "no source"; nothing written
"""
import hashlib
import json
import os
import re
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import cor_pack as C          # noqa: E402
import test_cor_pack as TC    # noqa: E402

OFFICIAL = "https://github.com/trx64-mc/registry"

def abi():
    with open(os.path.join(ROOT, "host/app/lib/regabi.h")) as f:
        return int(re.search(r"REGAPP_ABI (0x[0-9a-f]+)u", f.read()).group(1), 16)


def pk(cid, name, version, app_seed):
    bit = TC.full_bit(frames=300)
    app = bytes((i * app_seed + 1) & 0xFF for i in range(9001))          # the same length for every seed: the files of one id have one size
    icon = bytes((i * 3) & 0xFF for i in range(2048))
    return C.pack_large(cid, name, version, bit, app, icon=icon)


def sha(b):
    return hashlib.sha256(b).hexdigest()


def row(cid, name, new, olds):
    return {"id": cid, "idcode": "0362c093", "kind": "core", "listed": "stable", "maintainer": "tester", "name": name,
            "older": [{"sha256": sha(o), "size": len(o), "version": "0.1.0"} for o in olds],
            "repository": "tester/%s" % cid, "sha256": sha(new), "size": len(new), "state": "experimental",
            "url": "https://github.com/tester/%s/releases/download/v0.2.0/%s.cor" % (cid, cid), "version": "0.2.0"}


def u32(v):
    return struct.pack("<I", v)


def s16(t):
    b = t.encode()
    return struct.pack("<H", len(b)) + b


def main():
    out, host_version = sys.argv[1], sys.argv[2]
    part = sys.argv[3] if len(sys.argv) > 3 else "t50"
    os.makedirs(out, exist_ok=True)
    files = {}
    rows = []
    for cid, name in (("alpha", "Alpha bundle core"), ("beta", "Beta earlier release"), ("gamma", "Gamma unknown file")):
        v1, v2 = pk(cid, name, "0.1.0", 7), pk(cid, name, "0.2.0", 9)
        files[cid] = (v1, v2)
        rows.append(row(cid, name, v2, [v1]))
    gamma_other = bytearray(files["gamma"][0])
    gamma_other[len(gamma_other) - 100] ^= 0x55                           # in the application's bytes: the file is whole, its manifest reads, its SHA-256 is no registry's
    index = json.dumps({"entries": rows, "format": 1, "part": part}, indent=1, sort_keys=True) + "\n"
    body = index.encode()
    keep = b"TRXRIDX1" + u32(abi()) + s16(host_version) + s16(part) + u32(1766620800) + u32(1) + s16(OFFICIAL) + b"\x01" + s16("") + u32(len(body)) + body
    keep += hashlib.sha256(keep).digest()
    with open(os.path.join(out, "registry.idx"), "wb") as f:
        f.write(keep)
    rec = ("url=%s\nname=trx64-mc/registry\n" % OFFICIAL).encode()
    dests = {"cores/alpha.cor": files["alpha"][0], "cores/alpha/alpha.source": rec, "cores/beta.cor": files["beta"][0], "cores/gamma.cor": bytes(gamma_other)}
    args = []
    for d, b in dests.items():
        p = os.path.join(out, d.replace("/", "_"))
        with open(p, "wb") as f:
            f.write(b)
        args.append("%s=%s" % (d, p))
    subprocess.run([sys.executable, "-I", os.path.join(HERE, "mkemusd.py"), os.path.join(out, "sd.img"), "64"] + args, check=True, stdout=subprocess.DEVNULL)
    print("%d cores, index %d bytes, kept file %d bytes; gamma's size %d = its earlier file's: %s" %
          (len(files), len(body), len(keep), len(gamma_other), len(gamma_other) == len(files["gamma"][0])))


if __name__ == "__main__":
    main()
