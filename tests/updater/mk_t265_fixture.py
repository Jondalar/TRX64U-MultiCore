#!/usr/bin/env python3
"""T265 D14 fixtures for tests/updater/emu_t265_record.sh: a synthetic host bitstream (stamped), a host-like application (it names /Flash/boot.cfg, so the
installer takes the MultiCore path) and a recovery slot image (record, data, CRC-32 trailer, as tools/rec_trailer.py makes it). The emulator never runs them:
only the bytes the installer leaves in the flash count.

  mk_t265_fixture.py <outdir>      writes host.bit, host.app, recovery_slot.app
"""
import os
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "tools"))
import test_trx_pkg as T  # noqa: E402


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    open(os.path.join(out, "host.bit"), "wb").write(T.bit_file(0x7265C265, 4000))
    data = bytes((i * 29 + 7) & 0xFF for i in range(0x30000))
    data = data[:0x1000] + b"/Flash/boot.cfg\0TRX64" + data[0x1000 + 21:]
    open(os.path.join(out, "host.app"), "wb").write(struct.pack("<III", 0x30000, len(data), 0x30000) + data)
    rd = bytes((i * 17 + 3) & 0xFF for i in range(0x2A001))        # not a multiple of 4: the image pads it
    rec = struct.pack("<III", 0x01800000, len(rd), 0x01800000) + rd + b"\0" * (-len(rd) % 4)
    rec += struct.pack("<I", zlib.crc32(rec) & 0xFFFFFFFF)
    open(os.path.join(out, "recovery_slot.app"), "wb").write(rec)


if __name__ == "__main__":
    main()
