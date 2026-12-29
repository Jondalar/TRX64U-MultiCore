#!/usr/bin/env python3
"""T358 B step 2: what emu_t358.sh needs for the media and the flash image.

  t358_media.py serial SRC.img OUT.img HEX   copy a disk image (MBR + one volume, as ue2emu --usb-dir builds it) and set the volume serial number: BS_VolID of FAT12/16 at 39,
                                             FAT32 at 67, exFAT at 100, of the volume in the first partition (or of sector 0, a volume with no table)
  t358_media.py multipart SRC OUT SPEC...    a card of several partitions (T358 D15, #504): the volume of SRC (MBR + one volume) copied into each partition whose SPEC is `fat:<hex serial>`, a partition of
                                             another kind for `junk` (type 0x07, a boot sector that is no FAT) or `linux` (type 0x83, empty); the table lists them in the order given
  t358_media.py cutdir IMG NAME              damage the folder NAME (8.3, upper case) of the root of a FAT16 or FAT32 image: its second cluster is no cluster any more, so a listing breaks there
  t358_media.py ptr FLASH TEXT [raw]         write /Flash/trx/settings.ptr (the pointer, with its check line; raw: as given) into the flash image (tests/updater/fatwrite.py put)
  t358_media.py file FLASH PATH              print the file /flash/PATH of the image ("NONE" when it is not there)
  t358_media.py hostcfg FLASH                the host.cfg of the image, "NONE" when it is not there
"""
import os
import struct
import subprocess
import zlib
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "updater"))
from fatread import flash_volume  # noqa: E402


def set_serial(src, out, hexs):
    with open(src, "rb") as f:
        m = f.read(512)
    start = 0
    if not (m[510:512] == b"\x55\xaa" and m[3:11] == b"EXFAT   ") and not (m[0] in (0xEB, 0xE9) and m[510:512] == b"\x55\xaa"):
        start = struct.unpack("<I", m[446 + 8:446 + 12])[0]          # the first partition of the table
    subprocess.check_call(["cp", "-c", src, out]) if sys.platform == "darwin" else subprocess.check_call(["cp", "--sparse=always", src, out])
    with open(out, "r+b") as f:
        f.seek(start * 512)
        v = f.read(512)
        if v[3:11] == b"EXFAT   ":
            off = 100
        elif v[82:87] == b"FAT32":
            off = 67
        else:
            off = 39
        f.seek(start * 512 + off)
        f.write(struct.pack("<I", int(hexs, 16)))
        if off != 100:
            f.seek(start * 512 + off - 1)
            f.write(b"\x29")                                         # the extended boot signature that says the serial is valid


def multipart(src, out, specs):
    with open(src, "rb") as f:
        m = f.read(512)
        start, length = struct.unpack("<II", m[446 + 8:446 + 16])
        f.seek(start * 512)
        vol = bytearray(f.read(length * 512))
    gap = 2048
    ents, pos = [], gap
    with open(out, "wb") as o:
        for sp in specs:
            kind, _, ser = sp.partition(":")
            if kind == "fat":
                v = bytearray(vol)
                off = 100 if v[3:11] == b"EXFAT   " else 67 if v[82:87] == b"FAT32" else 39
                v[off:off + 4] = struct.pack("<I", int(ser, 16))
                if off != 100:
                    v[off - 1] = 0x29
                typ = 0x07 if off == 100 else 0x0C if off == 67 else 0x06
            elif kind == "junk":
                v = bytearray(512 * 8)
                v[0:3] = b"\xeb\x52\x90"
                v[3:11] = b"NTFS    "
                v[510:512] = b"\x55\xaa"
                typ = 0x07
            else:
                v = bytearray(512 * 8)
                typ = 0x83
            o.seek(pos * 512)
            o.write(v)
            ents.append((typ, pos, len(v) // 512))
            pos += len(v) // 512 + gap
        mbr = bytearray(512)
        for i, (typ, st, ln) in enumerate(ents):
            mbr[446 + i * 16 + 4] = typ
            mbr[446 + i * 16 + 8:446 + i * 16 + 16] = struct.pack("<II", st, ln)
        mbr[510:512] = b"\x55\xaa"
        o.seek(0)
        o.write(mbr)
        o.truncate(pos * 512)


def cut_dir(img, name):
    with open(img, "r+b") as f:
        m = f.read(512)
        base = 0 if m[0] in (0xEB, 0xE9) else struct.unpack("<I", m[454:458])[0] * 512
        f.seek(base)
        v = f.read(512)
        spc, res, nfat, nroot, fs16 = v[13], struct.unpack("<H", v[14:16])[0], v[16], struct.unpack("<H", v[17:19])[0], struct.unpack("<H", v[22:24])[0]
        fat32 = fs16 == 0
        fsz = struct.unpack("<I", v[36:40])[0] if fat32 else fs16
        root = base + (res + nfat * fsz) * 512
        data = root + nroot * 32
        f.seek(data + (struct.unpack("<I", v[44:48])[0] - 2) * spc * 512 if fat32 else root)
        d = f.read(spc * 512 if fat32 else nroot * 32)
        e = next(d[i:i + 32] for i in range(0, len(d), 32) if d[i:i + 11] == name.encode().ljust(11) and d[i + 11] & 0x10)
        c = struct.unpack("<H", e[26:28])[0] | (struct.unpack("<H", e[20:22])[0] << 16 if fat32 else 0)
        w = 4 if fat32 else 2
        for k in range(nfat):
            f.seek(base + (res + k * fsz) * 512 + c * w)
            old = int.from_bytes(f.read(w), "little")
            if old & 0xFFF8 == 0xFFF8:
                raise SystemExit("cutdir: %s has one cluster only" % name)
            f.seek(-w, 1)
            f.write((1).to_bytes(w, "little"))


def main(a):
    if a[0] == "serial":
        set_serial(a[1], a[2], a[3])
    elif a[0] == "cutdir":
        cut_dir(a[1], a[2])
    elif a[0] == "multipart":
        multipart(a[1], a[2], a[3:])
    elif a[0] == "ptr":
        body = a[2]
        if len(a) < 4 or a[3] != "raw":                  # T358 review F5: the pointer ends with its check line (coreapp/src/setloc.h setloc_pointer_seal); "raw" writes the text as given (a damaged pointer)
            body += "check=%08X\n" % (zlib.crc32(body.encode()) & 0xFFFFFFFF)
        with tempfile.NamedTemporaryFile("w", delete=False) as t:
            t.write(body)
        subprocess.check_call([sys.executable, "-I", os.path.join(HERE, "..", "updater", "fatwrite.py"), "put", a[1], "trx/settings.ptr", t.name], stdout=subprocess.DEVNULL)
        os.unlink(t.name)
    elif a[0] in ("file", "hostcfg"):
        _, f = flash_volume(open(a[1], "rb").read())
        e = f.find(a[2] if a[0] == "file" else "trx/host.cfg")
        sys.stdout.write(f.read(e).decode() if e else "NONE\n")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
