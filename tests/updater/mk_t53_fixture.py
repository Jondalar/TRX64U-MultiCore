#!/usr/bin/env python3
"""T53 section 8 fixtures for tests/updater/emu_t53_100t.sh: a synthetic stamped bitstream for each part (the IDCODE of the XC7A50T and of the XC7A100T), a host-like application (it
holds TRXHSTAMP:, so the installer takes the MultiCore path) and a recovery slot image. The emulator never runs them: only the bytes the installer leaves in the flash count.

  mk_t53_fixture.py <outdir>      writes host50.bit, host100.bit, host.app, recovery_slot.app, big50.bit (longer than bit_max: F5)
                                  worst/   the same four, each as long as its place in the flash allows (D6: the largest package there can be)
                                  cores/   made-up cores as the flat files of a release hold them, for both parts (CORES), and their source records
"""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import cor_pack as C  # noqa: E402
import test_trx_pkg as T  # noqa: E402
import trx_pkg as P  # noqa: E402

# file name -> part. Every name starts with zz: the file browser lists the package first.
CORES = {
    "zza.cor": "50T", "zza_100T.cor": "100T",                      # a release: the 50T's file has the plain name
    "zzb_50T.cor": "50T", "zzb_100t.cor": "100T",                  # both named, one in small letters
    "zzc.cor": "50T",                                              # only for the XC7A50T
    "zzd.cor": "100T",                                             # only for the XC7A100T, with the plain name
    "zze.cor": "100T", "zze_100T.cor": "100T",                     # two files for one core on the XC7A100T: the one that names the part is taken
    "zzf_100T.cor": "50T",                                         # the name says one part, the bitstream the other: the name stays
}
CORES.update({"zz%02d.cor" % n: "50T" for n in range(1, 23)})
CORES.update({"zz%02d_100T.cor" % n: "100T" for n in range(1, 23)})
SOURCES = ("zza.source", "zzb.source", "zzb_100T.source", "zzc.source")


def expected(part):
    """What <medium>/cores has to hold after an install on `part`: name on the card -> file of the stick, and record id -> record of the stick."""
    want = {"zz%02d.cor" % n: "zz%02d%s.cor" % (n, "_100T" if part == "100T" else "") for n in range(1, 23)}
    if part == "100T":
        want.update({"zza.cor": "zza_100T.cor", "zzb.cor": "zzb_100t.cor", "zzd.cor": "zzd.cor", "zze.cor": "zze_100T.cor"})
        return want, {"zza": "zza.source", "zzb": "zzb_100T.source"}
    want.update({"zza.cor": "zza.cor", "zzb.cor": "zzb_50T.cor", "zzc.cor": "zzc.cor", "zzf_100T.cor": "zzf_100T.cor"})
    return want, {"zza": "zza.source", "zzb": "zzb.source", "zzc": "zzc.source"}


def app_image(dlen):
    data = bytes((i * 29 + 7) & 0xFF for i in range(256)) * (dlen // 256 + 1)
    data = data[:0x1000] + b"TRXHSTAMP:0.0.0\0TRX64" + data[0x1000 + 21:dlen]
    return struct.pack("<III", 0x30000, len(data), 0x30000) + data


def recovery_image(dlen):
    rd = bytes((i * 17 + 3) & 0xFF for i in range(dlen))
    rec = struct.pack("<III", 0x01800000, len(rd), 0x01800000) + rd + b"\0" * (-len(rd) % 4)
    return rec + struct.pack("<I", zlib.crc32(rec) & 0xFFFFFFFF)


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    open(path, "wb").write(data)


def long_bit(stamp, size, idcode):
    """A bitstream whose file is as long as `size` allows in whole words."""
    return T.bit_file(stamp, (size - len(T.bit_file(stamp, 0, idcode=idcode))) // 4, idcode=idcode)


def main():
    out = sys.argv[1]
    a50, a100 = P.PART_MAP[P.IDCODE_50T], P.PART_MAP[P.IDCODE_100T]
    put(os.path.join(out, "host50.bit"), T.bit_file(0x7265C265, 4000, idcode=P.IDCODE_50T))
    put(os.path.join(out, "host100.bit"), T.bit_file(0x7265C265, 6000, idcode=P.IDCODE_100T))
    put(os.path.join(out, "big50.bit"), long_bit(0x7265C265, 0x1FF000, P.IDCODE_50T))
    put(os.path.join(out, "host.app"), app_image(0x30000))
    put(os.path.join(out, "recovery_slot.app"), recovery_image(0x2A001))        # not a multiple of 4: the image pads it
    w = os.path.join(out, "worst")
    put(os.path.join(w, "host50.bit"), long_bit(0x7265C265, a50["bit_max"], P.IDCODE_50T))
    put(os.path.join(w, "host100.bit"), long_bit(0x7265C265, a100["bit_max"], P.IDCODE_100T))
    put(os.path.join(w, "host.app"), app_image(min(a50["app_slot"], a100["app_slot"]) - 12))
    put(os.path.join(w, "recovery_slot.app"), recovery_image(P.REC_SLOT - 16))
    for n, (name, part) in enumerate(sorted(CORES.items())):
        cid = name.split(".")[0].split("_")[0]
        bit = T.bit_file(0x7265C265, 300 + n, idcode=P.IDCODE_50T if part == "50T" else P.IDCODE_100T)
        put(os.path.join(out, "cores", name), C.pack_large(cid, "Made-up " + cid, "0.0.1", bit, bytes((i * 13 + n) & 0xFF for i in range(2048)), fpga="xc7a" + part.lower()))
    for name in SOURCES:
        put(os.path.join(out, "cores", name), ("url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n# %s\n" % name).encode())


if __name__ == "__main__":
    main()
