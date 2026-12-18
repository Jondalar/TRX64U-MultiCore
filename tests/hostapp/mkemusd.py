#!/usr/bin/env python3
"""An SD card image with files on it, for ue2emu's --sd (tests/hostapp/emu_t328.sh: the .txu of F5's self-repair in txu/). Plain Python, so it runs on the
builder too (u64-emulator scripts/make-sd-image.sh needs macOS's hdiutil and newfs_msdos).

  mkemusd.py IMAGE SIZE_MB DEST=SRC ...        e.g. mkemusd.py sd.img 64 txu/update.txu=/tmp/x.txu

The layout of make-sd-image.sh: an MBR whose one partition starts at sector 2048 and runs to the end of the image (whole MiB: the emulated card's CSD gives the
size in 512 KiB units, ue2-core sdcard.rs csd). The firmware takes the partition table as it is (vendor/gideon/software/filesystem/disk.cc Disk::Init and
register_partition: no type is filtered). The partition is FAT16 on 512-byte sectors (the SD card's sector size): FatFs check_fs takes a boot sector with a jump,
a power-of-two sector and cluster size, reserved sectors, one or two FATs, root entries and a 16-bit FAT size, and its cluster count makes it FAT16
(4085 .. 65524). The files go in with the writer of tests/updater/fatwrite.py (Volume: folders made on the way, 8.3 names in one case per part, no long-name
entry), and each one is read back with tests/updater/fatread.py and compared byte for byte before the image is written."""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "updater"))
from fatread import Fat              # noqa: E402
import fatwrite as W                 # noqa: E402

SS = 512                  # the SD card's sector
START = 2048              # the partition's first sector (make-sd-image.sh)
RSV, NFAT, ROOTN, SPC = 1, 2, 512, 4


def mbr(total):
    """Sector 0: one partition, type 0x0E (FAT16, LBA), from START to the end."""
    m = bytearray(SS)
    m[0x1BE:0x1CE] = bytes([0x00, 0xFE, 0xFF, 0xFF, 0x0E, 0xFE, 0xFF, 0xFF]) + struct.pack("<II", START, total - START)
    m[510:512] = b"\x55\xAA"
    return m


def mkfs16(part, sectors):
    """A FAT16 volume over the bytearray `part` (`sectors` sectors of 512): boot sector, both FATs with FAT[0..1], a zeroed root folder."""
    rootsec = ROOTN * 32 // SS
    fatsz = 1
    while True:
        ncl = (sectors - RSV - NFAT * fatsz - rootsec) // SPC
        need = ((ncl + 2) * 2 + SS - 1) // SS
        if need <= fatsz:
            break
        fatsz = need
    if not 4085 < ncl < 65525:
        raise ValueError("%d sectors give %d clusters of %d sectors: not FAT16" % (sectors, ncl, SPC))
    data = RSV + NFAT * fatsz + rootsec
    part[:data * SS] = bytes(data * SS)
    bs = bytearray(SS)
    bs[0:11] = b"\xEB\x3C\x90MSDOS5.0"
    struct.pack_into("<HBHBHHBHHHII", bs, 11, SS, SPC, RSV, NFAT, ROOTN, sectors if sectors < 0x10000 else 0, 0xF8, fatsz, 63, 255, START,
                     sectors if sectors >= 0x10000 else 0)
    bs[36] = 0x80
    bs[38] = 0x29
    struct.pack_into("<I", bs, 39, 0x5D0C0DE5)
    bs[43:62] = b"TRXSD      FAT16   "
    bs[510:512] = b"\x55\xAA"
    part[0:SS] = bs
    for i in range(NFAT):
        struct.pack_into("<HH", part, (RSV + i * fatsz) * SS, 0xFFF8, 0xFFFF)
    return ncl


class SdVolume(W.Volume):
    """fatwrite.Volume over a FAT16 partition at a byte offset of an image (Volume itself finds the /flash region of a flash image)."""

    def __init__(self, raw, base, sectors):
        self.raw = raw
        self.base = base
        self.nbytes = sectors * SS
        self.formatted = False
        self.f = self.fat()
        if self.f.type != 16:
            raise ValueError("FAT%d: this image is made FAT16" % self.f.type)
        self.ncl = (self.f.tot - self.f.datastart) // self.f.spc
        self.csize = self.f.spc * self.f.bps

    def fat(self):
        return Fat(bytes(self.raw[self.base:self.base + self.nbytes]))


def main(argv):
    if len(argv) < 3 or not argv[1].isdigit() or any("=" not in a for a in argv[2:]):
        raise SystemExit(__doc__)
    image, mb = argv[0], int(argv[1])
    if mb < 8:
        raise SystemExit("mkemusd: %d MiB: at least 8 MiB (FAT16 needs more than 4084 clusters of 2 KiB)" % mb)
    total = mb * 2048
    raw = bytearray(total * SS)
    raw[0:SS] = mbr(total)
    part = bytearray(raw[START * SS:])
    mkfs16(part, total - START)
    raw[START * SS:] = part
    v = SdVolume(raw, START * SS, total - START)
    files = []
    for a in argv[2:]:
        dest, src = a.split("=", 1)
        data = open(src, "rb").read()
        try:
            v.put(dest, data, W.fat_stamp())
        except ValueError as e:
            raise SystemExit("mkemusd: %s: %s" % (dest, e))
        files.append((dest, data))
    for dest, data in files:
        if v.read(dest) != data:
            raise SystemExit("mkemusd: %s reads back other bytes; no image written" % dest)
    with open(image, "wb") as f:
        f.write(raw)
    print("%s: %d MiB, MBR + FAT16 at sector %d, %s" % (image, mb, START, ", ".join("%s (%d bytes)" % (d, len(b)) for d, b in files)))


if __name__ == "__main__":
    main(sys.argv[1:])
