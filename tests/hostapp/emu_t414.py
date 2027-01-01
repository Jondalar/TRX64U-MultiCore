#!/usr/bin/env python3
"""T414 (S1, S2, S3, S9, S12): one ROM folder set in F8, searched before a core starts without a ROM it needs, on the REAL host image in ue2emu.

  tests/hostapp/emu_t414.py <images dir> <out dir> --kit=DIR [--screens=1080p60,480p60]

<images dir>: hostapp_emu.elf and registry.u2a of one build (tools/dev.sh riscv). --kit: roms/ (ci/emu_kit.sh KIT), flash.bin (ue2emu run --c64-roms) and cors/vc20.cor, a released
core that states its ROMs (built before T414). The ROM files are made up (right name and size). Pictures <out>/<screen>-<step>.png, <out>/report.txt. Exit 0 = no FAIL."""
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ARGV = sys.argv[1:]
MINE = {a.split("=")[0]: a.split("=", 1)[1] for a in ARGV if a.startswith("--") and "=" in a}
PLAIN = [a for a in ARGV if not a.startswith("--")]
if len(PLAIN) < 2 or "--kit" not in MINE:
    sys.exit(__doc__)
SCREENS = MINE.get("--screens", "1080p60,480p60").split(",")
sys.argv = ["walk", PLAIN[0], PLAIN[1], "--kit=" + MINE["--kit"], "--cors=none", "--no-page"]
sys.path[:0] = [HERE, os.path.join(ROOT, "tools")]
import emu_host040 as E4  # noqa: E402  (the media, the board and the emulator of the host's walks)

W, OUT, KIT, IMG, FAT, sh, row = E4.W, E4.OUT, E4.KIT, E4.IMG, E4.FAT, E4.sh, E4.row

shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), os.path.join(W, "hostapp_emu.elf"))
for mark, kind in (("TRXVSTAMP", "hostapp"), ("TRXHSTAMP", "host"), ("TRXBSTAMP", "bundle")):
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), kind]).decode().strip()
    sh([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", mark, "--version", ver])


def put(path, n=8192):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(bytes((i * 31 + len(path)) & 255 for i in range(256)) * (n // 256) + bytes(n % 256))


def media(tag):
    b = os.path.join(W, "flash-%s.bin" % tag)
    shutil.copy(os.path.join(KIT, "flash.bin"), b)
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    sh(FAT + ["section", b, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
    m = os.path.join(W, "menu.cfg")
    with open(m, "w") as f:
        f.write("countdown=0\ndirect=0\ndefault=0\ncore=/Usb0/cores/vc20.cor|Commodore VIC-20|||0|0\nend=1\n")
    sh(FAT + ["put", b, "trx/menu.cfg", m])
    sh(FAT + ["put", b, "boot.cfg", m])
    k = os.path.join(W, "ui.token")
    with open(k, "w") as f:
        f.write("trx_MadeUpKeyForTheTestsNotARealOne01234\n")
    sh(FAT + ["put", b, "trx/ui.token", k])
    s = os.path.join(W, "st-" + tag)
    os.makedirs(os.path.join(s, "cores"))
    shutil.copy(os.path.join(KIT, "cors", "vc20.cor"), os.path.join(s, "cores", "vc20.cor"))
    # "big": many files and no ROM (the walk that is cancelled); "partial": the KERNAL alone; "my ROM files": all three, in folders below it
    for i in range(1500):
        put(os.path.join(s, "big", "file-%04d.dat" % i), 16)
    put(os.path.join(s, "partial", "vc20", "kernal.bin"))     # a folder named as the core: taken whatever dumps the core lists (made-up bytes)
    put(os.path.join(s, "my ROM files", "vc20", "basic.bin"))
    put(os.path.join(s, "my ROM files", "vc20", "kernal.bin"))
    put(os.path.join(s, "my ROM files", "chips", "vc20", "char.bin"), 4096)
    return b, E4.mkimg("u0-" + tag, s, E4.U0_SER, "256M")


class Walk:
    def __init__(self, scr, tag, flash, stick):
        self.scr = scr
        self.b = E4.Board(tag, scr, flash, ["--usb", stick, "--usb-keyboard"])
        self.e = self.b.e

    def pic(self, step, wait=900):
        self.e.ctl("wait %d" % wait, 120)
        self.e.ctl("png " + os.path.join(OUT, "%s-%s.png" % (self.scr, step)))

    def focus(self):
        return "".join(x.get("title", "") for x in self.e.snap().get("items", []) if x.get("focused")).rstrip("/")

    def seek(self, name):
        for k in ["up"] * 30 + ["down"] * 30:
            if self.focus().lower() == name.lower():
                return
            self.e.key(k, 350)
        raise RuntimeError("no row %r: focus %r, screen %r path %r" % (name, self.focus(), self.e.snap().get("screen"), self.e.snap().get("path")))

    def keys(self, *ks, wait=700):
        for k in ks:
            self.e.key(k, wait)

    def state(self, name):
        return self.e.js("GET", "/v1/state/%s" % name)[1].get("value", "")

    def files(self, path):
        return sorted((x.get("n") or x.get("name", "")).lower() for x in self.e.js("GET", "/v1/list/files?path=%s" % path)[1].get("items", []))

    def cores_page(self):
        self.keys("f8", "1", wait=1500)
        self.seek("Cores and ROMs")
        self.keys("return", wait=5000)

    def pick(self, folder):
        """From Cores and ROMs: R, the folder of the stick, RETURN on "..".  """
        self.keys("r", wait=2000)
        self.keys(*["left"] * 3, wait=500)
        self.seek("USB0")
        self.keys("right", wait=1500)
        self.seek(folder)
        self.keys("right", wait=2500)
        self.seek("..")
        self.keys("return", wait=5000)

    def start(self, steps, frames=14, every=500):
        """F1, RETURN on the core; pictures while it starts."""
        self.keys("f1", wait=1500)
        self.e.key("return", 0)
        try:
            for i in range(frames):
                self.pic("%s-%02d" % (steps, i), every)
        except OSError:                                     # the emulator ends at the hand-over to the core: it holds no bitstream for it
            pass

    def end(self):
        self.e.stop()


def run(scr):
    flash, stick = media(scr)
    roms = "/Usb0/cores/vc20/roms"
    w = Walk(scr, "a", flash, stick)
    try:
        w.cores_page()
        w.pic("01-cores-no-folder")
        w.pick("big")
        w.pic("02-cores-folder-set")
        w.keys("r", wait=2000)
        w.pic("02b-pick-with-clear")
        w.keys("o", wait=3000)
        w.pic("02c-cleared")
        row("%s S15 R and O: no ROM folder, back on Cores and ROMs" % scr, w.state("roms.folder") == "" and w.e.snap().get("screen") == "settings/cores",
            "state %r screen %r" % (w.state("roms.folder"), w.e.snap().get("screen")))
        w.pick("big")
        row("%s S1 R sets the folder" % scr, w.state("roms.folder").lower() == "/usb0/big", "state %r" % w.state("roms.folder"))
        w.keys("f1", wait=1500)
        w.e.key("return", 0)
        ok = w.e.waitlog("[host] roms: 0 of 3", 60)
        w.pic("03-start-looking", 100)
        w.e.key("larrow", 0)
        w.pic("04-start-cancelled", 6000)
        row("%s S12 cancel in the search: back in the menu, no file" % scr, ok and not w.files(roms) and w.e.snap().get("screen") != "start",
            "screen %r roms %r" % (w.e.snap().get("screen"), w.files(roms)))
        w.keys("larrow", wait=2000)                     # "Any key returns to the menu."
        w.cores_page()
        w.pick("partial")
        w.start("05-not-found", frames=16, every=400)
        ok = w.e.waitlog("[host] roms: not found in /USB0/partial: basic.bin, char.bin", 90) and w.e.waitlog("[host] legacy handover", 90)
        row("%s S6 a ROM is not there: named, the start goes on" % scr, ok and "[host] roms: kernal.bin copied from" in w.e.text(), "")
    finally:
        w.end()
    w = Walk(scr, "b", flash, stick)
    try:
        w.cores_page()
        w.pic("06-cores-one-of-three")
        w.pick("my ROM files")
        w.pic("07-cores-folder-long-name")
        w.start("08-copy")
        ok = w.e.waitlog("[host] roms: char.bin copied from", 90)
        ok = ok and w.e.waitlog("[host] legacy handover", 90)
        row("%s S2 S9 an installed core of 0.11.0 gets its ROMs and starts" % scr, ok and "[host] roms: basic.bin copied from" in w.e.text(), "")
    finally:
        w.end()
    w = Walk(scr, "c", flash, stick)
    try:
        row("%s S3 the ROMs are in the core's folder" % scr, w.files(roms) == ["basic.bin", "char.bin", "kernal.bin"], "%r" % w.files(roms))
        w.start("09-next-start", frames=8)
        ok = w.e.waitlog("[host] roms: 3 of 3 there", 90)
        t = w.e.text()
        row("%s S3 the next start looks at the core's folder only" % scr, ok and "files looked at" not in t, "\n".join(l for l in t.splitlines() if "[host] roms" in l))
    finally:
        w.end()


if __name__ == "__main__":
    for scr in SCREENS:
        try:
            run(scr)
        except Exception as e:                                  # noqa: BLE001
            row("%s the walk ran to its end" % scr, False, "%s: %s" % (type(e).__name__, e))
    sys.exit(1 if any(r.startswith("FAIL") for r in E4.REP) else 0)
