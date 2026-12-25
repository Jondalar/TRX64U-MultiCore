#!/usr/bin/env python3
"""T358 D13: helpers of the updater's emulator scenarios (emu_t135.sh) for the settings pointer.

  t358_ptr.py serial IMG            the volume serial number of a raw medium image (MBR + FAT12/16/32 or exFAT, the first partition, or sector 0 for a super floppy), 8 hex digits;
                                    the same bytes coreapp/src/mediasniff.cc reads (FAT12/16 BS_VolID at 39, FAT32 at 67, exFAT BPB_VolIDEx at 100)
  t358_ptr.py setserial IMG SERIAL  writes a volume serial number (8 hex digits) into a raw medium image
  t358_ptr.py pointer sd|usb flash|multicore SERIAL [FOLDER]    the text of /Flash/trx/settings.ptr (coreapp/src/setloc.h setloc_format_pointer)
"""
import struct
import sys
import zlib


def _locate(f):
    """(offset of the volume's first sector, offset of the serial field in it, field format) of a raw image"""
    s0 = f.read(512)
    start = 0
    if s0[510:512] == b"\x55\xAA" and s0[3:11] not in (b"EXFAT   ",) and not s0[0:1] in (b"\xEB", b"\xE9"):
        start = struct.unpack_from("<I", s0, 446 + 8)[0]
    f.seek(start * 512)
    vbr = f.read(512)
    off = 100 if vbr[3:11] == b"EXFAT   " else 67 if vbr[82:90] == b"FAT32   " else 39
    return start * 512, off


def set_serial(img, value):
    """the emulator gives a stick or card built from a directory a serial number from the clock: two media made in the same moment can share one, and the
    updater then (rightly) says the medium is ambiguous. A scenario with two media sets its own."""
    with open(img, "r+b") as f:
        base, off = _locate(f)
        f.seek(base + off)
        f.write(struct.pack("<I", int(value, 16)))


def serial(img):
    with open(img, "rb") as f:
        s0 = f.read(512)
        start = 0
        if s0[510:512] == b"\x55\xAA" and s0[3:11] not in (b"EXFAT   ",) and not s0[0:1] in (b"\xEB", b"\xE9"):
            lba = struct.unpack_from("<I", s0, 446 + 8)[0]
            start = lba
        f.seek(start * 512)
        vbr = f.read(512)
    if vbr[3:11] == b"EXFAT   ":
        v = struct.unpack_from("<I", vbr, 100)[0]
    elif vbr[82:90] == b"FAT32   ":
        v = struct.unpack_from("<I", vbr, 67)[0]
    else:
        v = struct.unpack_from("<I", vbr, 39)[0]
    return "%08X" % v


def main(a):
    if len(a) == 2 and a[0] == "serial":
        print(serial(a[1]))
    elif len(a) == 3 and a[0] == "setserial":
        set_serial(a[1], a[2])
    elif len(a) == 1 and a[0] == "seal":                 # T358 review F5: stdin + the check line (coreapp/src/setloc.h setloc_pointer_seal): what a pointer that checks out looks like
        body = sys.stdin.read()
        sys.stdout.write(body + "check=%08X\n" % (zlib.crc32(body.encode()) & 0xFFFFFFFF))
    elif len(a) in (4, 5) and a[0] == "pointer" and a[1] in ("sd", "usb") and a[2] in ("flash", "multicore"):
        print("multicore=%s\nsettings=%s\nserial=%s" % (a[1], a[2], a[3]) + ("\nfolder=%s" % a[4] if len(a) == 5 else ""))
    else:
        raise SystemExit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
