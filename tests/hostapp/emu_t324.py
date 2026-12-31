#!/usr/bin/env python3
"""T324 S5, S9, S10, S14, S15: the SDK's sample application (app/sdkpkg/example-app) on the REAL host image in ue2emu, and in a core's menu.

  tests/hostapp/emu_t324.py <images dir> <out dir> --kit=DIR [--screens=1080p60,480p60] [--core=DIR]

F10 is pressed on an emulated USB keyboard (the C64 keyboard has none); the menu button is the board's.
<images dir>: hostapp_emu.elf, registry.u2a, unzip.u2a and sample.u2a of one build (tools/dev.sh riscv). --kit: ci/emu_kit.sh (its cors/vc20.cor is what the host starts with).
--core: the folder `new` of a run of tests/sdk_minimal/run.sh (app.elf, example.cor, repo/): the sample is then started in that core's menu too.
Pictures <out>/<screen>-<step>.png, <out>/report.txt. What a row can check by itself it checks over the board's HTTP and console; what a screen shows is checked by looking at the pictures.
Exit 0 = no FAIL."""
import os
import shlex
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
CORE = os.path.abspath(MINE["--core"]) if "--core" in MINE else ""
sys.argv = ["walk", PLAIN[0], PLAIN[1], "--kit=" + MINE["--kit"], "--cors=none", "--no-page"]
sys.path[:0] = [HERE, os.path.join(ROOT, "tools")]
import emu_host040 as E4  # noqa: E402  (the media, the board and the emulator of the host's walks; it makes <out>/work anew)

W, OUT, KIT, IMG, FAT, sh, row = E4.W, E4.OUT, E4.KIT, E4.IMG, E4.FAT, E4.sh, E4.row
LOADED = "[app] sample v1.0 loaded"

shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), os.path.join(W, "hostapp_emu.elf"))
for mark, kind in (("TRXVSTAMP", "hostapp"), ("TRXHSTAMP", "host"), ("TRXBSTAMP", "bundle")):
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), kind]).decode().strip()
    sh([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", mark, "--version", ver])


def put(path, data=b"made up\n" * 75):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def token(flash):
    k = os.path.join(W, "ui.token")
    put(k, b"trx_MadeUpKeyForTheTestsNotARealOne01234\n")
    sh(FAT + ["put", flash, "trx/ui.token", k])


def host_flash(tag):
    b = os.path.join(W, "flash-%s.bin" % tag)
    shutil.copy(os.path.join(KIT, "flash.bin"), b)
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    sh(FAT + ["section", b, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
    m = os.path.join(W, "menu.cfg")
    put(m, b"countdown=0\ndirect=0\ndefault=0\ncore=/Usb0/cores/vc20.cor|Commodore VIC-20|||0|0\nend=1\n")
    sh(FAT + ["put", b, "trx/menu.cfg", m])
    sh(FAT + ["put", b, "boot.cfg", m])
    token(b)
    return b


def host_stick(tag):
    s = os.path.join(W, "st-" + tag)
    os.makedirs(os.path.join(s, "cores", "apps"))
    shutil.copy(os.path.join(KIT, "cors", "vc20.cor"), os.path.join(s, "cores", "vc20.cor"))
    for f in ("sample.u2a", "unzip.u2a"):
        shutil.copy(os.path.join(IMG, f), os.path.join(s, "cores", "apps", f))
    put(os.path.join(s, "files", "notes.txt"))
    return E4.mkimg("u0-" + tag, s, E4.U0_SER, "256M")


class Walk:
    def __init__(self, scr, e):
        self.scr, self.e = scr, e

    def pic(self, step, wait=900):
        self.e.ctl("wait %d" % wait, 120)
        self.e.ctl("png " + os.path.join(OUT, "%s-%s.png" % (self.scr, step)))

    def keys(self, *ks, wait=600):
        for k in ks:
            if k == "f10":                                  # the C64 keyboard has none: the USB keyboard's
                r = self.e.ctl("usbkey f10")
                if "err" in r:
                    raise RuntimeError("usbkey f10: " + r.strip())
                self.e.ctl("wait %d" % wait, 60)
            else:
                self.e.key(k, wait)

    def focus(self):
        return "".join(x.get("title", "") for x in self.e.snap().get("items", []) if x.get("focused")).rstrip("/")

    def seek(self, name):
        """The cursor onto the row of that title; False when the list has none."""
        for k in ["up"] * 8 + ["down"] * 20:
            if self.focus().lower() == name.lower():
                return True
            self.e.key(k, 350)
        return self.focus().lower() == name.lower()

    def browse_to_notes(self, up=3):
        """From any page: the File Browser with the cursor on USB0/files/notes.txt. up: the folders to climb first (the host's browser keeps its folder; a core's opens at the root, where <- closes the menu)."""
        self.keys("f1", "f3", wait=1500)
        self.keys(*["larrow"] * up, wait=500)
        for name in ("USB0", "files", "notes.txt"):
            self.check("S1 the File Browser at %s" % name, self.seek(name), "focus=%r" % self.focus())
            if name != "notes.txt":
                self.keys("return", wait=1500)

    def state(self, name):
        """The value of a state of the application; None while it is not loaded."""
        st, j = self.e.js("GET", "/v1/state/" + name)
        return j.get("value") if st == 200 else None

    def loads(self):
        return self.e.text().count(LOADED)

    def check(self, name, ok, ev=""):
        row("%s %s" % (self.scr, name), ok, ev)

    def optional(self, key):
        """A key the emulator's keyboard may not have."""
        try:
            self.keys(key)
            return True
        except RuntimeError:
            return False


def type_text(w, text):
    w.keys(*["space" if c == " " else c for c in text], wait=350)


def host_walk(scr):
    b = E4.Board("t324", scr, host_flash(scr), ["--usb", host_stick(scr), "--usb-keyboard"])
    w = Walk(b.scr, b.e)
    try:
        w.keys("f6", wait=3000)
        w.pic("01-f6-apps")
        w.keys("return", wait=3000)
        w.pic("02-sample")
        w.check("S5 the sample starts from F6", w.loads() == 1 and w.state("sample.order") == "First to last", "order=%r" % w.state("sample.order"))
        w.keys("return", wait=1500)
        w.pic("03-list")
        w.keys("down", "return", wait=1200)
        w.pic("04-list-taken")
        w.keys("larrow", "down", "return", wait=1200)
        w.pic("05-setting")
        w.check("S9 list and setting", w.state("sample.order") == "Last to first", "order=%r" % w.state("sample.order"))
        w.keys("down", "return", wait=3000)
        w.pic("06-svc")
        info = w.e.js("GET", "/v1/info")[1].get("version")
        w.check("S14 the svc answer is the network's", w.state("sample.board") == info, "sample.board=%r, /v1/info version=%r" % (w.state("sample.board"), info))
        w.keys("2", wait=2000)
        w.pic("07-text")
        type_text(w, "hello wrold")
        w.keys("left", "left", "left", "del", "right", wait=400)          # "wrold" -> "world": the r goes, typed again behind the o
        w.keys("r", wait=400)
        w.pic("08-text-typed")
        w.keys("return", wait=800)
        type_text(w, "second line")
        w.pic("09-text-kept")
        w.keys("runstop", wait=1200)
        w.pic("10-text-runstop")
        w.check("S10 RUN/STOP stays with the text screen", w.state("sample.order") is not None, "the application is open")
        if w.optional("ctrl"):
            w.pic("11-text-ctrl")
        w.keys("larrow", wait=1200)
        w.pic("12-text-esc")
        w.check("S10 ESC stays with the text screen", w.state("sample.order") is not None, "the application is open")
        w.e.ctl("button")
        w.e.ctl("wait 4000", 60)
        w.pic("13-closed-button")
        w.check("S10 the menu button closes the text screen", w.state("sample.order") is None, "sample.order=%r" % w.state("sample.order"))
        # start three times again: closed with ESC (<-), with F10 on the text screen, and with ESC after the list page
        for n, way in ((1, ("larrow",)), (2, ("2", "f10")), (3, ("return", "larrow", "larrow"))):
            if n == 1:
                w.keys("f1", "f6", wait=2500)
                w.pic("14-back-on-f6")
            else:
                w.keys("f1", "f6", wait=2500)
            w.keys("return", wait=3000)
            open_ = w.state("sample.order")
            w.pic("15-again%d" % n)
            w.keys(*way, wait=1500)
            w.e.ctl("wait 2500", 60)
            w.pic("16-again%d-closed" % n)
            w.check("S13 start %d again, closed with %s" % (n, "+".join(way)), open_ == "First to last" and w.state("sample.order") is None and w.loads() == n + 1,
                    "open=%r after=%r loads=%d" % (open_, w.state("sample.order"), w.loads()))
        # the file action: the File Browser on a .txt file
        w.browse_to_notes()
        w.pic("17-browser-txt")
        w.keys("return", wait=4000)
        w.pic("18-file-action")
        w.check("S1 RETURN on a .txt file starts the sample", w.loads() == 5, "loads=%d" % w.loads())
        w.keys("return", wait=2500)
        w.pic("19-file-action-answered")
        w.keys("f10", wait=4000)
        w.pic("20-file-action-closed")
        w.check("S6 closed after the file action", w.state("sample.order") is None, "sample.order=%r" % w.state("sample.order"))
    except Exception as x:
        w.check("walk", False, repr(x))
    finally:
        b.e.kill()


def core_walk(scr):
    """The same .u2a in the menu of a core built from the SDK package of this tree: the sample adds no menu row, its way in is its file action."""
    flash = os.path.join(W, "flash-core-%s.bin" % scr)
    shutil.copy(os.path.join(KIT, "flash.bin"), flash)
    token(flash)
    stick = os.path.join(W, "st-core-" + scr)
    os.makedirs(os.path.join(stick, "cores", "apps"))
    shutil.copy(os.path.join(CORE, "example.cor"), os.path.join(stick, "cores", "example.cor"))
    shutil.copy(os.path.join(IMG, "sample.u2a"), os.path.join(stick, "cores", "apps", "sample.u2a"))
    put(os.path.join(stick, "files", "notes.txt"))
    repo, sdk = os.path.join(CORE, "repo"), [os.path.join(CORE, "sdk", d) for d in os.listdir(os.path.join(CORE, "sdk"))][0]
    tool = [sys.executable, "-I", os.path.join(repo, "tools", "ue2emu_core.py")]
    env = dict(os.environ, SDK_TOOLS=os.path.join(sdk, "tools"))
    facts = subprocess.run(tool + ["direct", "example", os.path.join(CORE, "example.cor")], capture_output=True, text=True, env=env, check=True).stdout
    f = dict(x.split("=", 1) for x in shlex.split(facts) if "=" in x)
    prof = os.path.join(W, "core.toml")
    open(prof, "w").write("".join(part for part in __import__("re").split(r"(?m)^(?=\[)", open(f["prof"]).read()) if not part.startswith("[round]")))
    fw = os.path.join(W, "core.elf")
    subprocess.run(tool + ["firmware", os.path.join(CORE, "example.cor"), os.path.join(CORE, "app.elf"), fw], capture_output=True, env=env, check=True)
    EW = E4.EW
    e = E4.Emu.__new__(E4.Emu)
    e.wport, e.cport, e.tag, e.tok, e.buf, e.c, e.flash, e.imgs = EW.free_port(), EW.free_port(), scr + "-core", "", b"", None, flash, []
    e.logname = os.path.join(OUT, "emu-%s.log" % e.tag)
    e.log = open(e.logname, "wb")
    e.p = subprocess.Popen(["nice", "-n", "15", EW.EMU, "run", "--board", "c64u", "--trx-io=on", "--c64", "none", "--core", prof, "--firmware", fw, "--roms", os.path.join(KIT, "roms"),
                            "--flash", flash, "--usb-keyboard", "--usb-dir", stick, "--usb-dir-work", os.path.join(W, "usb-core-" + scr), "--headless", "--speed", "max", "--screen", scr, "--net", "user",
                            "--hostfwd", "tcp:127.0.0.1:%d:80" % e.wport, "--control", "127.0.0.1:%d" % e.cport, "--max-seconds", "900"], stdout=e.log, stderr=subprocess.STDOUT)
    w = Walk(scr.split("p")[0] + "-core", e)
    try:
        for _ in range(100):
            try:
                e.c = EW.socket.create_connection(("127.0.0.1", e.cport), timeout=5)
                break
            except OSError:
                time.sleep(0.3)
        w.check("the core starts", e.waitlog("phase boot_start returned", 120), "")
        e.ctl("wait 3000", 60)
        for k in (["hold %s" % f["hold"], "wait 300", "restore", "wait 300", "release %s" % f["hold"]] if f.get("hold") else ["button"]):
            e.ctl(k, 60)
        w.check("the core's menu opens", e.waitlog("[core] menu open", 60), "")
        e.ctl("wait 2500", 60)
        w.pic("01-menu")
        e.access()
        w.browse_to_notes(up=0)
        w.pic("02-browser-txt")
        w.keys("return", wait=1500)
        w.pic("03-actions")
        w.check("S15 the core's Library offers the file action", w.seek("Show in Sample"), "focus=%r" % w.focus())
        w.keys("return", wait=4000)
        w.pic("04-dialog")
        w.check("S15 the sample starts in a core", w.loads() == 1, "loads=%d" % w.loads())
        w.keys("return", wait=2500)
        w.pic("04-sample")
        w.check("S15 its screens are up in a core", w.state("sample.order") == "First to last", "order=%r" % w.state("sample.order"))
        w.keys("return", wait=1500)
        w.pic("05-list")
        w.keys("larrow", "down", "return", wait=1200)
        w.pic("06-setting")
        w.keys("down", "return", wait=3000)
        w.pic("07-svc")
        info = e.js("GET", "/v1/info")[1].get("version")
        w.check("S14 the svc answer in a core", w.state("sample.board") == info, "sample.board=%r, /v1/info version=%r" % (w.state("sample.board"), info))
        w.keys("2", wait=2000)
        type_text(w, "in a core")
        w.pic("08-text")
        w.keys("runstop", wait=1200)
        w.pic("09-text-runstop")
        w.check("S10 RUN/STOP stays with the text screen in a core", w.state("sample.order") is not None, "the application is open")
        w.keys("f10", wait=4000)
        w.pic("10-closed")
        w.check("S15 F10 closes it in a core", w.state("sample.order") is None, "sample.order=%r" % w.state("sample.order"))
        e.op("app.open", {"app": "sample", "action": "", "file": ""})
        e.ctl("wait 4000", 60)
        w.keys("2", wait=2000)
        w.pic("11-again")
        opened = w.state("sample.order")
        e.ctl("button", 60)
        e.ctl("wait 4000", 60)
        w.pic("12-closed-button")
        w.check("S13 again in a core, the menu button closes it", opened == "First to last" and w.state("sample.order") is None and w.loads() == 2, "open=%r after=%r loads=%d" % (opened, w.state("sample.order"), w.loads()))
    except Exception as x:
        w.check("walk", False, repr(x))
    finally:
        e.kill()


for s in SCREENS:
    host_walk(s)
    if CORE:
        core_walk(s)
bad = [r for r in E4.REP if r.startswith("FAIL")]
print("emu_t324: %d PASS, %d FAIL, pictures in %s" % (len(E4.REP) - len(bad), len(bad), OUT))
sys.exit(1 if bad else 0)
