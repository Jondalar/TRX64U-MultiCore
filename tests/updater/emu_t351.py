#!/usr/bin/env python3
"""The scenarios of emu_t351.sh (its header says how to call it). One function per scenario; each prints ok/FAIL lines and one PASS/FAIL line."""
import argparse
import concurrent.futures
import glob
import hashlib
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, "tools")]
import cor_pack  # noqa: E402
import emu_check  # noqa: E402
import test_trx_pkg  # noqa: E402
from fatread import Fat  # noqa: E402

UPD = "trx64host_update_0.4.0.ue2"
NAMES = ("a500", "a1200", "amiga", "apple2", "atari800", "bbc", "c128", "c264", "coleco", "cpc", "gameboy", "msx", "neogeo", "nes", "oric", "pcengine", "pet", "sms", "snes", "vc20", "zx", "zxnext")
CAPS = "24E40226"
A = None


def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def clone(src, dst):
    subprocess.check_call(["cp", "-c", src, dst])


class Run:
    """One scenario: its folder, its checks."""

    def __init__(self, name, title):
        self.name, self.title, self.bad, self.lines = name, title, 0, []
        self.d = os.path.join(A.out, name)
        shutil.rmtree(self.d, ignore_errors=True)
        os.makedirs(self.d)

    def ok(self, c, msg):
        self.lines.append(("  ok   " if c else "  FAIL ") + msg)
        self.bad += not c

    def emu(self, ctl, flash, sd=None, usb=None, extra=(), firmware=None, tag="", host=False, seconds=900):
        """Runs the emulator with a script; the images are used as given (clones). The flash after the run is flash_after<tag>.bin."""
        fa = os.path.join(self.d, "flash_after%s.bin" % tag)
        clone(flash, fa)
        clone(flash, os.path.join(self.d, "flash_before%s.bin" % tag))
        cp = os.path.join(self.d, "run%s.ctl" % tag)
        with open(cp, "w") as f:
            f.write(ctl.replace("@D@", self.d) + "quit\n")
        cmd = ["nice", "-n", "15", A.bin, "run", "--board", "c64u", "--caps", CAPS, "--headless", "--speed", "max", "--firmware", firmware or A.vendor110, "--roms", A.roms, "--c64-roms",
               "--flash", fa, "--script", cp, "--max-seconds", str(seconds)]
        cmd += ["--sd", sd] if sd else []
        for u in usb or []:
            cmd += ["--usb", u]
        with open(os.path.join(self.d, "emu%s.log" % tag), "w") as log:
            rc = subprocess.call(cmd + list(extra), stdout=log, stderr=subprocess.STDOUT, cwd=A.u)
        self.ok(rc == 0, "the script%s ran to its end (every page came as expected)" % (" " + tag if tag else ""))
        if rc:
            self.lines += ["    | " + x for x in self.log(tag).splitlines()[-32:]]
        return fa

    def log(self, tag=""):
        return open(os.path.join(self.d, "emu%s.log" % tag), errors="replace").read()

    def check(self, *args):
        r = subprocess.run([sys.executable, "-I", os.path.join(HERE, "emu_check.py"), self.d] + list(args), capture_output=True, text=True)
        self.lines += ["  " + x for x in r.stdout.splitlines()] + r.stderr.splitlines()
        self.bad += r.returncode != 0

    def firmware_same(self, a, b):
        x, y = open(a, "rb").read(), open(b, "rb").read()
        self.ok(x[:0x400000] == y[:0x400000], "bitstream, recovery and application (0x000000-0x3FFFFF) are byte-equal to before")
        self.ok(x[0xFE8000:] == y[0xFE8000:], "the settings of the old firmware are byte-equal to before")

    def done(self):
        print("\n== %s %s\n%s\n%s %s" % (self.name, self.title, "\n".join(self.lines), "FAIL" if self.bad else "PASS", self.name), flush=True)
        return self.bad


# ---- media -------------------------------------------------------------------------------------------------------------------------

def fill(name, files, dirs=()):
    """A folder with files (target name -> source path or bytes)."""
    d = os.path.join(A.w, "d_" + name)
    shutil.rmtree(d, ignore_errors=True)
    os.makedirs(d)
    for x in dirs:
        os.makedirs(os.path.join(d, x), exist_ok=True)
    for n, src in files.items():
        p = os.path.join(d, n)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        if isinstance(src, bytes):
            open(p, "wb").write(src)
        else:
            shutil.copy(src, p)
    return d


def image(name, folder, size, serial):
    """The folder as a disk image (the emulator builds it) with a volume serial number of its own."""
    w = os.path.join(A.w, "mk_" + name)
    shutil.rmtree(w, ignore_errors=True)
    os.makedirs(w)
    ctl = os.path.join(w, "q.ctl")
    open(ctl, "w").write("wait 1000\nquit\n")
    subprocess.run([A.bin, "run", "--board", "c64u", "--caps", CAPS, "--headless", "--speed", "max", "--firmware", A.vendor110, "--roms", A.roms, "--flash", os.path.join(w, "f.bin"),
                    "--usb-dir", "%s,size=%s" % (folder, size), "--usb-dir-work", os.path.join(w, "work"), "--script", ctl], cwd=A.u, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    img = os.path.join(A.w, name + ".img")
    clone(glob.glob(os.path.join(w, "work", "*", "image-1.img"))[0], img)
    subprocess.check_call([sys.executable, "-I", os.path.join(HERE, "t358_ptr.py"), "setserial", img, serial])
    shutil.rmtree(w)
    return img


def gpt(img, out):
    """The one partition of an image of image() as the only partition of a GPT disk (basic data, as Windows and macOS make a stick)."""
    with open(img, "rb") as f:
        first, n = struct.unpack("<II", f.read(512)[454:462])
        f.seek(first * 512)
        vol = f.read(n * 512)
    start, total = 2048, 2048 + n + 33
    ents = (bytes.fromhex("A2A0D0EBE5B9334487C068B6B72699C7") + b"T351-GPT-PART-01" + struct.pack("<QQQ", start, start + n - 1, 0) + "MULTICORE".encode("utf-16le").ljust(72, b"\0")).ljust(128 * 128, b"\0")

    def head(me, other, table):
        h = b"EFI PART" + struct.pack("<IIII", 0x10000, 92, 0, 0) + struct.pack("<QQQQ", me, other, 34, total - 34) + b"T351-GPT-DISK-01" + struct.pack("<QIII", table, 128, 128, zlib.crc32(ents))
        return (h[:16] + struct.pack("<I", zlib.crc32(h)) + h[20:]).ljust(512, b"\0")
    mbr = bytearray(512)
    mbr[446:462] = bytes([0, 0, 2, 0, 0xEE, 0xFF, 0xFF, 0xFF]) + struct.pack("<II", 1, total - 1)
    mbr[510:] = b"\x55\xaa"
    with open(out, "wb") as f:
        f.write(bytes(mbr) + head(1, total - 1, 2) + ents)
        f.seek(start * 512)
        f.write(vol + ents + head(total - 1, 1, total - 33))


def use(r, img, name):
    p = os.path.join(r.d, name + ".img")
    if p != img:
        clone(img, p)
    return p


def core(cid, seed, idcode=0x0362C093, fpga="xc7a50t"):
    return cor_pack.pack_large(cid, "Made-up " + cid, "0.0.%d" % seed, test_trx_pkg.bit_file(0x7265C265, 90000 + seed, idcode=idcode), bytes((i * 13 + seed) & 0xFF for i in range(4096)), fpga=fpga)


# ---- keys --------------------------------------------------------------------------------------------------------------------------

def nav(root, names, pick):
    """Commodore's menu button, the file browser, root entry `root` (SD, Flash, Temp, USB0), the file `pick` of the medium, Run Update."""
    i = sorted(names, key=str.lower).index(pick)
    return ("wait 20000\nbutton\nwait 2000\nkey return\nwait 2500\n" + "key down\n" * root + "wait 500\nkey return\nwait 3000\nkey return\nwait 2500\n" + "key down\n" * i +
            "wait 500\nkey return\nwait 3000\nkey return\n")


def png(n):
    return "png @D@/%s.png\n" % n


def page(text, keys="", pic="", ms=300000):
    return 'expect-c64 "%s" %d\nwait 600\n' % (text, ms) + (png(pic) if pic else "") + keys


RET, F1, RIGHT, DOWN, UP = "key return\n", "key f1\n", "key right\nwait 250\n", "key down\nwait 250\n", "key up\nwait 250\n"


def pages(medium=None, folder="", power="", cores="", pic=True, go=RIGHT + RET):
    """The questions and the summary; medium None = it is not asked, cores None = the same. The value is what is pressed in front of RETURN."""
    n = (lambda x: x if pic else "")
    t = ""
    if medium is not None:
        t += page("Where to install?", medium + (png("1b_medium") if medium and pic else "") + RET, n("1_medium"))
    if folder is not None:                                 # None: a medium without a serial number (T383 D8)
        t += page("Which folder?", folder + RET, n("2_folder"))
    t += page("What starts at power-on?", power + RET, n("3_power"))
    if cores is not None:
        t += page("the cores?", cores + RET, n("4_cores"))
    return t + page("Ready to install", go, n("5_ready"))


# ---- scenarios ---------------------------------------------------------------------------------------------------------------------

def green(path):
    """Pixels of the bar: the longest run of the C64's green in one line of the picture."""
    from PIL import Image
    im = Image.open(path).convert("RGB")
    w, h = im.size
    px = im.load()
    best = 0
    for y in range(0, h, 2):
        run = 0
        for x in range(w):
            r, g, b = px[x, y]
            if g > 100 and g > r + 40 and g > b + 40:
                run += 1
                best = max(best, run)
            else:
                run = 0
    return best


def host_apps(r, f, medium, folder="MultiCore"):
    """T383: registry.u2a and netdrives.u2a in <cores>/apps, also without copied cores; in the flash only netdrives.u2a, for cores of an older SDK."""
    m = emu_check.Medium(medium)
    try:
        for n in ("registry.u2a", "netdrives.u2a"):
            p = os.path.join(m.root, folder, "cores/apps", n)
            r.ok(os.path.isfile(p) and open(p, "rb").read() == open(os.path.join(A.pkg, n), "rb").read(), "%s is in the MultiCore folder" % n)
    finally:
        m.close()
    r.ok(not f.find("trx/registry.u2a") and f.find("trx/netdrives.u2a"), "the flash drive holds netdrives.u2a and no registry.u2a")


def s1_default():
    r = Run("s1_default", "S1 S2 S5: a stock firmware, SD card and USB stick, 22 cores; RETURN on every question; the pages, the bar")
    sd, usb = use(r, A.sd, "sd"), use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    frames = "".join("wait 1200\npng @D@/f%03d.png\nc64screen\n" % i for i in range(A.frames))
    fa = r.emu(nav(3, names, UPD) + pages(medium="") + frames + page("Installed", "", "9_installed") + 'expect-c64 "Rebooting" 30000\n', A.flash, sd=sd, usb=[usb])
    r.check("installed", "--bit", A.pkg + "/c64_basic.bit", "--app", A.pkg + "/hostapp.app", "--medium", usb, "--medium", sd, "--cores-src", A.src, "--cores", ",".join(n + ".cor" for n in NAMES), "--settings", "multicore")
    f = Fat(open(fa, "rb").read()[0x400000:0xFE8000])
    host_apps(r, f, usb)
    moved(r, usb, NAMES)
    rec = open(A.pkg + "/recovery_slot.app", "rb").read()
    r.ok(open(fa, "rb").read()[0x1E0000:0x1E0000 + len(rec)] == rec, "the recovery program is in its slot")
    # S5
    shots = [x for x in r.log().split("--- c64 ---")[1::2]]
    bars, seen, first = [], {}, 0
    for i, t in enumerate(shots[:A.frames]):
        bars.append(green(os.path.join(r.d, "f%03d.png" % i)))
        for key, pic in (("Saving your firmware", "6_saving"), ("ing the cores", "7_copying"), ("Writing the flash", "8_flash")):
            if key in t:
                seen.setdefault(key, []).append(i)
    r.ok(len(seen) >= 2, "frames of the work steps (moving 22 cores may fall between two): %s" % {k: len(v) for k, v in seen.items()})
    for key, pic in (("Saving your firmware", "6_saving"), ("ing the cores", "7_copying"), ("Writing the flash", "8_flash")):
        if key in seen:
            shutil.copy(os.path.join(r.d, "f%03d.png" % seen[key][len(seen[key]) // 2]), os.path.join(r.d, pic + ".png"))
    r.ok(all(a <= b for a, b in zip(bars, bars[1:])), "the bar never goes back over %d frames: %s" % (len(bars), sorted(set(bars))))
    r.ok(len(set(bars)) > 20, "it grows in %d steps" % len(set(bars)))
    r.ok(all("DO NOT SWITCH OFF!" in shots[i] for i in seen.get("Writing the flash", [])), "'DO NOT SWITCH OFF!' stands in every frame of the flash step")
    for p in glob.glob(r.d + "/f[0-9][0-9][0-9].png"):
        os.remove(p)
    shutil.copy(fa, os.path.join(A.w, "f_installed.bin"))
    clone(usb, os.path.join(A.w, "usb_installed.img"))
    clone(sd, os.path.join(A.w, "sd_installed.img"))
    return r.done()


def moved(r, medium, names, folder="MultiCore"):
    """T351 D23: the package lay on the medium: its cores left the package folder, the list there names where they are."""
    m = emu_check.Medium(medium)
    try:
        r.ok(not [n for n in os.listdir(m.root) if n.lower().endswith(".cor")], "no .cor is left in the package folder")
        p = os.path.join(m.root, "moved-cores.txt")
        have = sorted(open(p).read().split("\n")[:-1]) if os.path.isfile(p) else []
        r.ok(have == sorted("%s.cor|/%s/cores/%s.cor" % (n, folder, n) for n in names), "the list names %d moved cores (%s ...)" % (len(have), have[:1]))
        r.ok(not os.path.exists(os.path.join(m.root, "moved-cores.new")), "no unfinished list")
    finally:
        m.close()


def s13_again():
    r = Run("s13_again", "D23: the same update file runs again on the stick whose cores it moved: it finds all 22 where they are, for the same folder and for the SD card")
    names = ["!MultiCore", "moved-cores.txt", UPD, "registry.u2a", "netdrives.u2a"]                    # what the root of the stick holds now, folders first
    for tag, medium in (("_same", ""), ("_card", UP)):
        sd, usb = use(r, A.sd, "sd" + tag), use(r, os.path.join(A.w, "usb_installed.img"), "usb" + tag)
        r.emu(nav(3, names, UPD) + pages(medium=medium) + page("Installed", "", "9_installed"), A.flash, sd=sd, usb=[usb], tag=tag)
        m = emu_check.Medium(usb if tag == "_same" else sd)
        try:
            c = os.path.join(m.root, "MultiCore/cores")
            r.ok(all(os.path.isfile(os.path.join(c, n + ".cor")) and sha(os.path.join(c, n + ".cor")) == sha(os.path.join(A.src, n + ".cor")) for n in NAMES), "%s: all 22 cores are there, byte-equal" % tag[1:])
            menu = open(os.path.join(m.root, "MultiCore/trx/menu.cfg")).read()
            r.ok(all("/%s.cor|" % n in menu for n in NAMES), "%s: all 22 are in the boot menu" % tag[1:])
        finally:
            m.close()
        moved(r, usb, NAMES)
    return r.done()


def s13_edge():
    r = Run("s13_edge", "D23: an older core at the target is replaced, an equal one is left alone; when the list cannot be written, nothing leaves the package folder and the cores are copied")
    base = {UPD: os.path.join(A.pkgs, "rel.ue2")}
    base.update({n + ".cor": os.path.join(A.src, n + ".cor") for n in ("nes", "pet", "zx")})
    for tag, more in (("_old", {"MultiCore/cores/nes.cor": b"an older core" * 5000, "MultiCore/cores/pet.cor": os.path.join(A.src, "pet.cor")}), ("_nolist", {"moved-cores.txt/KEEP.TXT": b"a folder\n"})):
        usb = image("edge" + tag, fill("edge" + tag, dict(base, **more)), "128M", "5C5C0D0%d" % len(more))
        names = [n for n in base] + ["!MultiCore" if tag == "_old" else "!moved-cores.txt"]
        r.emu(nav(3, names, UPD) + page("Which folder?", RET) + page("What starts at power-on?", RET) + page("the cores?", RET, "4_cores" + tag) + page("Ready to install", RIGHT + RET) +
              page("Copying the cores" if tag == "_nolist" else "ing the cores", "", "7_work" + tag) + page("Installed", "", "9_installed" + tag), A.flash, usb=[usb], tag=tag)
        m = emu_check.Medium(usb)
        try:
            c = os.path.join(m.root, "MultiCore/cores")
            r.ok(all(sha(os.path.join(c, n + ".cor")) == sha(os.path.join(A.src, n + ".cor")) for n in ("nes", "pet", "zx") if os.path.isfile(os.path.join(c, n + ".cor"))) and
                 all(os.path.isfile(os.path.join(c, n + ".cor")) for n in ("nes", "pet", "zx")), "%s: the three cores of the package are in the folder, byte-equal" % tag[1:])
            left = sorted(n for n in os.listdir(m.root) if n.endswith(".cor"))
            r.ok(left == (["pet.cor"] if tag == "_old" else ["nes.cor", "pet.cor", "zx.cor"]), "%s: in the package folder: %s" % (tag[1:], left))
            r.ok(not [n for n in os.listdir(c) if n.endswith(".old")], "%s: no file put aside is left" % tag[1:])
        finally:
            m.close()
    return r.done()


def s2_host():
    r = Run("s2_host", "S2: the host starts on what s1_default left; with C= held it shows its menu")
    host(r, os.path.join(A.w, "f_installed.bin"), os.path.join(A.w, "sd_installed.img"), os.path.join(A.w, "usb_installed.img"), held=True)
    return r.done()


def host(r, flash, sd, usb, held=False):
    sd, usb = use(r, sd, "sd"), use(r, usb, "usb")
    prof = os.path.join(r.d, "prof")
    os.makedirs(prof)
    ctl = "hold cbm\nwait 9000\nrelease cbm\nwait 9000\n" if held else "wait 18000\n"          # C= held from power-on
    r.emu(ctl + png("host_1") + "key space\nwait 1500\n" + png("host_2") + "key runstop\nwait 2500\n" + png("host_3"), flash, sd=sd, usb=[usb],
          extra=["--trx-io=on", "--icap", "--cor-dir", prof, "--core-dir", prof], firmware=A.host_elf, tag="_host", seconds=400)
    r.lines += ["    | " + x for x in r.log("_host").splitlines() if re.search(r"direct boot|settings|menu rows|menu\.cfg|boot\.cfg|cores folder|entries", x)][:14]


def s3_other():
    r = Run("s3_other", "S3: F1 back through all the questions, then the other medium, the settings in the MultiCore folder, the boot menu at power-on, no cores")
    sd, usb = use(r, A.sd, "sd"), use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    fa = r.emu(nav(3, names, UPD) + page("Where to install?", RET) + page("Which folder?", RET) + page("What starts at power-on?", RET) + page("the cores?", F1) +
               page("What starts at power-on?", F1) + page("Which folder?", F1) + page("Where to install?", UP + RET) +
               page("Which folder?", DOWN + RET) + page("Name of the new folder", RET) + page("Type a name first.", F1) +              # an empty name, back to the list
               page("Which folder?", DOWN + RET) + page("Name of the new folder", "".join("key %s\nwait 250\n" % c for c in "ultix") + "key /\nwait 250\n" + png("2b_name") + "key del\nwait 250\n" + RET) +
               page("What starts at power-on?", F1) + page("Which folder?", png("2c_back") + RET) + page("Name of the new folder", RET) +      # back: the typed name is still there
               pages(folder=None, power=DOWN, cores=DOWN) + page("Installed", "", "9_installed"), A.flash, sd=sd, usb=[usb])
    r.check("installed", "--bit", A.pkg + "/c64_basic.bit", "--app", A.pkg + "/hostapp.app", "--medium", sd, "--medium", usb, "--cores-src", A.src, "--cores", "", "--settings", "multicore", "--direct", "0", "--folder", "ulti")
    f = Fat(open(fa, "rb").read()[0x400000:0xFE8000])
    host_apps(r, f, sd, "ulti")
    host(r, fa, sd, usb)
    return r.done()


def s3_folder():
    r = Run("s3_folder", "T383 D8: a folder that is on the card already is chosen; its file stays, the host starts from it")
    sd, usb = use(r, A.sd, "sd"), use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    fa = r.emu(nav(3, names, UPD) + pages(medium=UP, folder=DOWN + DOWN + png("2b_games"), cores=DOWN) + page("Installed", "", "9_installed"), A.flash, sd=sd, usb=[usb])
    r.check("installed", "--bit", A.pkg + "/c64_basic.bit", "--app", A.pkg + "/hostapp.app", "--medium", sd, "--medium", usb, "--cores-src", A.src, "--cores", "", "--folder", "GAMES")
    m = emu_check.Medium(sd)
    try:
        r.ok(open(m.root + "/GAMES/README.TXT", "rb").read() == b"a card in use\n", "the file in the folder is as it was")
        r.ok(not os.path.exists(m.root + "/MultiCore"), "no second folder MultiCore")
    finally:
        m.close()
    host(r, fa, sd, usb)
    return r.done()


def s4_cancel():
    r = Run("s4_cancel", "S4: Cancel on the summary, then the menu button there: flash, card and stick are byte-equal")
    sd, usb = use(r, A.sd, "sd"), use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    for tag, go in (("_return", "key return\n"), ("_button", "button\n")):
        fa = r.emu(nav(3, names, UPD) + pages(medium="", go=go) + page("Cancelled", "", "cancelled" + tag, 20000), A.flash, sd=sd, usb=[usb], tag=tag)
        for what, a, b in (("the flash (16 MiB)", fa, A.flash), ("the SD card", sd, A.sd), ("the USB stick", usb, A.usb)):
            r.ok(sha(a) == sha(b), "%s: %s is byte-equal to before" % (tag[1:], what))
    fa = r.emu(nav(3, names, UPD) + pages(medium=UP, pic=False) + page("ing the cores", "button\n") + page("Cancelled", "", "cancelled_copy", 120000), A.flash, sd=sd, usb=[usb], tag="_copy")
    r.ok(sha(fa) == sha(A.flash), "menu button while the cores are copied: the flash (16 MiB) is byte-equal to before")
    return r.done()


def s1_long():
    r = Run("s1_long", "S1: the longest names: a card of three partitions and a stick, the installation on /SD/Part2")
    sd, usb = use(r, A.sd3, "sd"), use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    r.emu(nav(3, names, UPD) + page("Where to install?", UP + png("1b_medium") + RET, "1_medium") +
          page("Which folder?", RET, "2_folder") +
          page("What starts at power-on?", RET, "3_power") + page("the cores?", RET, "4_cores") + page("Ready to install", RIGHT + png("5b_ready") + RET, "5_ready") + page("Saving your firmware", "wait 3000\n" + png("6_saving")) +
          page("ing the cores", "", "7_copying") + page("Installed", "", "9_installed"), A.flash, sd=sd, usb=[usb])
    vols = emu_check.Medium(sd)
    try:
        d = [v for v in vols.roots if os.path.isdir(os.path.join(v, "MultiCore", "cores"))]
        r.ok(len(d) == 1 and len([n for n in os.listdir(d[0] + "/MultiCore/cores") if n.endswith(".cor")]) == 23, "one partition of the card holds /MultiCore/cores with 23 .cor files")
        r.ok(d and sorted(n for n in os.listdir(d[0] + "/MultiCore/trx") if n in ("menu.cfg", "boot.cfg")) == ["boot.cfg", "menu.cfg"], "and /MultiCore/trx with boot.cfg and menu.cfg")
    finally:
        vols.close()
    return r.done()


def s1_other():
    r = Run("s1_other", "S1: cores for the other FPGA beside the file: some of them (the page says so), all of them (a question); both cancelled")
    far = {"idcode": 0x03631093, "fpga": "xc7a100t"}
    for tag, files in (("_some", {"nes.cor": core("nes", 1), "snes.cor": core("snes", 2, **far)}), ("_all", {"nes.cor": core("nes", 1, **far)})):
        files[UPD] = os.path.join(A.pkgs, "rel.ue2")
        usb = image("other" + tag, fill("other" + tag, files), "128M", "5C5C0B0%d" % len(files))
        fa = r.emu(nav(3, list(files), UPD) + page("Which folder?", RET) + page("What starts at power-on?", RET) +
                   (page("Not copied, for another FPGA: 1", RET, "4_cores_some") if tag == "_some" else page("another board. This is an XC7A50T.", RIGHT + RET, "4_cores_all")) +
                   page("1 core, " if tag == "_some" else "none", RET, "5_ready" + tag) + page("Cancelled", "", "", 20000), A.flash, usb=[usb], tag=tag)
        r.ok(sha(fa) == sha(A.flash), "%s: the flash is byte-equal to before" % tag[1:])
    return r.done()


def s6_noroom():
    r = Run("s6_noroom", "S6: no medium with room for the backup: the page, Try again, Cancel; nothing written")
    sd = use(r, A.sdfull, "sd")
    fa = r.emu(nav(0, [UPD, "ZZFILL.DAT"], UPD) + page("Backup: no room on /SD.", RET, "1_noroom") + page("Not installed", RIGHT + RET) + page("Cancelled", "", "", 20000), A.flash, sd=sd)
    r.ok(sha(fa) == sha(A.flash) and sha(sd) == sha(A.sdfull), "flash and card are byte-equal to before")
    return r.done()


def s6_unplug():
    r = Run("s6_unplug", "S6: the stick is pulled while the backup is written: the page says why; nothing written to the flash")
    usb = use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    fa = r.emu(nav(3, names, UPD) + pages(pic=False) + page("Saving your firmware", "wait 2000\nusb-unplug 1\n") + page("Not installed", "", "1_backup_failed") + page("Your firmware is as it was.", RET) +
               page("Nothing was written to the flash.", "", "", 20000), A.flash, usb=[usb])
    r.ok(sha(fa) == sha(A.flash), "the flash is byte-equal to before")
    return r.done()


def s6_copy():
    r = Run("s6_copy", "S6: one core cannot be written (a folder of its name lies there): the page names it; Cancel leaves the firmware, Go on installs")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    for tag, end in (("_cancel", RET + page("Cancelled", "", "", 20000)), ("_goon", RIGHT + RET + page("Installed", "", "2_installed"))):
        sd, usb = use(r, A.sdblock, "sd" + tag), use(r, A.usb, "usb" + tag)
        fa = r.emu(nav(3, names, UPD) + pages(medium=UP, pic=False) + page("Not every core was copied", end, "1_copy_failed"), A.flash, sd=sd, usb=[usb], tag=tag)
        if tag == "_cancel":
            r.firmware_same(fa, A.flash)
        else:
            d = open(fa, "rb").read()
            bit, app = (open(A.pkg + n, "rb").read() for n in ("/c64_basic.bit", "/hostapp.app"))
            r.ok(d[:len(bit)] == bit and d[0x220000:0x220000 + len(app)] == app, "Go on: the package is in the flash")
            m = emu_check.Medium(sd)                       # T383: the menu is in the folder
            try:
                menu = open(os.path.join(m.root, "MultiCore/trx/menu.cfg")).read()
                r.ok("/amiga.cor|" not in menu and "/nes.cor|" in menu, "the failed core is not in the menu, the others are")
            finally:
                m.close()
    return r.done()


def s6_gone():
    r = Run("s6_gone", "S6: the medium is pulled at the summary, after it was chosen: the page says that it is gone; nothing written")
    usb = use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    fa = r.emu(nav(3, names, UPD) + pages(pic=False, go="usb-unplug 1\nwait 1500\n" + RIGHT + RET) + page("The medium that you chose is gone,", RET, "1_gone") + page("Nothing was written to the flash.", "", "", 20000), A.flash, usb=[usb])
    r.ok(sha(fa) == sha(A.flash), "the flash is byte-equal to before")
    return r.done()


def s6_nomenu():
    r = Run("s6_nomenu", "S6: the flash drive takes no pointer (a folder of its name lies there): the page says why; Go on installs, the last page names the menu, not the old firmware")
    usb = use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    f0, keep = os.path.join(r.d, "f0.bin"), os.path.join(r.d, "keep.txt")
    clone(A.flash, f0)
    open(keep, "w").write("a folder\n")
    subprocess.check_call([sys.executable, "-I", os.path.join(HERE, "fatwrite.py"), "put", f0, "trx/settings.new/KEEP.TXT", keep], stdout=subprocess.DEVNULL)
    fa = r.emu(nav(3, names, UPD) + pages(pic=False, cores=DOWN) + page("The boot menu is not written", "c64screen\n" + RIGHT + RET, "1_nomenu") + page("Add your cores there.", "c64screen\n", "2_installed"), f0, usb=[usb])
    t = r.log()
    r.ok("The flash drive takes no file." in t, "the page gives the reason")
    r.ok("The boot menu could not be written." in t and "It starts your" not in t and "It starts Commodore" not in t, "the last page says so and does not name the old firmware as the one that starts")
    app = open(A.pkg + "/hostapp.app", "rb").read()
    r.ok(open(fa, "rb").read()[0x220000:0x220000 + len(app)] == app, "Go on: the package is in the flash")
    return r.done()


def s6_norec():
    r = Run("s6_norec", "S6: the recovery program cannot be written: the last page says so; an older menu.cfg is kept as menu.bak")
    old = os.path.join(r.d, "menu_old.cfg")
    open(old, "w").write("# TRX64 boot menu list\ndefault=0\ncore=/SD/cores/old.cor|Old||1|0|00000000\nend=1\n")
    files = {"norec.ue2": A.pkgs + "/norec.ue2", "MultiCore/trx/menu.cfg": old}            # T383: the list lies in the folder of the medium
    usb = image("norecusb", fill("norecusb", files), "128M", "5C5C0107")
    names = os.listdir(os.path.join(A.w, "d_norecusb"))
    fa = r.emu(nav(3, names, "norec.ue2") + pages(cores=None, pic=False) + page("The recovery program is missing.", "", "1_norec"), A.flash, usb=[usb])
    d = open(fa, "rb").read()
    m = emu_check.Medium(usb)
    try:
        t = m.root + "/MultiCore/trx/"
        r.ok(os.path.exists(t + "menu.bak") and open(t + "menu.bak").read() == open(old).read(), "menu.bak is the older list, byte-equal")
        r.ok("commodore-110.cor" in open(t + "menu.cfg").read(), "menu.cfg is the new one")
    finally:
        m.close()
    r.ok(d[0x21F000:0x21F010] == b"\xff" * 16, "no record stands beside the half recovery program")
    return r.done()


def s2_gpt():
    r = Run("s2_gpt", "S2: the update file on a GPT stick, no other medium: it installs there, the settings go to the flash (no question); a file with too long a name is counted; the host finds the cores")
    files = {UPD: os.path.join(A.pkgs, "rel.ue2"), "nes.cor": core("nes", 1), "z" * 66 + ".cor": core("snes", 2)}
    usb = os.path.join(r.d, "usb.img")
    gpt(image("gptsrc", fill("gptsrc", files), "128M", "5C5C0C01"), usb)
    fa = r.emu(nav(3, list(files), UPD) + page("One file is left out: its name", RIGHT + RET, "1_long") + page("What starts at power-on?", DOWN + RET, "2_power") + page("the cores?", RET) + page("Ready to install", RIGHT + RET, "5_ready") +
               page("Installed", "", "9_installed"), A.flash, usb=[usb])
    d = open(fa, "rb").read()
    r.ok("Where to keep settings?" not in r.log(), "the place of the settings is not asked")
    r.ok(emu_check.pointer(d).get("settings") == "flash", "the settings pointer says flash")
    m = emu_check.flash_file(d, "trx/menu.cfg") or ""
    r.ok("/USB0/MultiCore/cores/commodore-110.cor" in m and "/USB0/MultiCore/cores/nes.cor" in m, "menu.cfg names the old firmware and the core on the stick")
    vols = emu_check.Medium(usb)
    try:
        r.ok(sorted(n for n in os.listdir(vols.root + "/MultiCore/cores") if n.endswith(".cor")) == ["commodore-110.cor", "nes.cor"], "both are on the stick")
    finally:
        vols.close()
    host(r, fa, A.sdempty, usb)
    return r.done()


def s7_ours():
    r = Run("s7_ours", "S7 over MultiCore: a vendor firmware runs, the flash holds MultiCore, its application cannot be written: the application in the memory does not belong to the bitstream that runs and is not offered; the page's own words")
    usb = use(r, A.usbfail, "usb")
    names = os.listdir(os.path.join(A.w, "d_usbfail"))
    r.emu(nav(3, names, "fail.ue2") + page("Ready to update", RIGHT + RET) + page("Flash NOT complete", "c64screen\n", "1_failed"), os.path.join(A.w, "f_installed.bin"), usb=[usb])
    t = r.log()
    r.ok("Do not switch off!" in t and "MultiCore cannot start from memory." in t and "Start it now" not in t, "MultiCore cannot start from memory, only Try again is offered")
    r.ok(re.search(r"TRXBK\w+\.CFW", t) is not None and "Reformat" not in t, "the page names the backup a person can run and no vendor's update file")
    return r.done()


def s7_start():
    r = Run("s7_start", "S7: the application cannot be written: the old firmware starts out of the RAM with the flash broken; from there its own update file installs it again, the flash drive formatted")
    usb = use(r, A.usbfail, "usb")
    names = os.listdir(os.path.join(A.w, "d_usbfail"))
    old = os.path.basename(A.vendor110)
    fa = r.emu(nav(3, names, "fail.ue2") + pages(cores=None, pic=False) + page("Flash NOT complete", RET, "1_failed") + 'expect-c64 "Starting the old firmware" 20000\n' + png("2_starting"), A.flash, usb=[usb], tag="_broken")
    d, o = open(fa, "rb").read(), open(A.flash, "rb").read()
    r.ok(d[0x220000:0x220100] != o[0x220000:0x220100] and d[0x220000:0x240000] != o[0x220000:0x240000], "the application in the flash is broken at that moment (its header page: %s)" % d[0x220000:0x22000C].hex())
    r.ok(d[:0x1E0000] == o[:0x1E0000], "the bitstream in the flash is the old one")
    usb2 = use(r, A.usbfail, "usb2")
    fb = r.emu(nav(3, names, "fail.ue2") + pages(cores=None, pic=False) + page("Flash NOT complete", RET) + "wait 26000\nbutton\nwait 2500\n" + png("3_old_firmware_menu") + "screen\n" +
               "key return\nwait 2500\nkey down\nkey down\nkey down\nwait 500\nkey return\nwait 3000\nkey return\nwait 2500\n" + "key down\n" * (1 + sorted(names, key=str.lower).index(old)) + "wait 500\n" + png("4_browser") +
               "key return\nwait 3000\nkey return\n" + page("Reformat Flash Disk?", "key y\n", "5_reformat") + page("About to update", "key y\n", "6_update") +
               page("Flashing ESP32 Success!", "key return\n", "", 900000) +
               page("Reset Configuration", "key n\n", "7_config", 900000) + page("Turning OFF machine", "wait 3000\n", "8_done", 900000), A.flash, usb=[usb2], tag="", seconds=1500)
    d = open(fb, "rb").read()
    n = emu_check.old_parts(o)
    r.ok(d[:len(n[0])] == n[0], "Commodore's bitstream is in the flash (%d bytes)" % len(n[0]))
    r.ok(d[0x22000C:0x22000C + len(n[1])] == n[1], "Commodore's application is in the flash (%d bytes)" % len(n[1]))
    r.ok(emu_check.flash_file(d, "trx/menu.cfg") is None, "the flash drive was formatted: menu.cfg of the failed installation is gone")
    r.emu("wait 25000\nbutton\nwait 2500\nscreen\n" + png("9_after_power_on"), fb, tag="_after")
    return r.done()


def s7_control():
    r = Run("s7_control", "S7 control: one bit of the copy in the RAM is wrong: it is not started, the page says so")
    usb = use(r, A.usbfail, "usb")
    names = os.listdir(os.path.join(A.w, "d_usbfail"))
    r.emu(nav(3, names, "failmut.ue2") + pages(cores=None, pic=False) + page("Flash NOT complete", "c64screen\n", "1_no_copy") + page("cannot start from memory", RET) + 'expect-c64 "Writing the flash" 20000\n' +
          page("cannot start from memory", "c64screen\n", "2_again"), A.flash, usb=[usb])
    t = r.log()
    r.ok("Start it now" not in t and "Try again" in t, "'Start it now' is not offered, 'Try again' is, and it tries again")
    r.ok(re.search(r"TRXBK\w+\.CFW", t) is not None, "the page names the backup")
    return r.done()


def s9_many():
    r = Run("s9_many", "S9: 40 cores beside the update file: all copied, all in the host's menu")
    usb = use(r, A.usb40, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb40"))
    fa = r.emu(nav(3, names, UPD) + pages(power=DOWN) + page("Installed", "", "9_installed"), A.flash, usb=[usb])
    r.check("installed", "--bit", A.pkg + "/c64_basic.bit", "--app", A.pkg + "/hostapp.app", "--medium", usb, "--cores-src", os.path.join(A.w, "d_usb40"), "--cores", ",".join(n for n in names if n.endswith(".cor")), "--direct", "0", "--settings", "multicore")
    moved(r, usb, [n[:-4] for n in names if n.endswith(".cor")])
    host(r, fa, A.sdempty, usb)
    return r.done()


def medium_cfg(img):
    """menu.cfg and boot.cfg of the MultiCore folder on the medium."""
    m = emu_check.Medium(img)
    try:
        return [open(p, "rb").read() if os.path.isfile(p) else None for p in (m.root + "/MultiCore/trx/menu.cfg", m.root + "/MultiCore/trx/boot.cfg")]
    finally:
        m.close()


def s10_update():
    r = Run("s10_update", "S10: an update over MultiCore: the summary, the backup, the flash; the menu and the flash drive stay")
    usb = use(r, os.path.join(A.w, "usb_installed.img"), "usb")
    names = os.listdir(os.path.join(A.w, "d_usb")) + ["MultiCore"]
    raw = bytearray(open(os.path.join(A.w, "f_installed.bin"), "rb").read())
    raw[0x260000] ^= 1                                          # so that the check sees the application written again
    f0 = os.path.join(r.d, "f0.bin")
    open(f0, "wb").write(raw)
    n = sorted(x for x in names if x != "MultiCore")            # folders first
    before = medium_cfg(usb)
    keys = nav(3, n, UPD).replace("wait 3000\nkey return\nwait 2500\n", "wait 3000\nkey return\nwait 2500\nkey down\n", 1)
    fa = r.emu(keys + page("Ready to update", RIGHT + RET, "5_ready") + page("Saving your firmware", "wait 2000\n" + png("6_saving")) + page("Writing the flash", "wait 2000\n" + png("8_flash")) +
               page("Updated", "", "9_updated"), f0, usb=[usb])
    d, o = open(fa, "rb").read(), open(f0, "rb").read()
    app = open(A.pkg + "/hostapp.app", "rb").read()
    r.ok(d[0x220000:0x220000 + len(app)] == app, "the application is the package's")
    r.ok(d[0xFE8000:] == o[0xFE8000:], "the settings pages are as they were")
    r.ok(emu_check.flash_file(d, "trx/menu.cfg") == emu_check.flash_file(o, "trx/menu.cfg") and emu_check.flash_boot_cfg(d) == emu_check.flash_boot_cfg(o), "the flash drive's menu.cfg and boot.cfg are as they were")
    r.ok(before[0] and medium_cfg(usb) == before, "menu.cfg and boot.cfg of the MultiCore folder on the stick are as they were")
    m = emu_check.Medium(usb)
    try:
        r.ok(len(glob.glob(m.root + "/TRXBK*.CFW")) == 1, "one backup with its restore bundle in the root of the stick")
    finally:
        m.close()
    return r.done()


def s10_restore():
    r = Run("s10_restore", "S10: the way back: the restore bundle s1_default made, with the question for the settings")
    m = emu_check.Medium(os.path.join(A.w, "usb_installed.img"))
    try:
        b = open(glob.glob(m.root + "/MultiCore/cores/TRXBK*.CFW")[0], "rb").read()
    finally:
        m.close()
    f0 = os.path.join(A.w, "f_installed.bin")
    for tag, first, title in (("_yes", DOWN, "The firmware and your settings"), ("_no", "", "The firmware, without its settings")):
        raw = bytearray(open(f0, "rb").read())
        raw[0xFF0000:0xFF0010] = b"\x00" * 16                   # a settings page that differs from the backup's
        f1 = os.path.join(r.d, "f1%s.bin" % tag)
        open(f1, "wb").write(raw)
        usb = image("rest" + tag, fill("rest" + tag, {"restore.ue2": b[36:]}), "64M", "5C5C0A0%d" % len(tag))      # 1.1.0 runs a .ue2 (no pre-header)
        fa = r.emu(nav(3, ["restore.ue2"], "restore.ue2") + page("Restore your", first + (png("2b_settings") if first else "") + RET, "2_settings") + page(title, RIGHT + RET, "5_ready" + tag) +
                   page("Restored", "", "9_restored" + tag), f1, usb=[usb], tag=tag)
        d, o = open(fa, "rb").read(), open(A.flash, "rb").read()
        p = emu_check.old_parts(o)
        r.ok(d[:len(p[0])] == p[0] and d[0x22000C:0x22000C + len(p[1])] == p[1], "%s: Commodore's bitstream and application are back" % tag[1:])
        r.ok(d[0x21F000:0x220000] == b"\xff" * 4096, "%s: no guard record is left" % tag[1:])
        r.ok((d[0xFF0000:0xFF1000] == o[0xFF0000:0xFF1000]) == (tag == "_yes"), "%s: the settings page is %s" % (tag[1:], "the backup's" if tag == "_yes" else "as it was before the restore"))
    return r.done()


def s12(kind):
    title = {"usbkey": "a USB keyboard alone", "joy": "a joystick in port 2 alone"}[kind]
    r = Run("s12_" + kind, "S12: every page with " + title)
    sd, usb = use(r, A.sd, "sd"), use(r, A.usb, "usb")
    names = os.listdir(os.path.join(A.w, "d_usb"))
    k = (lambda x: "usbkey %s\nwait 300\n" % x) if kind == "usbkey" else (lambda x: "joy 2 %s\nwait 300\n" % ("fire" if x == "return" else x))
    ret = k("return")
    r.emu(nav(3, names, UPD) + page("Where to install?", k("up") + k("down") + ret, "1_medium") + page("Which folder?", k("down") + k("up") + ret) + page("What starts at power-on?", k("down") + ret) +
          page("the cores?", k("down") + ret) + page("Ready to install", k("right") + png("5_ready") + ret) + page("Installed", "", "9_installed"), A.flash, sd=sd, usb=[usb],
          extra=["--usb-keyboard"] if kind == "usbkey" else [])
    r.check("installed", "--bit", A.pkg + "/c64_basic.bit", "--app", A.pkg + "/hostapp.app", "--medium", usb, "--medium", sd, "--cores-src", A.src, "--cores", "", "--direct", "0", "--settings", "multicore")
    return r.done()


def s14_release():
    """The archive people download, unpacked into the root of a stick (--release-zip). The .cfw beside the .ue2 is the installer itself: its name says nothing the installer knows (T53 D6, 2026-12-30)."""
    import zipfile
    r = Run("s14_release", "the archive of a release as it is: installed from its .ue2; the diag core and the applications are on the stick, the installer's own .cfw is no core")
    with zipfile.ZipFile(A.release_zip) as z:
        files = {n.split("/", 1)[1]: z.read(n) for n in z.namelist()}
    ue2 = [n for n in files if n.endswith(".ue2")][0]
    usb = image("release", fill("release", files), "1G", "5C5C0114")
    # the browser of Commodore's firmware lists what it can open and the rest alike: the place of the .ue2 is its place in the folder
    fa = r.emu(nav(3, list(files), ue2) + pages() + page("Installed", "", "9_installed") + 'expect-c64 "Rebooting" 30000\n', A.flash, usb=[usb])
    after = open(fa, "rb").read()
    r.ok(after[:0x10000] != open(A.flash, "rb").read()[:0x10000], "the flash has another bitstream than before")
    app = files["hostrecovery.bin"]
    r.ok(after[0x220000:0x220000 + len(app)] == app, "the application at 0x220000 is the archive's hostrecovery.bin")
    m = emu_check.Medium(usb)
    try:
        c = os.path.join(m.root, "MultiCore/cores")
        have = sorted(n for n in os.listdir(c) if os.path.isfile(os.path.join(c, n)))
        r.ok("diag.cor" in have and open(os.path.join(c, "diag.cor"), "rb").read() == files["diag.cor"], "diag.cor is in the cores folder, byte for byte")
        r.ok(not [n for n in have if "install" in n.lower()], "the installer did not take itself for a core: %s" % have)
        r.ok(all(open(os.path.join(c, "apps", n), "rb").read() == files[n] for n in files if n.endswith(".u2a")), "the .u2a are in apps")
        menu = open(os.path.join(m.root, "MultiCore/trx/menu.cfg"), errors="replace").read()
        r.ok("diag.cor" in menu and "install" not in menu.lower() and "commodore-110.cor" in menu, "the boot menu has the old firmware and the diag core, and no installer")
    finally:
        m.close()
    return r.done()


SCENARIOS = {
    "s1_default": s1_default, "s1_long": s1_long, "s1_other": s1_other, "s2_host": s2_host, "s13_again": s13_again, "s13_edge": s13_edge, "s3_other": s3_other, "s3_folder": s3_folder, "s4_cancel": s4_cancel, "s6_noroom": s6_noroom, "s6_unplug": s6_unplug, "s6_copy": s6_copy, "s7_start": s7_start,
    "s2_gpt": s2_gpt, "s6_gone": s6_gone, "s6_nomenu": s6_nomenu, "s6_norec": s6_norec, "s7_ours": s7_ours,
    "s7_control": s7_control, "s9_many": s9_many, "s10_update": s10_update, "s10_restore": s10_restore, "s12_usbkey": lambda: s12("usbkey"), "s12_joy": lambda: s12("joy"),
    "s14_release": s14_release,
}
AFTER_S1 = ("s13_again", "s2_host", "s7_ours", "s10_update", "s10_restore")


def prepare():
    """The stock flash after the firmware's first boot, the media."""
    raw = os.path.join(A.w, "raw.bin")
    subprocess.check_call([sys.executable, "-I", os.path.join(HERE, "make_flash.py"), "vendor", A.vendor110, raw], stdout=subprocess.DEVNULL)
    ctl = os.path.join(A.w, "prep.ctl")
    open(ctl, "w").write("wait 30000\nquit\n")
    A.flash = os.path.join(A.w, "flash.bin")
    clone(raw, A.flash)
    subprocess.run([A.bin, "run", "--board", "c64u", "--caps", CAPS, "--headless", "--speed", "max", "--firmware", A.vendor110, "--roms", A.roms, "--c64-roms", "--flash", A.flash, "--script", ctl], cwd=A.u,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    A.src = os.path.join(A.w, "src")
    os.makedirs(A.src, exist_ok=True)
    for i, n in enumerate(NAMES):
        open(os.path.join(A.src, n + ".cor"), "wb").write(core(n, i))
    rel = os.path.join(A.pkgs, "rel.ue2")
    bundle = {n + ".cor": os.path.join(A.src, n + ".cor") for n in NAMES}
    bundle.update({UPD: rel, "registry.u2a": A.pkg + "/registry.u2a", "netdrives.u2a": A.pkg + "/netdrives.u2a"})
    A.usb = image("usb", fill("usb", bundle), "8G", "5C5C0101")
    A.sdempty = image("sdempty", fill("sdempty", {}), "64M", "5C5C0100")
    A.sd = image("sd", fill("sd", {"GAMES/README.TXT": b"a card in use\n"}), "4G", "5C5C0102")
    part = image("sdpart", fill("sdpart", {}), "256M", "5C5C0103")
    A.sd3 = os.path.join(A.w, "sd3.img")
    subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tests", "hostapp", "t358_media.py"), "multipart", part, A.sd3, "fat:5C5C0111", "fat:5C5C0112", "fat:5C5C0113"], stdout=subprocess.DEVNULL)
    A.sdfull = image("sdfull", fill("sdfull", {UPD: rel, "ZZFILL.DAT": b"\x00" * (50 << 20)}), "64M", "5C5C0104")
    A.sdblock = image("sdblock", fill("sdblock", {"MultiCore/cores/amiga.cor/KEEP.TXT": b"a folder\n"}), "256M", "5C5C0105")
    A.usbfail = image("usbfail", fill("usbfail", {"fail.ue2": A.pkgs + "/fail.ue2", "failmut.ue2": A.pkgs + "/failmut.ue2", "norec.ue2": A.pkgs + "/norec.ue2", os.path.basename(A.vendor110): A.vendor110}), "128M", "5C5C0106")
    A.usb40 = image("usb40", fill("usb40", dict({"core%02d.cor" % i: core("core%02d" % i, 40 + i) for i in range(1, 41)}, **{UPD: rel})), "256M", "5C5C0107")


def main():
    global A
    ap = argparse.ArgumentParser()
    for n in ("pkgs", "pkg", "vendor110", "out"):
        ap.add_argument("--" + n, required=True)
    ap.add_argument("--host-elf")
    ap.add_argument("--release-zip", default="", help="s14_release: TRX64-MC-<version>-50T.zip")
    ap.add_argument("--only", default="")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--frames", type=int, default=150)
    A = ap.parse_args()
    for n in ("pkgs", "pkg", "vendor110", "out"):
        setattr(A, n, os.path.abspath(getattr(A, n)))
    A.host_elf = os.path.abspath(A.host_elf or A.pkg + "/hostapp_emu.elf")
    A.u = os.environ.get("UE2EMU_DIR") or os.path.join(ROOT, "..", "u64-emulator")
    A.bin = os.path.join(A.u, "target", "release", "ue2emu")
    A.roms = os.path.join(A.u, "firmware", "1541ultimate", "roms")
    for p in (A.bin, A.vendor110, A.host_elf, A.pkgs + "/rel.ue2", A.pkg + "/c64_basic.bit"):
        if not os.path.isfile(p):
            sys.exit("emu_t351: %s is not there" % p)
    A.w = os.path.join(A.out, "work")
    os.makedirs(A.w, exist_ok=True)
    prepare()
    want = [s for s in A.only.split(",") if s] or [s for s in SCENARIOS if s != "s14_release" or A.release_zip]
    unknown = [s for s in want if s not in SCENARIOS]
    if unknown:
        sys.exit("emu_t351: unknown scenario %s" % unknown)
    fails = 0
    if [s for s in want if s in AFTER_S1] and "s1_default" not in want and not os.path.isfile(os.path.join(A.w, "f_installed.bin")):
        want.insert(0, "s1_default")
    for group in ([s for s in want if s == "s1_default"], [s for s in want if s != "s1_default"]):
        with concurrent.futures.ThreadPoolExecutor(A.jobs) as ex:
            for f in [ex.submit(SCENARIOS[s]) for s in group]:
                fails += f.result() != 0
    print("\nemu_t351: %d of %d scenarios failed" % (fails, len(want)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
