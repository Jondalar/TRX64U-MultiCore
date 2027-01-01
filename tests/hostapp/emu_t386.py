#!/usr/bin/env python3
"""T324 D16 (S17, S18) and T386 W4 (S11, S16): F6 that comes and goes with the applications, `A` in F3, and the terminal, on the REAL host image in ue2emu and in a core's menu.

  tests/hostapp/emu_t386.py <images dir> <out dir> --kit=DIR [--screens=1080p60,480p60] [--core=DIR]

<images dir>: hostapp_emu.elf, unzip.u2a, sample.u2a and terminal.u2a of one build (tools/dev.sh riscv). --kit: ci/emu_kit.sh (its cors/vc20.cor is what the host starts with).
--core: the folder `new` of a run of tests/sdk_minimal/run.sh (app.elf, example.cor, repo/): the terminal is then started in that core's menu too.
Pictures <out>/<screen>-<step>.png, <out>/report.txt. A row checks what the board's HTTP and console can say; what a screen shows is checked by looking at the pictures.
Exit 0 = no FAIL."""
import os
import shlex
import shutil
import subprocess
import sys
import time
import zlib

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
LOADED = "[app] terminal v"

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


def host_flash(tag, pointer=True):
    b = os.path.join(W, "flash-%s.bin" % tag)
    shutil.copy(os.path.join(KIT, "flash.bin"), b)
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    sh(FAT + ["section", b, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
    m = os.path.join(W, "menu.cfg")
    put(m, b"countdown=0\ndirect=0\ndefault=0\ncore=/Usb0/cores/vc20.cor|Commodore VIC-20|||0|0\nend=1\n")
    sh(FAT + ["put", b, "trx/menu.cfg", m])
    sh(FAT + ["put", b, "boot.cfg", m])
    # T383 D3: A copies into the MultiCore folder, so one is named: the stick's root (the pointer's text, setloc.h)
    ptr = b"multicore=usb\nsettings=flash\nserial=%s\n" % E4.U0_SER.encode()
    p = os.path.join(W, "settings.ptr")
    put(p, ptr + b"check=%08X\n" % zlib.crc32(ptr))
    if pointer:
        sh(FAT + ["put", b, "trx/settings.ptr", p])
    token(b)
    return b


def host_stick(tag):
    """No application that asks for the page: unzip alone is in the apps folder; the two others lie on the medium."""
    s = os.path.join(W, "st-" + tag)
    os.makedirs(os.path.join(s, "cores", "apps"))
    os.makedirs(os.path.join(s, "files"))
    shutil.copy(os.path.join(KIT, "cors", "vc20.cor"), os.path.join(s, "cores", "vc20.cor"))
    shutil.copy(os.path.join(IMG, "unzip.u2a"), os.path.join(s, "cores", "apps", "unzip.u2a"))
    for f in ("terminal.u2a", "sample.u2a"):
        shutil.copy(os.path.join(IMG, f), os.path.join(s, "files", f))
    put(os.path.join(s, "files", "notes.txt"))
    put(os.path.join(s, "files", "big.bin"), bytes(48 << 20))
    return E4.mkimg("u0-" + tag, s, E4.U0_SER, "256M")


class Walk:
    def __init__(self, scr, e):
        self.scr, self.e = scr, e

    def pic(self, step, wait=900):
        self.e.ctl("wait %d" % wait, 120)
        self.e.ctl("png " + os.path.join(OUT, "%s-%s.png" % (self.scr, step)))

    def check(self, name, ok, ev=""):
        row("%s %s" % (self.scr, name), ok, ev)

    def keys(self, *ks, wait=600):
        for k in ks:
            if k == "f10":                                  # the C64 keyboard has none: the USB keyboard's
                r = self.e.ctl("usbkey f10")
                if "err" in r:
                    raise RuntimeError("usbkey f10: " + r.strip())
                self.e.ctl("wait %d" % wait, 60)
            else:
                self.e.key(k, wait)

    def type(self, text, enter=True, wait=2500):
        r = self.e.ctl("type " + text, 120)
        if "err" in r:
            raise RuntimeError("type %r: %s" % (text, r.strip()))
        self.e.ctl("wait %d" % (len(text) * 130 + 500), 120)
        if enter:
            self.keys("return", wait=wait)

    def focus(self):
        return "".join(x.get("title", "") for x in self.e.snap().get("items", []) if x.get("focused")).rstrip("/")

    def seek(self, name):
        for k in ["up"] * 12 + ["down"] * 24:
            if self.focus().lower() == name.lower():
                return True
            self.e.key(k, 350)
        return self.focus().lower() == name.lower()

    def browse(self, *path, up=4):
        """From any page: the File Browser with the cursor on the last name. up: the folders to climb first."""
        self.keys("f1", "f3", wait=1500)
        self.keys(*["left"] * up, wait=500)              # LEFT is a folder up; <- leaves the File Browser
        for i, name in enumerate(path):
            if not self.seek(name):                          # no RETURN on a row that is not the one: it would start it
                s = self.e.snap()
                self.pic("98-lost")
                raise RuntimeError("the File Browser at %s: focus=%r screen=%r path=%r" % (name, self.focus(), s.get("screen"), s.get("path")))
            if i < len(path) - 1:
                self.keys("return", wait=1500)

    def tab(self):
        """The F6 area of the snapshot, None without one."""
        return next((a for a in self.e.snap().get("areas", []) if a.get("id") == "apps"), None)

    def files(self, path):
        """The names of a folder: the host's list says "n", a core's says "name"."""
        items = self.e.js("GET", "/v1/list/files?path=%s" % path)[1].get("items", [])
        return [(x.get("n") or x.get("name", "")).lower() for x in items]

    def loads(self):
        return self.e.text().count(LOADED)

    def closes(self):
        """How often the console says the terminal was closed."""
        return self.e.text().count("terminal closed.")

    def question(self):
        s = self.e.snap()
        return {k: s.get(k) for k in ("modal", "dialog") if s.get(k)}


def open_terminal(w, step):
    w.keys("f1", "f6", wait=2500)
    w.keys("return", wait=6000)
    w.pic(step)


def host_walk(scr):
    tag = "t386-" + scr
    b = E4.Board("t386", scr, host_flash(scr), ["--usb", host_stick(scr), "--usb-keyboard"])
    w = Walk(b.scr, b.e)
    try:
        # 1: no application asks for the page
        w.keys("f1", wait=2000)
        w.pic("01-home-no-f6")
        before = (w.e.snap().get("screen"), [a.get("id") for a in w.e.snap().get("areas", [])])
        w.keys("f6", wait=2500)
        w.pic("02-f6-does-nothing")
        after = (w.e.snap().get("screen"), [a.get("id") for a in w.e.snap().get("areas", [])])
        w.check("1 no row F6 and F6 does nothing", w.tab() is None and before == after, "before=%r after=%r" % (before, after))
        # 2: A in F3
        w.browse("USB0", "files", "terminal.u2a")
        w.pic("03-f3-foot")
        w.keys("a", wait=5000)
        w.pic("04-added-note")
        w.check("2 A copies it and F6 appears by itself", "terminal.u2a" in w.files("/Usb0/cores/apps") and w.tab() is not None,
                "apps=%r tab=%r" % (w.files("/Usb0/cores/apps"), w.tab()))
        # 3: the terminal
        w.keys("f1", "f6", wait=3000)
        w.pic("05-page")
        w.keys("return", wait=6000)
        w.pic("06-start")
        w.check("3 the terminal starts from F6", w.loads() == 1, "loads=%d" % w.loads())
        w.type("!ls")
        w.pic("07-ls-root")
        w.type("!cd /Usb0/files")
        w.type("!ls", wait=3000)
        w.pic("08-ls-files")
        w.type("/help", wait=3000)
        w.pic("09-help")
        w.type("/get settings.joymenu")
        w.type("/set settings.joymenu on", wait=3000)
        w.type("/get settings.joymenu")
        w.pic("10-setting")
        w.type("!copy notes.txt copy.txt", wait=5000)
        w.pic("11-copy")
        w.check("3 !copy", "copy.txt" in w.files("/Usb0/files"), "files=%r" % w.files("/Usb0/files"))
        w.type("!delete copy.txt", wait=60)
        w.keys("return", wait=4000)                         # N1: typed ahead, and once more into the question's first second
        w.pic("12-delete-question")
        w.check("3 !delete asks; a typed-ahead RETURN does not answer", "copy.txt" in w.files("/Usb0/files"), "question=%r" % w.question())
        w.keys("larrow", wait=3000)
        w.pic("13-delete-no")
        w.check("3 no keeps the file", "copy.txt" in w.files("/Usb0/files"), "question=%r" % w.question())
        w.type("!delete copy.txt", wait=7000)              # the question's page is up after a few seconds here; its first second takes no RETURN
        w.keys("return", wait=4000)
        w.pic("14-delete-yes")
        w.check("3 yes deletes it", "copy.txt" not in w.files("/Usb0/files"), "files=%r question=%r" % (w.files("/Usb0/files"), w.question()))
        w.type("/nonsense")
        w.pic("15-wrong-command")
        w.type("/join homenet secret123", enter=False)
        w.pic("16-password-typed")
        w.keys("return", wait=4000)
        w.pic("17-password-sent")
        w.keys("up", wait=1200)
        w.pic("18-history-up")
        w.keys("up", wait=800)
        w.pic("19-history-up2")
        w.keys("runstop", wait=1200)
        w.pic("20-runstop-empties")
        w.type("!copy big.bin big2.bin", wait=700)
        w.pic("21a-job-running", 300)
        w.keys("runstop", wait=1000)
        w.pic("21-runstop-job", 6000)
        w.e.ctl("wait 20000", 120)
        w.pic("22-runstop-job-after")
        w.check("3 RUN/STOP cancels the copy", "big2.bin" not in w.files("/Usb0/files"), "files=%r" % w.files("/Usb0/files"))
        # 4: leaving and starting again
        n0 = w.closes()
        w.type("/exit", wait=4000)
        w.pic("23-exit")
        w.check("4 /exit closes it, the page Apps is there again", w.closes() > n0 and bool(w.tab() and w.tab().get("active")), "tab=%r" % w.tab())
        for n, (name, way) in enumerate((("cbm-larrow", ("cbm+larrow",)), ("f10", ("f10",)), ("larrow", ("larrow",))), 1):
            was = w.loads()
            open_terminal(w, "24-again-%s" % name)
            started = w.loads() == was + 1
            n0 = w.closes()
            w.keys(*way, wait=3000)
            w.e.ctl("wait 2000", 60)
            w.pic("25-closed-%s" % name)
            said = w.closes() - n0
            w.check("4 start again, closed with %s" % name, started and said > 0 and bool(w.tab() and w.tab().get("active")), "started=%s said=%d tab=%r" % (started, said, w.tab()))
        # 5: the file goes, F6 goes
        w.browse("USB0", "cores", "apps", "terminal.u2a")
        w.keys("del", wait=2000)
        w.pic("26-delete-app-question")
        w.keys("del", wait=3000)                             # the File Browser's delete: DEL again
        w.e.ctl("wait 5000", 60)
        w.pic("27-app-deleted")
        w.check("5 the file goes, F6 goes", "terminal.u2a" not in w.files("/Usb0/cores/apps") and w.tab() is None,
                "apps=%r tab=%r question=%r" % (w.files("/Usb0/cores/apps"), w.tab(), w.question()))
        w.keys("f6", wait=2000)
        w.pic("28-f6-again-nothing")
        # 6: two on the page, one goes while it is open
        for name in ("terminal.u2a", "sample.u2a"):
            w.browse("USB0", "files", name)
            w.keys("a", wait=5000)
        w.keys("f1", "f6", wait=3000)
        w.keys("down", wait=800)
        w.pic("29-two-on-page")
        r = w.e.op("files.delete", {"path": "/Usb0/cores/apps/sample.u2a"})
        w.e.ctl("wait 2500", 60)
        w.pic("30-question-over-page")
        if "sample.u2a" in w.files("/Usb0/cores/apps"):
            w.keys("return", wait=3000)
        w.e.ctl("wait 6000", 60)
        w.pic("31-one-left")
        w.check("6 one goes while the page is open", "sample.u2a" not in w.files("/Usb0/cores/apps"), "op=%r apps=%r" % (r, w.files("/Usb0/cores/apps")))
        was = w.loads()
        w.keys("return", wait=6000)
        w.pic("32-return-after")
        w.check("6 the cursor is on the terminal: RETURN starts it", w.loads() == was + 1, "loads=%d was=%d" % (w.loads(), was))
        # 7 (T324 D17): Apps is a host page: back on it after the application, F1 and F6 go between the pages, the last application takes it away
        w.keys("larrow", wait=3000)
        w.e.ctl("wait 2000", 60)
        w.pic("33-back-on-page")
        w.check("7 the application closed: the page Apps with its rail", w.e.snap().get("screen") == "apps" and bool(w.tab() and w.tab().get("active")), "screen=%r tab=%r" % (w.e.snap().get("screen"), w.tab()))
        w.keys("f1", wait=2000)
        w.pic("34-f1-from-page")
        w.check("7 F1 from the page", w.e.snap().get("screen") == "menu", "screen=%r" % w.e.snap().get("screen"))
        w.keys("f6", wait=2500)
        w.pic("35-page-again")
        w.check("7 and F6 back", w.e.snap().get("screen") == "apps", "screen=%r" % w.e.snap().get("screen"))
        r = w.e.op("files.delete", {"path": "/Usb0/cores/apps/terminal.u2a"})
        w.e.ctl("wait 2500", 60)
        if "terminal.u2a" in w.files("/Usb0/cores/apps"):
            w.keys("return", wait=3000)
        w.e.ctl("wait 5000", 60)
        w.pic("36-last-app-deleted")
        w.check("7 the last application goes: the page closes", w.tab() is None and w.e.snap().get("screen") != "apps", "op=%r screen=%r tab=%r" % (r, w.e.snap().get("screen"), w.tab()))
    except Exception as x:
        w.check("walk", False, repr(x))
        w.pic("99-stopped")
    finally:
        b.e.kill()


def noptr_walk(scr):
    """A1: no settings pointer, a cores folder on the stick: `A` copies there; `A` again asks before it replaces."""
    tag = "t386n-" + scr
    b = E4.Board("t386n", scr, host_flash(tag, pointer=False), ["--usb", host_stick(tag), "--usb-keyboard"])
    w = Walk(b.scr, b.e)
    try:
        w.browse("USB0", "files", "terminal.u2a")
        w.keys("a", wait=6000)
        w.pic("40-noptr-added")
        w.check("7 A without a settings pointer", "terminal.u2a" in w.files("/Usb0/cores/apps") and w.tab() is not None, "apps=%r" % w.files("/Usb0/cores/apps"))
        w.keys("a", wait=4000)
        w.pic("41-replace-question")
        w.check("7 A again asks", bool(w.question()), "question=%r" % w.question())
        w.keys("larrow", wait=3000)
        w.pic("42-replace-no")
    except Exception as x:
        w.check("walk", False, repr(x))
        w.pic("99-stopped")
    finally:
        b.e.kill()


def core_walk(scr):
    """The terminal in the menu of a core built from the SDK package of this tree; its route is the core's own, without an F6."""
    flash = os.path.join(W, "flash-core-%s.bin" % scr)
    shutil.copy(os.path.join(KIT, "flash.bin"), flash)
    token(flash)
    stick = os.path.join(W, "st-core-" + scr)
    os.makedirs(os.path.join(stick, "cores", "apps"))
    shutil.copy(os.path.join(CORE, "example.cor"), os.path.join(stick, "cores", "example.cor"))
    shutil.copy(os.path.join(IMG, "terminal.u2a"), os.path.join(stick, "cores", "apps", "terminal.u2a"))
    put(os.path.join(stick, "files", "notes.txt"))
    put(os.path.join(stick, "files", "big.bin"), bytes(48 << 20))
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
        w.pic("01-menu-rail")
        e.access()
        w.keys("f6", wait=2500)
        w.pic("02-f6")
        w.keys("return", wait=7000)
        w.pic("03-terminal")
        w.check("core: the terminal starts from F6", w.loads() == 1, "loads=%d" % w.loads())
        w.type("/help", wait=3000)
        w.pic("04-help")
        w.type("!cd /USB0/files")
        w.type("!ls", wait=3000)
        w.pic("05-ls")
        w.type("!copy notes.txt copy.txt", wait=6000)
        w.pic("06-copy")
        w.check("core: !copy", "copy.txt" in w.files("/USB0/files"), "files=%r" % w.files("/USB0/files"))
        w.type("!delete copy.txt", wait=60)
        w.keys("return", wait=4000)
        w.pic("07-delete-question")
        w.check("core: !delete asks; a typed-ahead RETURN does not answer", "copy.txt" in w.files("/USB0/files"), "question=%r" % w.question())
        w.keys("return", wait=5000)
        w.pic("08-delete-answered")
        w.check("core: the answer deletes it", "copy.txt" not in w.files("/USB0/files"), "files=%r question=%r" % (w.files("/USB0/files"), w.question()))
        w.type("!copy big.bin big2.bin", wait=700)
        w.pic("08a-job-running", 300)
        w.keys("runstop", wait=1000)
        w.e.ctl("wait 15000", 120)
        w.pic("08b-job-cancelled")
        w.check("core: RUN/STOP cancels the copy", "big2.bin" not in w.files("/USB0/files"), "files=%r" % w.files("/USB0/files"))
        n0 = w.closes()
        w.type("/exit", wait=4000)
        w.pic("09-exit")
        w.check("core: /exit closes it", w.closes() > n0, "")
    except Exception as x:
        w.check("walk", False, repr(x))
        w.pic("99-stopped")
    finally:
        e.kill()


for s in SCREENS:
    host_walk(s)
    noptr_walk(s)
    if CORE:
        core_walk(s)
bad = [r for r in E4.REP if r.startswith("FAIL")]
print("emu_t386: %d PASS, %d FAIL, pictures in %s" % (len(E4.REP) - len(bad), len(bad), OUT))
sys.exit(1 if bad else 0)
