"""Test fixtures made on the spot: nothing third-party is checked in. A D64 is built here (35 tracks, one PRG), a PRG is 29 bytes of BASIC."""
import os
import shutil

SECTORS = [21] * 17 + [19] * 7 + [18] * 6 + [17] * 5


def _off(track, sector):
    return (sum(SECTORS[:track - 1]) + sector) * 256


def make_d64(name, prg_name, prg_bytes):
    """A formatted 35 track image holding one closed PRG (track 17, sector 0 on, the BAM and the directory on track 18)."""
    img = bytearray(sum(SECTORS) * 256)
    bam = _off(18, 0)
    img[bam:bam + 2] = bytes([18, 1])
    img[bam + 2] = 0x41
    for t in range(1, 36):
        free = SECTORS[t - 1]
        e = bam + 4 * t
        img[e] = free
        img[e + 1:e + 4] = bytes([0xFF, 0xFF, (1 << (free - 16)) - 1 if free > 16 else 0])
    nm = name.upper().encode("latin-1")[:16].ljust(16, b"\xa0")
    img[bam + 0x90:bam + 0xA0] = nm
    img[bam + 0xA0:bam + 0xA2] = b"\xa0\xa0"
    img[bam + 0xA2:bam + 0xA4] = b"T1"
    img[bam + 0xA4:bam + 0xA9] = b"\xa02A\xa0\xa0"
    # the PRG: one sector at track 17 sector 0
    t, s = 17, 0
    body = prg_bytes[:254]
    o = _off(t, s)
    img[o:o + 2] = bytes([0, len(body) + 1])
    img[o + 2:o + 2 + len(body)] = body
    for (tt, ss) in ((17, 0),):
        e = bam + 4 * tt
        img[e] -= 1
        img[e + 1 + ss // 8] &= ~(1 << (ss % 8)) & 0xFF
    d = _off(18, 1)
    img[d:d + 2] = bytes([0, 0xFF])
    img[d + 2] = 0x82
    img[d + 3:d + 5] = bytes([t, s])
    img[d + 5:d + 21] = prg_name.upper().encode("latin-1")[:16].ljust(16, b"\xa0")
    img[d + 30:d + 32] = bytes([1, 0])
    return bytes(img)


HELLO_PRG = bytes([0x01, 0x08, 0x0B, 0x08, 0x0A, 0x00, 0x99, 0x22, 0x48, 0x49, 0x22, 0x00, 0x00, 0x00])


def make_stick(stick, roms_dir, core="diag", ovtest=False):
    """The USB stick of the test machine of a core (the cores of emu.CORES): games/ and its core folder. T336 S9: diag is the only core MultiCore builds; the sticks of the
    moved cores (blank ROM stand-ins, drive images, cartridge images) are made by their repositories' own tests."""
    shutil.rmtree(stick, ignore_errors=True)
    os.makedirs(os.path.join(stick, "games"))
    if core == "diag":                               # T260 D6: the diag core's tests, panels and presets are the folder cores/diag/sd of the repository, copied to the card as a tester does by FTP
        shutil.copytree(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "cores", "diag", "sd"), os.path.join(stick, "cores", "diag"))
        if ovtest:                                   # T336 D8: the overlay features run on diag's profile (the .cor of the test element is the only core file they need)
            make_ovtest_cor(stick, core)
        return
    raise ValueError("no test stick for the core \"%s\"" % core)


# T256: the overlay features (S3, S5, S10) run the SDK's example app linked with the test library (T239.5 D19: the SDK lane only; base 4.0 loads no library file, T239.3 D58: tests/ui/ovtest/build.sh links it
# through the example's TOML B; emu.py runs that image, ovtest_app) on the machine of the emulator profile named by the feature (diag) and a .cor that carries the UI TOML of the test element (tests/ui/ovtest/ovtest.toml). The .cor is made by the real
# packer (pack_large) on a stand-in bitstream (the tests of the packer's readers do the same: tests/coreapp/gen_bundle.py); the application reads the description from it at the hand-over path of
# the core's profile. The names are the core names the profiles hand over (cores/<core>/app/ue2emu.toml, `core`).
OVTEST_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ovtest")
OVTEST_NAMES = {"diag": "Port Diagnostics"}


def ovtest_app(core=None):
    """The image of the test app: the SDK example's app with the test library linked (tests/ui/ovtest/build.sh), or OVTEST_APP. `core` is the profile's name and does not change the image."""
    return os.environ.get("OVTEST_APP", os.path.join(os.path.dirname(os.path.abspath(__file__)), "build", "example_ovtest.elf"))


def _stand_in_bit():
    """A full bitstream of the packer's own test (T284: every core is a large core; the bits are synthetic: header, IDCODE, AXSS, frames, DESYNC)."""
    import test_cor_pack
    return test_cor_pack.full_bit(frames=40)


def make_ovtest_cor(stick, core):
    """stick/cores/<core>.cor: the description record that tests/ui/ovtest/build.sh compiled beside the image (<image>.desc: the [core] section of the profile, the picture and
    freeze sections, the example's menu and the element of ovtest.toml; the library is in the app the emulator runs, not in the .cor). Without that file only the element's TOML is compiled."""
    import sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
    import cor_pack
    import descrec
    side = os.path.splitext(ovtest_app(core))[0] + ".desc"
    desc = open(side, "rb").read() if os.path.exists(side) else descrec.compile_text(open(os.path.join(OVTEST_DIR, "ovtest.toml")).read())
    blob = cor_pack.pack_large(core, OVTEST_NAMES[core], "0.1", _stand_in_bit(), bytes(0x60 for _ in range(64)), desc=desc,
                               libs=[("example", [("corehooks", 1)], None)] if os.path.exists(side) else None)     # the record names the example's hooks library, which the app is linked with (TOML B of the example)
    os.makedirs(os.path.join(stick, "cores"), exist_ok=True)
    with open(os.path.join(stick, "cores", core + ".cor"), "wb") as f:
        f.write(blob)


def make_sd_dir(sd):
    """The SD card of the test machine: one program (nothing third-party)."""
    shutil.rmtree(sd, ignore_errors=True)
    os.makedirs(os.path.join(sd, "cards"))
    with open(os.path.join(sd, "cards", "sdgame.prg"), "wb") as f:
        f.write(HELLO_PRG)
    with open(os.path.join(sd, "sdhello.prg"), "wb") as f:
        f.write(HELLO_PRG)
