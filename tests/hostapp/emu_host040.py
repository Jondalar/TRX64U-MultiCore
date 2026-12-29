#!/usr/bin/env python3
"""The host features of 0.4.0 in ue2emu, walked with the board's keys, with the web page beside it: T372 (cursor on the core started last, CLR/HOME, SHIFT R), T373 (ROM import),
T374 (the makers' firmware in F5) and T358 part B (S7, S12, S13, S15: the MultiCore folder moved, renamed, named; a power cut in the copy; S17: the question after an update),
T382 (the settings of one stock firmware taken over into another).

  tests/hostapp/emu_host040.py <images dir> <out dir> --kit=DIR --cors=DIR [--only=boot,check,roms,fw,tab3,damaged,moves,ask,take,pin,copy] [--old=ELF] [--screens=480p60,720p60] [--no-page] [--no-net-fw]

--old: the released 0.3.9 as an emulator build (tag v0.3.9); part `ask` starts it once before the new host, so its flash is what an update finds (without it the host.cfg of 0.3.9 is written by hand).
<images dir>: hostapp_emu.elf and registry.u2a of one build (tools/dev.sh riscv leaves the ELF in the builder's .dev-out/trxapps, tools/dev.sh emu copies both). --kit: ci/emu_kit.sh. --cors: a folder
with released large cores that state their ROM needs (vc20, c264, pet, amiga, amiga1200 .cor); they are only copied into made-up media. The ROM files are made up (right name and size, no content). The
firmware rows come from a made-up kept list; their file is the maker's own, downloaded by the emulated board as a person's board does (--no-net-fw leaves that out), and removed with <out>/work.
The page needs ssh to the builder (tests/hostweb/pwrig.py). Pictures <out>/<screen>-<step>.png, page pictures <out>/page-<step>.png, <out>/report.txt. Exit 0 = no FAIL."""
import glob, hashlib, json, os, plistlib, re, shutil, struct, subprocess, sys, time, zlib
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ARGS = [a for a in sys.argv[1:] if not a.startswith("--")]
OPT = {a.split("=")[0]: (a.split("=", 1)[1] if "=" in a else "1") for a in sys.argv[1:] if a.startswith("--")}
if len(ARGS) < 2 or "--kit" not in OPT or "--cors" not in OPT:
    sys.exit(__doc__)
IMG, OUT, KIT, CORS = os.path.abspath(ARGS[0]), os.path.abspath(ARGS[1]), os.path.abspath(OPT["--kit"]), OPT["--cors"]
os.makedirs(OUT, exist_ok=True)
sys.path[:0] = [os.path.join(ROOT, "tests", "hostweb"), HERE]
sys.argv = ["emu_web.py", os.path.join(IMG, "hostapp_emu.elf"), os.path.join(IMG, "registry.u2a"), OUT, "--kit=" + KIT]
import emu_web as EW  # noqa: E402  (it makes <out>/work anew; its Emu speaks the control protocol and the page's API)
import mk_t512_fixture as FX  # noqa: E402
W, REP = EW.W, []
PTR = ["python3", "-I", os.path.join(HERE, "t358_media.py")]
FAT = [sys.executable, "-I", os.path.join(ROOT, "tests", "updater", "fatwrite.py")]
SD_SER, U0_SER, U1_SER = "00C0FFEE", "0000CAFE", "0DECE001"


def sh(c):
    subprocess.check_call(c, stdout=subprocess.DEVNULL)


def row(name, ok, ev=""):
    REP.append("%-4s %s  %s" % ("PASS" if ok else "FAIL", name, ev))
    print(REP[-1][:600], flush=True)
    with open(os.path.join(OUT, "report.txt"), "a") as f:
        f.write(REP[-1] + "\n")


class Emu(EW.Emu):
    """ue2emu with raw media (their content stays between two starts) instead of emu_web's one folder."""
    FW = "hostapp_emu.elf"

    def __init__(self, tag, flash, media, screen):
        self.wport, self.cport, self.tag, self.tok, self.buf, self.c = EW.free_port(), EW.free_port(), tag, "", b"", None
        prof, self.logname, self.flash = os.path.join(W, "prof"), os.path.join(OUT, "emu-%s.log" % tag), flash
        if not os.path.isdir(prof):
            shutil.copytree(os.path.join(KIT, "profiles"), prof) if os.path.isdir(os.path.join(KIT, "profiles")) else os.makedirs(prof)
        os.makedirs(os.path.join(W, "cors"), exist_ok=True)
        cmd = ["nice", "-n", "15", EW.EMU, "run", "--board", "c64u", "--caps", "24E40226", "--trx-io=on", "--icap", "--firmware", os.path.join(W, self.FW), "--roms", os.path.join(KIT, "roms"),
               "--flash", flash, "--headless", "--speed", "max", "--screen", screen, "--net", "user", "--hostfwd", "tcp:127.0.0.1:%d:80" % self.wport, "--control", "127.0.0.1:%d" % self.cport,
               "--max-seconds", "3000", "--cor-dir", os.path.join(W, "cors"), "--core-dir", prof] + media
        self.imgs = [x for x in media if os.path.isfile(x)]
        self.log = open(self.logname, "wb")
        self.p = subprocess.Popen(cmd, stdout=self.log, stderr=subprocess.STDOUT)
        for _ in range(100):
            try:
                self.c = EW.socket.create_connection(("127.0.0.1", self.cport), timeout=5)
                break
            except OSError:
                time.sleep(0.3)

    def key_images(self):
        return [self.flash] + self.imgs

    def text(self):
        self.log.flush()
        return open(self.logname, "rb").read().decode("latin1")

    def waitlog(self, s, secs=60):
        return bool(EW.until(lambda: s in self.text(), secs))

    def keys(self, *ks):
        for k in ks:
            self.key(k, 450)

    def st(self):
        return self.snap()

    def modal(self):
        return self.st().get("modal") or {}

    def upto(self, words, secs=60):
        """Until the board's dialog holds one of the words; the dialog as text."""
        words = [words] if isinstance(words, str) else words
        t0, t = time.time(), ""
        while time.time() - t0 < secs:
            try:
                s = self.st()
                m = s.get("modal") or {}
                t = json.dumps(m, ensure_ascii=False) + (json.dumps([i.get("title") for i in s.get("items", [])], ensure_ascii=False) if m.get("kind") == "pick" else "")
            except Exception:
                t = ""
            if any(w in t for w in words):
                if m.get("kind") in ("pick", "page") and (m.get("bar") is None or m["bar"] < 0):
                    self.ctl("wait 1100", 30)                             # a list or a question takes the board's RETURN from 1 s after it opened (fmtconfirm.h ReturnGuard)
                return t
            time.sleep(0.25)
        return ""

    def kill(self):
        self.p.kill()                                                    # the power goes
        self.p.wait()
        self.log.close()


def mkimg(name, src, serial, size):
    """A FAT32 disk image of a folder (ue2emu's own --usb-dir builds it), with a volume serial number of its own."""
    ctl, wk = os.path.join(W, "mk.ctl"), os.path.join(W, "mk-" + name)
    open(ctl, "w").write("wait 300\nquit\n")
    shutil.copy(os.path.join(KIT, "flash.bin"), os.path.join(W, "mk.bin"))
    subprocess.call([EW.EMU, "run", "--board", "c64u", "--caps", "24E40226", "--trx-io=on", "--icap", "--firmware", os.path.join(W, "hostapp_emu.elf"), "--roms", os.path.join(KIT, "roms"), "--flash",
                     os.path.join(W, "mk.bin"), "--usb-dir", "%s,size=%s" % (src, size), "--usb-dir-work", wk, "--headless", "--speed", "max", "--script", ctl, "--max-seconds", "60"],
                    stdout=open(os.path.join(OUT, "mk-%s.log" % name), "wb"), stderr=subprocess.STDOUT)
    img = (glob.glob(wk + "/*/image-1.img") or [None])[0]
    if not img:
        raise RuntimeError("no image of %s (mk-%s.log)" % (src, name))
    out = os.path.join(W, name + ".img")
    sh(PTR + ["serial", img, out, serial])
    shutil.rmtree(wk)
    return out


def tree(img, part=None):
    """{path: sha} of a volume of the image, read by macOS (read only)."""
    pl = plistlib.loads(subprocess.check_output(["hdiutil", "attach", "-readonly", "-nobrowse", "-plist", "-imagekey", "diskimage-class=CRawDiskImage", img]))
    out, dev = {}, pl["system-entities"][0]["dev-entry"]
    try:
        for m in [x["mount-point"] for x in pl["system-entities"] if x.get("mount-point")]:
            for d, dn, fn in os.walk(m):
                dn[:] = [x for x in dn if not x.startswith(".")]
                for f in fn:
                    if not f.startswith("."):
                        p = os.path.join(d, f)
                        out[p[len(m):]] = hashlib.sha256(open(p, "rb").read()).hexdigest()
                for x in dn:
                    out.setdefault(os.path.join(d, x)[len(m):] + "/", "dir")
    finally:
        for _ in range(5):
            if subprocess.call(["hdiutil", "detach", "-quiet", dev]) == 0:
                break
            time.sleep(1)
    return out


def fl(flash, path):
    return subprocess.check_output(PTR + ["file", flash, path]).decode("latin1")


# ---- the media ------------------------------------------------------------------------------------------------------------------------------------------------------------
def fill(p, n, head=b""):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "wb") as f:
        f.write((head + bytes((i * 31 + len(p)) & 255 for i in range(256)) * (n // 256 + 1))[:n])


def kick(v, r):
    return b"\x11\x14\x4e\xf9\x00\xfc\x00\xd2\x00\x00\xff\xff" + struct.pack(">HH", v, r)


REAL = ("vc20", "c264", "pet", "amiga", "amiga1200")
LONGK = "Kickstart 1.3 from the old A500 on the shelf, read out in 2019.rom"


# T378: made-up dumps the cores' records list, under names nobody lists: (core, role's number or 255 for the ROM set, label, path in the collection, contents, name it gets)
def body(n, x, head=b""):
    return (head + bytes((i * 7 + x) & 255 for i in range(256)) * (n // 256))[:n]


LISTED = (("vc20", 3, "901460-03", "drawer/no name.bin", body(4096, 1), "chargen-901460-03.bin"),
          ("c264", 2, "318006-01", "drawer/eprom 7.bin", body(16384, 2), "basic-318006-01.bin"),
          ("amiga", 255, "1.2 (33.180)", "drawer/boot chip", body(262144, 3, kick(33, 180)), "kick33-180.rom"))


def with_sums(src, dst, core):
    """The released .cor with record 11 (T378) added, as cor_pack.py writes it for a core whose desc.toml has the `sha1` lists."""
    import cor_pack as CP
    b = open(src, "rb").read()
    rows = [(r, hashlib.sha1(d).digest(), l) for c, r, l, _, d, _ in LISTED if c == core]
    rows += [(0, hashlib.sha1(b"nobody has it").digest(), "318004-05")] if core == "c264" else []        # S2: the KERNAL of the collection is not the one listed
    if rows:
        v = b"TRXS" + struct.pack("<II", 1, len(rows)) + b"".join(h + struct.pack("<I", r) + l.encode().ljust(24, b"\0") for r, h, l in sorted(rows))
        m, _ = CP.parse(b)
        b = CP.retag(b[:8] + struct.pack("<I", len(b) - 12 + 8 + len(v)) + b[12:] + CP.rec(CP.T_SUMS, v), m["version"], sums_size=len(v), sums_sha256=hashlib.sha256(v).hexdigest())
    open(dst, "wb").write(b)


def media():
    s = os.path.join(W, "stick")
    os.makedirs(s + "/cores")
    ents = []
    for n in REAL:
        with_sums(os.path.join(CORS, n + ".cor"), s + "/cores/%s.cor" % n, n)
        os.makedirs(s + "/cores/%s/roms" % n)
        ents.append((n, "Core " + n))
    open(s + "/cores/vc20/vc20.cfg", "w").write("[settings]\nHome Directory=/Usb0/cores/vc20\n")
    fill(s + "/cores/vc20/saves/game with a long name of its own.sav", 9000)
    for i in range(1, 19):
        n = "tiny%02d" % i
        open(s + "/cores/%s.cor" % n, "wb").write(FX.pk(n, "Test core number %d" % i, "0.%d.0" % i, 2 * i + 3))
        ents.append((n, "Test core number %d" % i))
    for i in (3, 4, 5, 6, 7, 8, 9, 12, 15):                                          # damaged: one byte of the program is another one
        p = s + "/cores/tiny%02d.cor" % i
        b = bytearray(open(p, "rb").read())
        b[-3000] ^= 0x55
        open(p, "wb").write(bytes(b))
    for n in ("gone1", "gone2"):
        ents.append((n, "A core that was deleted " + n[-1]))
    r = s + "/ROM collection"
    fill(r + "/vc20/kernal.901486-07.bin", 8192)
    fill(r + "/vc20/basic.901486-01.bin", 8192)
    fill(r + "/vc20/basic-901486-01.bin", 8192)
    fill(r + "/vc20/kernal", 8192)
    fill(r + "/c264/kernal-318004-05.bin", 16384)
    fill(r + "/drives/dos1541ii-251968-03.bin", 16384)
    fill(r + "/drives/1581.rom", 32768)
    fill(r + "/drives/a wrong size/1571.rom", 5000)
    fill(r + "/pet/characters-2.901447-10.bin", 2048)
    fill(r + "/amiga/" + LONGK, 262144, kick(34, 5))
    fill(r + "/amiga/kick31.rom", 524288, kick(40, 68))
    fill(r + "/amiga/copy of kick31.rom", 524288, kick(40, 68))
    shutil.copy(r + "/amiga/kick31.rom", r + "/amiga/copy of kick31.rom")
    fill(r + "/readme.txt", 300)
    os.makedirs(r + "/drawer")
    for _, _, _, path, data, _ in LISTED:
        open(os.path.join(r, path), "wb").write(data)
    fill(r + "/mixed/basic.318006-01.bin", 16384)                                    # the right name, not the listed contents: the listed dump goes before it
    os.makedirs(s + "/empty folder")
    u0 = mkimg("u0", s, U0_SER, "256M")
    e = os.path.join(W, "sdsrc")
    fill(e + "/games/something.prg", 3000)
    for n in ("patches/zz.txp", "patches/mine.doc", "txu/zz.txu"):       # T383: what lies in the root of a card from before the one folder
        os.makedirs(os.path.join(e, os.path.dirname(n)), exist_ok=True)
        open(os.path.join(e, n), "wb").write(b"made up\n" * 40)
    sd = mkimg("sd", e, SD_SER, "128M")
    f = os.path.join(W, "fullsrc")
    fill(f + "/movie.bin", 58 << 20)
    u1 = mkimg("u1", f, U1_SER, "64M")
    d = os.path.join(W, "deepsrc")
    for n in ("vc20", "pet"):
        os.makedirs(d + "/TRX64/cores/%s" % n)
        shutil.copy(os.path.join(CORS, n + ".cor"), d + "/TRX64/cores/")
    deep = mkimg("deep", d, SD_SER, "64M")
    p3 = os.path.join(W, "p3.img")
    sh(PTR + ["multipart", deep, p3, "junk", "linux", "fat:" + SD_SER])
    return ents, {"u0": u0, "sd": sd, "u1": u1, "p3": p3}


def flash_new(ents, direct=0):
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    b = os.path.join(W, "flash-base.bin")
    shutil.copy(os.path.join(KIT, "flash.bin"), b)
    sh(FAT + ["section", b, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
    menu = "countdown=0\ndirect=0\ndefault=3\n" + "".join("core=/Usb0/cores/%s.cor|%s|||0|0\n" % (n, t) for n, t in ents) + "end=1\n"
    m = os.path.join(W, "menu.cfg")
    open(m, "w").write(menu)
    sh(FAT + ["put", b, "trx/menu.cfg", m])
    sh(FAT + ["put", b, "boot.cfg", m])
    k = os.path.join(W, "ui.token")                                  # T360 D17: the board's access key, made up; it goes where the settings go
    open(k, "w").write("trx_MadeUpKeyForTheTestsNotARealOne01234\n")
    sh(FAT + ["put", b, "trx/ui.token", k])
    # the kept list of F5: one made-up core and the two makers; the list itself is asked for at an address nobody has, so the kept one stays
    app = open(os.path.join(IMG, "registry.u2a"), "rb").read()
    row("the registry app's list address is one nobody has", b"releases/download/index/" in app)
    open(os.path.join(W, "registry.u2a"), "wb").write(app.replace(b"releases/download/index/", b"releases/download/none!/"))
    v1, v2 = FX.pk("alpha", "Alpha made-up core", "0.1.0", 7), FX.pk("alpha", "Alpha made-up core", "0.2.0", 9)
    fw = [{"id": "fw-commodore", "idcode": "0362c093", "name": "Commodore firmware", "offset": 2978946, "packed": 2966652, "unpacked": 8846056, "sha256":
           "032930b7113976f1072bb76c997eaa2046db1e0ba00688b5c31e6031a98c5ff5", "site": "commodore.net", "size": 5945809, "url": "https://downloads.commodore.net/firmware/c64u_v1.2.1.zip", "version": "1.2.1"},
          {"id": "fw-gideon", "idcode": "0362c093", "name": "Ultimate firmware (Gideon)", "offset": 9502389, "packed": 3073273, "unpacked": 9140088, "sha256":
           "3a70e76bd4cec94f7ea944fbcdbfc44aad6da666a1a4b258a3b8db21a4923ff0", "site": "ultimate64.com", "size": 12576150, "url":
           "https://github.com/GideonZ/ultimate_releases/raw/master/ultimate_3.16.zip", "version": "3.16"}]
    body = (json.dumps({"entries": [FX.row("alpha", "Alpha made-up core", v2, [v1])], "firmware": fw, "format": 1, "part": "t50"}, indent=1, sort_keys=True) + "\n").encode()
    k = b"TRXRIDX1" + FX.u32(FX.abi()) + FX.s16(ver) + FX.s16("t50") + FX.u32(int(time.time())) + FX.u32(1) + FX.s16(FX.OFFICIAL) + b"\x01" + FX.s16("") + FX.u32(len(body)) + body
    open(os.path.join(W, "registry.idx"), "wb").write(k + hashlib.sha256(k).digest())
    for f in ("registry.u2a", "registry.idx"):
        sh(FAT + ["put", b, "trx/" + f, os.path.join(W, f)])
    return b


# ---- one start of the board -----------------------------------------------------------------------------------------------------------------------------------------------
class Board:
    n, now = 0, None

    def __init__(self, name, scr, flash, media_, page=False):
        Board.n += 1
        Board.now = self
        self.scr, self.e = scr.split("p")[0], Emu("%s-%s" % (scr, name), flash, media_, scr)
        self.pw = None
        if not self.e.c or not self.e.wait_up(120):
            raise RuntimeError("the host did not come up (emu-%s.log)" % self.e.tag)
        self.e.ctl("wait 1500", 60)
        self.name = name
        self.first = os.path.join(OUT, "%s-%s-start.png" % (self.scr, name))
        self.e.ctl("png " + self.first)
        if not self.e.access():
            raise RuntimeError("no access: no key of this board in its images")
        if page:
            from pwrig import PW
            self.pw = PW(self.e.wport)
            self.pw.open("A", 1440, self.e.tok)

    def pic(self, step, page=False):
        self.e.ctl("wait 250", 30)
        self.e.ctl("png " + os.path.join(OUT, "%s-%s.png" % (self.scr, step)))
        if page and self.pw:
            time.sleep(1.5)
            open(os.path.join(OUT, "page-%s.png" % step), "wb").write(self.pw.shot("A"))

    def tab(self, n):
        self.e.keys("f8", str(n))
        time.sleep(0.5)

    def go(self, item):
        r = self.e.intent({"do": "activate", "item": item})
        time.sleep(0.6)
        return r

    def folder(self, path, use=False):
        """The File Browser walked with the keys of the board: DOWN to each name, RETURN; `use`: RETURN on ".." at the end takes the folder (a folder pick)."""
        for n in path.split("/") + ([".."] if use else []):
            for _ in range(40):
                if [t.lower() for t in titles(self, "")] == [n.lower()]:
                    break
                self.e.keys("up" if n == ".." else "down")
            else:
                raise RuntimeError("no row %r in the File Browser: %s" % (n, titles(self, "")))
            if n == ".." and use:
                self.pic("pick-use-this")
            self.e.keys("return")
            time.sleep(1.2)

    def end(self):
        if self.pw:
            errs = [x for x in self.pw.log() if "/v1/web/icon" not in x and "ERR_" not in x and "handshake" not in x and not ("409" in x and "/v1/ui/intent" in x)]      # 409: the board refused or was busy, by design
            row("no error in the page's console (%s)" % self.name, not errs, "; ".join(errs)[:400])
            self.pw.stop()
        self.e.stop()


def titles(b, word):
    return [x.get("title", "") for x in b.e.st().get("items", []) if x.get("focused")][:1]


def f_boot(scr, page, fl0, im, ents):
    f = os.path.join(W, "boot-%s.bin" % scr)
    shutil.copy(fl0, f)
    m = ["--usb", im["u0"]]
    b = Board("boot1", scr, f, m)
    row("%s T372 S2 no core was started yet: the cursor is on the default entry" % scr, titles(b, "") == ["Core amiga"], str(titles(b, "")))
    b.e.keys(*["down"] * 15)
    at = titles(b, "")
    b.e.key("return", 300)
    ok = b.e.waitlog("IPROG", 120) or b.e.waitlog("legacy handover", 5)
    time.sleep(2)
    b.e.stop()
    row("%s T372 S1 a core far down the list is started" % scr, ok and bool(at), str(at))
    b = Board("boot2", scr, f, m, page)
    row("%s T372 S1 the next menu opens on it" % scr, titles(b, "") == at, "%s, picture %s" % (titles(b, ""), os.path.basename(b.first)))
    b.pic("boot-last", True)
    b.e.keys("home")
    row("%s T372 S4 CLR/HOME goes to entry 1" % scr, titles(b, "") == ["Core vc20"], str(titles(b, "")))
    b.pic("boot-home")
    b.e.keys("down", "down", "clr")
    row("%s T372 S4 with SHIFT, too" % scr, titles(b, "") == ["Core vc20"])
    if b.pw:
        b.e.keys("down", "down")
        b.pw.press("A", "Home")
        row("T372 S4 Home on the page goes to entry 1", bool(EW.until(lambda: titles(b, "") == ["Core vc20"], 10)))
    b.end()


def stale_menu(flash):
    """Every entry of the menu gets a stored size that is not its file's: none is green at the start."""
    m = os.path.join(W, "menu-stale.cfg")
    t = open(os.path.join(W, "menu.cfg")).read()
    open(m, "w").write(t.replace("|||0|0\n", "||%s|1|1\n" % ("ab" * 32)))
    for f in ("trx/menu.cfg", "boot.cfg"):
        sh(FAT + ["put", flash, f, m])


def f_check(b):
    s = b.scr
    b.pic("check-f1-before", True)
    b.e.keys("R")
    b.e.upto("of 25", 30)
    b.pic("check-bar", True)
    time.sleep(1)
    b.e.keys("larrow")
    t = b.e.upto("Check stopped", 60)
    b.pic("check-stopped")
    row(s + "p T372 S7 <- stops it inside a file", "Check stopped" in t and "not checked." in t, t[:300])
    b.e.keys("return")
    if b.pw:
        b.pw.click("A", "button:has-text('not ready')")
    else:
        b.e.keys("R")
    t = b.e.upto(["ready, 11 not", "ready, 12 not"], 400)
    row(s + "p T372 S5, S6 all that are not green are checked, 11 are not ready", " ready, 11 not" in t, t[:300])
    b.pic("check-end-1", True)
    b.e.keys("down", "+")
    b.pic("check-end-2")
    if b.pw:
        b.e.keys("-", "-")
        time.sleep(1)
        top = b.e.modal()
        b.pw.click("A", "#bd button:has-text('▼')")
        time.sleep(1.5)
        b.pic("check-end-page-scrolled", True)
        row("T373 S8 the page's button scrolls the list on both", "1-7 of" in json.dumps(top) and "1-7 of" not in json.dumps(b.e.modal()), json.dumps(b.e.modal())[:200])
    b.e.keys("return")
    time.sleep(4)
    b.pic("check-f1-after", True)
    b.e.keys("R")
    t = b.e.upto("0 ready, 11 not", 60)
    row(s + "p T372 D5 a second SHIFT R reads no green entry", "0 ready, 11 not" in t, t[:300])
    b.e.keys("return")


def f_roms(b, img):
    s = b.scr + "p T373 "
    b.tab(1)
    b.go("settings.cores")
    b.e.ctl("wait 3000", 60)
    time.sleep(2)
    b.pic("cores-page", True)
    b.e.keys("i")
    time.sleep(1.5)
    b.pic("roms-pick-root", True)
    b.folder("USB0/ROM collection")
    b.pic("roms-pick-folder")
    b.folder("..")
    t = b.e.upto(["ROM files to the cores", "No ROM file"], 120)
    row(s + "S1 the list says what each core gets, before a copy", "ROM files to the cores?" in t, t[:900])
    b.pic("roms-list-1", True)
    for i in range(2, 13):                                                  # every page, to the last ("15-21 of 56")
        b.e.keys("+")
        if i < 4:
            b.pic("roms-list-%d" % i)
        page = b.e.upto("ROM files to the cores", 10)
        t += page
        n = re.search(r"-(\d+) of (\d+)", page)
        if not n or n.group(1) == n.group(2):
            b.pic("roms-list-last")
            break
    for core, _, label, path, _, name in LISTED:                              # the pages of the list together
        row(b.scr + "p T378 S1 the list names the listed dump %s of %s with its label" % (path, core), name in t and label in t and os.path.dirname(path) in t, "%s, %s" % (name, label))
    b.e.key("return", 0)
    b.e.upto("Copying", 20)
    b.pic("roms-bar")
    t = b.e.upto("copied and checked", 200)
    row(s + "S2 copied and read back", bool(t), t[:900])
    b.pic("roms-end", True)
    b.e.keys("return")
    time.sleep(2)
    b.pic("cores-page-after")
    b.e.keys("i")
    time.sleep(1.5)
    b.pic("pick-use-this")
    b.folder("..")                                                      # after an import the File Browser stays in the folder that was used
    t = b.e.upto(["No ROM file to copy", "to the cores?"], 120)
    row(s + "S5 a second run copies nothing", "No ROM file to copy" in t, t[:300])
    b.pic("roms-nothing", True)
    b.e.keys("return")
    if b.pw:
        time.sleep(2)
        r = b.pw.eval("A", """(() => { const z = document.querySelector('.drop'); if (!z) return 'no drop zone'; const d = new DataTransfer()
          d.items.add(new File([new Uint8Array(4096)], 'chargen')); d.items.add(new File([new Uint8Array(4096).fill(3)], 'kernal'))
          z.dispatchEvent(new DragEvent('drop', { dataTransfer: d, bubbles: true, cancelable: true })); return z.innerText })()""")
        t = b.e.upto(["to the cores?", "No ROM file"], 90)
        row("T373 S7 files dropped on the page get the same list and question", "to the cores?" in t, "%s; %s" % (r, t[:400]))
        b.pic("roms-drop", True)
        b.e.keys("return")
        t = b.e.upto("copied and checked", 60)
        row("T373 S7 ... and are copied", bool(t), t[:300])
        b.dropped = True
        b.e.keys("return")


def f_drop(scr, fl0):
    """A folder of the page's name that a person made: nothing in it is touched, and the page says it."""
    d = os.path.join(W, "minesrc")
    os.makedirs(d + "/trx64-rom-drop")
    open(d + "/trx64-rom-drop/mine.txt", "w").write("mine\n")
    img, f = mkimg("mine", d, SD_SER, "64M"), os.path.join(W, scr + "-mine.bin")
    shutil.copy(fl0, f)
    b = Board("mine", scr, f, ["--sd", img], True)
    b.tab(1)
    b.go("settings.cores")
    time.sleep(3)
    b.pw.eval("A", """(() => { const z = document.querySelector('.drop'), d = new DataTransfer(); d.items.add(new File([new Uint8Array(8192)], 'kernal'))
      z.dispatchEvent(new DragEvent('drop', { dataTransfer: d, bubbles: true, cancelable: true })); return '' })()""")
    t = EW.until(lambda: "did not make" in b.pw.text("A") and b.pw.text("A"), 40) or b.pw.text("A")
    b.pic("roms-drop-refused", True)
    b.end()
    left = sorted(k for k in tree(img) if not k.startswith("/report"))
    row("T373 S9 a person's folder of the same name: refused and untouched", "did not make" in t and left == ["/trx64-rom-drop/", "/trx64-rom-drop/mine.txt"], str(left[:6]))


def f_damaged(scr, page, fl0):
    """A card with one damaged folder: what could be read of it is listed and can be used, and board and page say that it is not all."""
    d = os.path.join(W, "damsrc")
    for i in range(400):
        fill(d + "/DAMAGED/game number %03d.prg" % i, 100)
    fill(d + "/fine/ok.prg", 100)
    img, f = mkimg("damaged", d, SD_SER, "64M"), os.path.join(W, scr + "-damaged.bin")
    sh(PTR + ["cutdir", img, "DAMAGED"])
    shutil.copy(fl0, f)
    b = Board("damaged", scr, f, ["--sd", img], page)
    j = b.e.js("GET", "/v1/web/fs/list?path=/SD/DAMAGED&n=100")[1]
    row(scr + " T358 review 2: the page's list says that it was cut", j.get("cut") is True and 0 < j.get("total", 0) < 400 and j["items"], "total %s" % j.get("total"))
    b.e.intent({"do": "open", "target": "browse"})
    time.sleep(1.5)
    b.folder("SD/DAMAGED")
    time.sleep(1)
    t = json.dumps(b.e.st(), ensure_ascii=False)
    b.pic("f3-damaged", True)
    row(scr + " T358 review 2: F3 lists what was read and says it", "to its end" in t and "game number" in t, "")
    b.folder("..")
    b.folder("fine")
    t = json.dumps(b.e.st(), ensure_ascii=False)
    b.pic("f3-damaged-fine")
    row(scr + " T358 review 2: the rest of the card is as before", "ok.prg" in t and "to its end" not in t, "")
    b.end()


def dl_find(b, eid):
    """F5's cursor to the row of `eid` (its key is <id>@<registry>)."""
    b.e.keys(*["up"] * 4)
    for _ in range(5):
        if (b.e.st().get("dl") or {}).get("sel", "").split("@")[0] == eid:
            return True
        b.e.keys("down")
    return False


Board.dl_find = dl_find


def f_fw(b):
    s = b.scr + "p T374 "
    b.e.keys("f5")
    time.sleep(6)
    b.e.ctl("wait 20000", 120)
    b.pic("f5-list", True)
    dl = b.e.st().get("dl") or {}
    row(s + "S2 the two makers are rows of F5", b.dl_find("fw-gideon") and b.dl_find("fw-commodore"), json.dumps(dl)[:500])
    b.pic("f5-fw-row")
    if "--no-net-fw" in OPT or not b.pw:
        return
    b.e.keys("return")
    time.sleep(1)
    b.pic("f5-fw-ask", True)
    if (b.e.st().get("dl") or {}).get("ask"):
        b.e.keys("return")
    seen, t0 = {}, time.time()
    while time.time() - t0 < 900:
        d = b.e.st().get("dl") or {}
        t = json.dumps(d)
        for w in ("ownload", "npack", "aking the"):
            if d.get("busy") and w in str(d.get("title", "")) + str(d.get("what", "")) and w not in seen:
                seen[w] = t[:200]
                b.pic("f5-fw-" + {"ownload": "download", "npack": "unpack", "aking the": "convert"}[w], w == "ownload")
        if not d.get("busy") and time.time() - t0 > 15:
            break
        time.sleep(0.4)
    b.pic("f5-fw-done", True)
    row(s + "S2 download, unpacking, conversion under one bar, then installed", len(seen) == 3 and "registry: fw-commodore" in b.e.text(), "%s; %s" % (list(seen), json.dumps(b.e.st().get("dl"))[:500]))
    b.e.keys("f1", "clr")
    row(s + "S2 the .cor is in the boot menu", "ommodore" in json.dumps(b.e.js("GET", "/v1/web/menu")[1]), "")


def f_tab3(b):
    s = b.scr + "p T358 "
    b.tab(3)
    b.e.keys(*["down"] * 9)
    b.pic("f8-tab3", True)
    b.go("settings.mcfolder")
    t = b.e.upto("Move all", 30)
    row(s + "S7 the list of F8 MultiCore folder", "Put everything into /MultiCore" in t and "Outside it: the settings" in t + json.dumps(b.e.modal()), t[:500])
    b.pic("mc-list", True)
    b.e.keys("return")                                                  # T383: the question says what comes in
    t = b.e.upto("Put everything into /MultiCore?", 60)
    b.pic("mc-all-question", True)
    row(s + "T383 the question: renamed cores, settings from the flash", "renamed" in t and "Settings, passwords and keys" in t, t[:500])
    b.e.keys("larrow")
    time.sleep(1)
    b.go("settings.mcfolder")
    b.e.upto("Move all", 30)
    b.e.keys("down", "return")
    t = b.e.upto("Another folder", 30)
    b.pic("mc-targets", True)
    row(s + "S12 the media with size and free space", "SD" in t and "USB1" in t.upper() and "free" in t, t[:500])
    b.e.keys("down", "down", "return")                                  # the full stick (SD, USB0 itself with its folder /MultiCore, USB1, Another folder)
    t = b.e.upto(["Not enough room", "Move MultiCore?"], 120)
    b.pic("mc-noroom", True)
    row(s + "S12 no room: said before a byte is written", "Not enough room" in t, t[:300])
    b.e.keys("return")
    b.go("settings.mcfolder")
    b.e.upto("Move all", 20)
    b.e.keys("down", "return")
    b.e.upto("Another folder", 20)
    b.e.keys("down", "down", "down", "return")
    time.sleep(1.5)
    b.pic("mc-pick-browser", True)
    b.e.keys("runstop")
    time.sleep(1)
    b.e.intent({"do": "open", "target": "browse"})
    time.sleep(1)
    for _ in range(4):
        b.e.keys("left")
    b.folder("USB0")
    b.e.keys("f3")
    b.pic("f3-usb0")
    b.folder("cores")
    b.e.keys("home")
    b.pic("f3-in-cores")


def move(b, picks, words="Move"):
    """F8 MultiCore folder: the picks (how many DOWN before RETURN) one after the other; the question's text."""
    b.tab(3)
    b.go("settings.mcfolder")
    for n in picks:
        time.sleep(1.2)
        b.e.keys(*(["down"] * n + ["return"]))
    return b.e.upto(["RETURN starts", "Nothing was moved"], 120)


def until_end(b, delete, pics=""):
    b.e.key("return", 0)
    if pics:
        b.e.upto(["Copying and reading", "Adapting the cores", "Moving the settings", "Moving patches"], 30)
        b.pic(pics + "-bar", True)
        b.bars = []                                                      # T383 D10: what the bar showed until the end page
        t0 = time.time()
        while time.time() - t0 < 60:
            m = b.e.modal()                                              # one look: the bar goes away between two of them (after a copy the steps have none)
            if m.get("bar") is None or m["bar"] < 0:
                break
            b.bars.append((m.get("bar"), json.dumps(m)))
    t = b.e.upto(["Keep the old copy", "Settings:", "Nothing was moved"], 900)
    if "Keep the old copy" in t:
        if pics:
            b.pic(pics + "-oldcopy", True)
        b.e.keys(*((["down"] if delete else []) + ["return"]))
        t = b.e.upto(["Settings:", "Nothing was moved"], 300)
    if pics:
        b.pic(pics + "-end", True)
    if t:
        time.sleep(7)
        if pics:
            b.pic(pics + "-end-off")
    return t


def mcstate(b):
    t = b.e.text()
    return [x for x in t.replace("\r", "").split("\n") if "[setloc]" in x or "[host] move" in x or "settings.move" in x]


def cores_of(img, base):
    return {k[len(base):]: v for k, v in tree(img).items() if k.startswith(base)}


def f_moves(scr, page, fl0, im):
    s = "%s T358 " % scr
    def cp(names, tag):
        out = {}
        for n in names:
            out[n] = os.path.join(W, "%s-%s.img" % (tag, n))
            subprocess.check_call(["cp", "-c", im[n], out[n]])
        f = os.path.join(W, tag + "-flash.bin")
        shutil.copy(fl0, f)
        return out, f
    def med(o):
        r = []
        for n, p in o.items():
            r += ["--sd" if n in ("sd", "p3") else "--usb", p]
        return r

    # S12: all to the card (keep), the settings are in the flash; the power goes in the middle of the copy first
    o, f = cp(("u0", "sd", "u1"), "keep")
    before = cores_of(o["u0"], "/cores/")
    b = Board("cut", scr, f, med(o), page)
    q = move(b, (1, 0))
    b.pic("mc-question", True)
    row(s + "S12 the question names both places, files and room", "From:" in q and "Free:" in q, q[:500])
    b.e.key("return", 0)
    b.e.upto("Copying and reading", 60)
    t0 = time.time()
    while time.time() - t0 < 120 and not any((b.e.modal().get("bar") or 0) >= k for k in (35,)):
        time.sleep(0.2)
    pct = b.e.modal().get("bar")
    if b.pw:
        b.pw.stop()
        b.pw = None
    b.e.kill()
    # what the cut left: the menu says it, the list has a row that removes it (on copies of the media)
    o2, f2 = {k: v + ".2" for k, v in o.items()}, f + ".2"
    for k in o:
        subprocess.check_call(["cp", "-c", o[k], o2[k]])
    shutil.copy(f, f2)
    b = Board("leftover", scr, f2, med(o2))
    row(s + "review 4: the unfinished copy is said at the start, the start waits for nothing", "its copy was not complete" in b.e.text(), "picture %s-leftover-start" % b.scr)
    b.tab(3)
    b.go("settings.mcfolder")
    t = b.e.upto("Move all", 30)
    b.pic("mc-unfinished")
    row(s + "review 4: the list names it and can remove it", "Remove the unfinished copy" in t and "Not finished" in json.dumps(b.e.modal()), t[:500])
    b.e.keys("down", "down", "return")
    time.sleep(6)
    b.pic("mc-unfinished-removed")
    b.end()
    tr = tree(o2["sd"])
    row(s + "review 4: cores.new and the note are gone, the old folder is whole", not [k for k in tr if "cores.new" in k] and fl(f2, "trx/settings.move") == "NONE\n" and cores_of(o2["u0"], "/cores/") == before, str(sorted(tr)[:6]))
    b = Board("aftercut", scr, f, med(o))
    n = len([i for i in b.e.js("GET", "/v1/web/menu")[1].get("entries", []) if "vc20.cor" in json.dumps(i)])
    row(s + "S12 the power went at %s %%: the old place counts, the menu is there" % pct, "no pointer" in "".join(mcstate(b)) and n == 1, "; ".join(mcstate(b))[:400])
    b.pic("mc-aftercut-f1")
    q = move(b, (1, 0))
    t = until_end(b, False, "mc-copy")
    row(s + "S12 the same move again, the old copy kept", "MultiCore: SD" in t, t[:400])
    b.end()
    a = cores_of(o["sd"], "/MultiCore/cores/")
    diff = [k for k in before if a.get(k) != before[k] and not k.endswith(".cfg")]
    row(s + "S12 every file is on the card with the same bytes, the old folder is whole", not diff and cores_of(o["u0"], "/cores/") == before, "%d files; different: %s" % (len(before), diff[:5]))
    b = Board("moved", scr, f, med(o))
    e = b.e.js("GET", "/v1/web/menu")[1].get("entries", [])
    row(s + "S12 the next start uses the card", "there on /SD" in "".join(mcstate(b)) and "/SD/MultiCore/cores" in json.dumps(e) and "Usb0" not in json.dumps(e), "; ".join(mcstate(b))[:300])
    b.tab(3)
    b.pic("f8-tab3-moved")

    # S7, T383: everything into the folder: the settings of the flash, and a patch and an update from the root of the card; a file of somebody else stays
    b.end()
    tr = tree(o["sd"])
    row(s + "T383 the move to the card brought patch and update of its root into the folder too, the other file stays", "/MultiCore/patches/zz.txp" in tr and "/MultiCore/txu/zz.txu" in tr and "/patches/zz.txp" not in tr
        and "/patches/mine.doc" in tr, str([k for k in tr if "zz." in k or "mine" in k]))
    b = Board("outside", scr, f, med(o))
    q = move(b, (0,))
    row(s + "T383 only the settings are still outside, the question says that", "Settings, passwords and keys" in q and "patches, reports, updates" not in q, q[:500])
    b.pic("mc-settings-question")
    t = until_end(b, True)
    b.end()
    tr = tree(o["sd"])
    row(s + "S7 the settings are in the folder, the old ones deleted", "/MultiCore/trx/host.cfg" in tr and "/MultiCore/trx/menu.cfg" in tr and fl(f, "trx/host.cfg") == "NONE\n", "%s %s" % (t[:200], [k for k in tr if "/trx/" in k][:12]))
    b = Board("infolder", scr, f, med(o))
    row(s + "S7 the next start reads them there", "settings on it" in "".join(mcstate(b)) and len(b.e.js("GET", "/v1/web/menu")[1].get("entries", [])) == 25, "; ".join(mcstate(b))[:300])
    # the card is taken out: the row and the page say it
    b.end()
    nocard = {"u0": o["u0"]}
    f2 = os.path.join(W, "nocard.bin")
    shutil.copy(f, f2)
    sh(FAT + ["put", f2, "trx/settings.keep", os.path.join(W, "menu.cfg")])
    b = Board.__new__(Board)
    b.scr, b.pw, b.name = scr.split("p")[0], None, "missing"
    b.e = Emu(scr + "-missing", f2, med(nocard), scr)
    b.e.wait_up(120)
    b.e.ctl("wait 18000", 60)
    b.e.keys("space", "f8", "3")
    b.pic("mc-missing-tab3")
    b.e.keys(*["up"] * 8 + ["down"] * 3)                                  # the fourth row: MultiCore folder
    b.e.keys("return")
    time.sleep(2)
    b.pic("mc-missing")
    row(s + "S12 the medium is missing: said, nothing moved", "MISSING" in b.e.text(), "pictures mc-missing-tab3, mc-missing")
    b.e.stop()
    b = Board("again", scr, f, med(o))
    b.tab(3)
    b.go("settings.mcfolder")
    t = b.e.upto("Move all", 30) + json.dumps(b.e.modal())
    b.pic("mc-all-in")
    row(s + "T383 the list says that everything is in it, and has no row for it", "Everything is in it" in t and "Put everything" not in t, t[:400])
    b.end()

    # S13: the old layout becomes one folder on the same stick; then all to the card with the old copy deleted
    o, f = cp(("u0", "sd"), "one")
    b = Board("onefolder", scr, f, med(o))
    q = move(b, (0,))
    b.pic("mc-rename-question")
    t = until_end(b, False, "mc-rename")
    seen = [k for k, _ in b.bars if k is not None and k >= 0]
    row(s + "T383 D10 a move on the same medium shows a bar that only goes up", len(set(seen)) >= 2 and seen == sorted(seen) and not any("Working" in x for _, x in b.bars), "bars %s" % sorted(set(seen)))
    b.end()
    a = cores_of(o["u0"], "/MultiCore/cores/")
    row(s + "S13 renamed into /MultiCore, no file changed; T383: only the registry app came in from the flash", set(a) - set(before) <= {"apps/", "apps/registry.u2a"} and "apps/registry.u2a" in a and not set(before) - set(a) and
        not [k for k in before if a[k] != before[k] and not k.endswith(".cfg")] and not cores_of(o["u0"], "/cores/") and fl(f, "trx/registry.u2a") == "NONE\n", "new: %s gone: %s" % (sorted(set(a) - set(before)), sorted(set(before) - set(a))))
    tr, ts = tree(o["u0"]), tree(o["sd"])
    row(s + "T383 patch and update of the card went into the folder on the stick, the other file stays on the card", "/MultiCore/patches/zz.txp" in tr and "/MultiCore/txu/zz.txu" in tr and "/patches/zz.txp" not in ts and "/patches/mine.doc" in ts,
        "in the folder: %s" % [k for k in tr if k.startswith("/MultiCore/") and not k.startswith("/MultiCore/cores/")])
    b = Board("onefolder2", scr, f, med(o))
    e = b.e.js("GET", "/v1/web/menu")[1].get("entries", [])
    row(s + "S13 the next start: the menu's entries are found", "/MultiCore/cores/vc20.cor" in json.dumps(e), "; ".join(mcstate(b))[:300])
    b.e.key("f5", 0)                                                                     # T383 S2: the registry app lies in the folder only (the row above: none in the flash)
    b.e.ctl("wait 15000", 60)
    b.pic("mc-f5-from-folder")
    x = b.e.text()
    row(s + "T383 S2 F5 loads the registry app from the folder", "registry: registry.u2a loaded" in x and "could not be loaded" not in x, " / ".join(l for l in x.splitlines() if "registry" in l)[:400])
    b.e.key("f1", 0)
    b.e.ctl("wait 1500", 60)
    q = move(b, (0, 0))
    t = until_end(b, True, "mc-delete")
    b.end()
    left = [k for k in tree(o["u0"]) if "MultiCore" in k]
    row(s + "S12 moved to the card, the old copy deleted", not left and not set(before) - set(cores_of(o["sd"], "/MultiCore/cores/")), "left: %s; %s" % (left[:5], t[:300]))
    b = Board("deleted", scr, f, med(o))
    row(s + "S12 the start after it", "/SD/MultiCore/cores" in json.dumps(b.e.js("GET", "/v1/web/menu")[1]), "; ".join(mcstate(b))[:300])
    b.end()

    # the power went between the new name of the cores folder and the pointer: the start finishes the move before the menu is read
    st = os.path.join(W, "stick-named")
    os.makedirs(st)
    subprocess.check_call(["cp", "-cR", os.path.join(W, "stick"), st + "/MultiCore"])
    shutil.rmtree(st + "/MultiCore/ROM collection")
    im["named"] = mkimg("named", st, U0_SER, "256M")
    shutil.rmtree(st)
    o, f = cp(("named",), "named")
    note = b"kind=rename\nsettings=0\nfrom=%s/USB0\nto=%s/USB0/MultiCore\n" % (U0_SER.encode(), U0_SER.encode())
    jn = os.path.join(W, "settings.move")
    open(jn, "wb").write(note + b"check=%08X\n" % zlib.crc32(note))
    sh(FAT + ["put", f, "trx/settings.move", jn])
    b = Board("named", scr, f, med(o))
    e = json.dumps(b.e.js("GET", "/v1/web/menu")[1].get("entries", []))
    row(s + "S13 the power went after the new name: the start finishes it, the menu is right at once", "an unfinished move of the MultiCore folder: finished" in b.e.text() and "/MultiCore/cores/vc20.cor" in e and "/Usb0/cores" not in e, "; ".join(mcstate(b))[:300])
    b.end()
    b = Board("named2", scr, f, med(o))
    row(s + "S13 ... once: the next start has nothing to finish", "an unfinished move" not in b.e.text() and fl(f, "trx/settings.move") == "NONE\n" and "/MultiCore/cores/vc20.cor" in json.dumps(b.e.js("GET", "/v1/web/menu")[1]), "; ".join(mcstate(b))[:300])
    b.end()

    # S15: a folder two levels deep on the third partition of a card, named with H
    o, f = cp(("u0", "p3"), "deep")
    b = Board("deep", scr, f, med(o), page)
    b.e.intent({"do": "open", "target": "browse"})
    time.sleep(1.5)
    b.folder("SD/Part2")
    time.sleep(1)
    for _ in range(4):
        if titles(b, "") == ["TRX64"]:
            break
        b.e.keys("down")
    b.pic("f3-h-folder", True)
    if b.pw:
        b.e.keys("h")
        b.e.upto(["RETURN starts", "cannot be used"], 60)
        b.e.keys("larrow")                                              # no; the same from the page, where the folder is open
        time.sleep(2)
        b.pw.click("A", "[data-file='TRX64'] [data-a='cd']")
        time.sleep(4)
        b.pic("f3-page-use", True)
        row("T358 S15 the page has the button Use as MultiCore folder", "Use as MultiCore folder" in b.pw.text("A"), "")
        b.pw.click("A", "[data-a='mcuse']")
    else:
        b.e.keys("h")
    t = b.e.upto(["RETURN starts", "cannot be used"], 60)
    b.pic("mc-use-question", True)
    row(s + "S15 H on /SD/Part2/TRX64 (with the page: its button) asks", "Use this folder" in t, t[:400])
    t = until_end(b, False, "mc-use")
    b.end()
    b = Board("deep2", scr, f, med(o))
    row(s + "S15 the next start uses it", "there on /SD/Part2" in "".join(mcstate(b)), "; ".join(mcstate(b))[:300])
    b.tab(1)
    b.go("settings.cores")
    time.sleep(4)
    b.pic("mc-use-cores")
    b.end()


def f_ask(scr, page, fl0):
    """T358 D19, S17: after the update from 0.3.9 the host asks once whether the settings leave the flash: yes, no, and a board without a card (then at a later start with one)."""
    s = scr + " T358 S17 "
    d = os.path.join(W, scr + "-asksrc")
    for n in ("vc20", "pet"):
        os.makedirs(d + "/cores/%s/roms" % n)
        shutil.copy(os.path.join(CORS, n + ".cor"), d + "/cores/")
    card = mkimg(scr + "-ask", d, SD_SER, "64M")
    os.makedirs(d + "/trx")
    open(d + "/trx/host.cfg", "w").write("[Setup]\nWizard=none\n")
    other = mkimg(scr + "-ask2", d, U0_SER, "64M")
    old = os.path.join(W, scr + "-old.bin")
    shutil.copy(os.path.join(KIT, "flash.bin"), old)
    sh(FAT + ["section", old, "trx/host.cfg", "Setup", "Wizard=none", "Version=0.3.9"])
    m = os.path.join(W, scr + "-ask-menu.cfg")
    open(m, "w").write("countdown=0\ndirect=0\ndefault=0\n" + "".join("core=/SD/cores/%s.cor|Core %s|||0|0\n" % (n, n) for n in ("vc20", "pet")) + "end=1\n")
    sh(FAT + ["put", old, "trx/menu.cfg", m])
    sh(FAT + ["put", old, "boot.cfg", m])
    k = os.path.join(W, scr + "-ask.token")                          # T360 D17: a made-up access key, for the script's own requests
    open(k, "w").write("trx_MadeUpKeyForTheTestsNotARealOne01234\n")
    sh(FAT + ["put", old, "trx/ui.token", k])
    if "--old" in OPT:
        shutil.copy(OPT["--old"], os.path.join(W, "old.elf"))
        Emu.FW = "old.elf"
        sd = os.path.join(W, scr + "-old-sd.img")
        subprocess.check_call(["cp", "-c", card, sd])
        e = Emu(scr + "-ask-old", old, ["--sd", sd], scr)
        up = e.wait_up(120)
        e.ctl("wait 8000", 60)
        e.png("%s-ask-0-old" % scr.split("p")[0])
        e.ctl("wait 6000", 60)
        e.stop()
        Emu.FW = "hostapp_emu.elf"
        row(s + "the released 0.3.9 ran on this flash", up and "Settings question" not in fl(old, "trx/host.cfg"), fl(old, "trx/host.cfg")[:200].replace("\n", " / "))
    def board(tag, img, f, pg=False):
        sd = img and os.path.join(W, "%s-%s-sd.img" % (scr, tag))
        if sd and not os.path.exists(sd):
            subprocess.check_call(["cp", "-c", img, sd])
        return Board(tag, scr, f, ["--sd", sd] if sd else [], pg), sd
    def new(tag):
        f = os.path.join(W, "%s-%s.bin" % (scr, tag))
        shutil.copy(old, f)
        return f
    t = lambda b: json.dumps(b.e.modal(), ensure_ascii=False)
    cfg = lambda f: fl(f, "trx/host.cfg")

    # yes
    f = new("ask-yes")
    b, sd = board("ask-yes", card, f, page)
    a = t(b)
    b.e.keys("return", "return")
    time.sleep(1)
    q = t(b)
    b.pic("ask-1-question", True)
    row(s + "yes: page 3 of 4, Leave selected", "Update 1/4" in a and "Update 3/4 - Your settings" in q and "SD card" in q and [r.get("focused", False) for r in b.e.modal().get("rows", [])][:2] == [False, True], q[:900])
    b.e.keys("up")
    b.pic("ask-2-yes-selected", True)
    if b.pw:
        b.pw.click("A", "button:has-text('OK (RETURN)')")                 # the page answers
    else:
        b.e.key("return", 0)
    e = b.e.upto(["Keep the old copy", "Nothing was moved"], 120)
    b.pic("ask-3-oldcopy", True)
    b.e.keys("return")
    e = b.e.upto(["Settings:", "Nothing was moved"], 60)
    b.pic("ask-4-end", True)
    time.sleep(6)
    b.end()
    tr = tree(sd)
    row(s + "yes: the settings are on the card", "Settings: in that folder" in e and "/trx/host.cfg" in tr and "/trx/menu.cfg" in tr and "settings=multicore" in fl(f, "trx/settings.ptr"), e[:300])
    b, sd = board("ask-yes", card, f)
    b.e.ctl("wait 3000", 60)
    b.pic("ask-5-next-start")
    row(s + "yes: the next start reads them there and asks nothing", "settings on it" in "".join(mcstate(b)) and not b.e.modal() and len(b.e.js("GET", "/v1/web/menu")[1].get("entries", [])) == 2, "; ".join(mcstate(b))[:300])
    b.tab(3)
    b.pic("ask-6-f8")
    b.end()

    # no, by RETURN alone; settings of another board are on the card
    f = new("ask-no")
    b, sd = board("ask-no", other, f)
    b.e.keys("return", "return")
    time.sleep(1)
    q = t(b)
    b.pic("ask-no-1-replaced")
    row(s + "no: settings that are there already are named", "replaces settings" in q, q[:900])
    b.e.keys("return")
    b.pic("ask-no-2-done")
    b.e.keys("return")
    b.e.ctl("wait 3000", 60)
    b.pic("ask-no-3-menu")
    row(s + "no: remembered, nothing moved", not b.e.modal() and "Settings question=answered" in cfg(f) and fl(f, "trx/settings.ptr") == "NONE\n", "")
    b.end()
    b, sd = board("ask-no", other, f)
    b.e.ctl("wait 4000", 60)
    row(s + "no: the next start asks nothing and looks at nothing", not b.e.modal() and "settings question" not in b.e.text(), "")
    b.end()

    # no card
    f = new("ask-nocard")
    b, sd = board("ask-nocard", None, f)
    a = t(b)
    b.pic("ask-nocard-1")
    b.e.keys("return", "return", "return")
    b.e.ctl("wait 4000", 60)
    b.pic("ask-nocard-2-menu")
    row(s + "no card: three pages, no question, still open", "Update 1/3" in a and not b.e.modal() and "Settings question=open" in cfg(f) and "settings question" not in b.e.text(), a[:200])
    b.end()
    b, sd = board("ask-nocard", None, f)
    b.e.ctl("wait 17000", 90)
    row(s + "no card: the next start without one shows the menu, no medium is looked at", not b.e.modal() and "settings question" not in b.e.text(), "")
    b.end()
    b, sd = board("ask-later", card, f, page)
    q = t(b)
    b.pic("ask-later-1", True)
    row(s + "a later start with a card asks, by itself", "Your settings" in q and "Update" not in q, q[:500])
    b.e.keys("larrow")
    b.e.ctl("wait 1500", 30)
    gone = not b.e.modal()
    b.end()
    row(s + "... and <- is a no", gone and "Settings question=answered" in cfg(f), cfg(f).replace("\n", " / ")[:200])

    # a new installation
    f = os.path.join(W, scr + "-ask-new.bin")
    shutil.copy(os.path.join(KIT, "flash.bin"), f)
    sh(FAT + ["put", f, "trx/ui.token", k])
    b, sd = board("ask-new", card, f)
    a = t(b)
    b.e.keys("runstop")
    b.e.ctl("wait 4000", 60)
    row(s + "a new installation is not asked", "Setup 1/" in a and not b.e.modal() and "Settings question=answered" in cfg(f), a[:200])
    b.end()


def f_take(scr, page):
    """T382: "Take over settings from ..." in the config list of made-up stock firmwares (their applications say a version, nothing of a maker is in them): F1, F7 and the page, S1-S5."""
    import cor_pack as CP
    import mkconvtest as MK
    import test_cor_pack as TC
    s = scr + " T382 "
    def app(ver):
        rec = bytearray(MK.app_record(200000, 5))
        t = b"Software version:   %s\n" % ver.encode()
        rec[-90000:-90000 + len(t)] = t
        return bytes(rec)
    def image(ver, pre):
        return MK.vendor_image(TC.full_bit(frames=2500, axss=None, name=b"u64_mk2_artix;UserID=0XFFFFFFFF;Version=2024.1"), app(ver), pre)
    sets = lambda n: bytes((i * (2 * n + 1) + n * 37) >> 3 & 255 for i in range(65536)) + b"\xff" * 32768
    d = os.path.join(W, scr + "-takesrc")
    os.makedirs(d + "/fw")
    os.makedirs(d + "/cores/elite/settings")
    for name, ver, pre in (("c110.ue2", "1.1.0", False), ("c121.cfw", "1.2.1", True), ("never.cfw", "1.2.0", True)):
        open(d + "/fw/" + name, "wb").write(image(ver, pre))
    open(d + "/cores/elite.cor", "wb").write(CP.pack_large("fw-0a1b2c3d", "Gideon 3.15", "3.15", TC.full_bit(frames=2500), app("3.15")[12:], bytes(2048), origin="foreign"))
    open(d + "/fw/c110.ue2.settings.bin", "wb").write(sets(1))
    open(d + "/fw/c121.cfw.settings.bin", "wb").write(sets(2))
    open(d + "/cores/elite/settings/flash_config.bin", "wb").write(sets(3))
    session = sets(4)                                                                   # 1.1.0 ran last and changed its settings: they are in the flash only
    u0 = mkimg(scr + "-take", d, U0_SER, "64M")
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    ENT = [("fw/c110.ue2", "Commodore 1.1.0"), ("fw/c121.cfw", "Commodore 1.2.1"), ("cores/elite.cor", "The old Elite II"), ("fw/never.cfw", "Never started")]
    def flash(tag, ents, last):
        f = os.path.join(W, "%s-%s.bin" % (scr, tag))
        shutil.copy(os.path.join(KIT, "flash.bin"), f)
        sh(FAT + ["section", f, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
        k = os.path.join(W, "ui.token")                              # T360 D17: the board's access key, made up (as flash_new puts it)
        open(k, "w").write("trx_MadeUpKeyForTheTestsNotARealOne01234\n")
        sh(FAT + ["put", f, "trx/ui.token", k])
        p = os.path.join(W, scr + "-take.txt")
        open(p, "w").write("countdown=0\ndirect=0\ndefault=0\n" + "".join("core=/Usb0/%s|%s|||0|0\n" % e for e in ents) + "end=1\n")
        sh(FAT + ["put", f, "trx/menu.cfg", p])
        sh(FAT + ["put", f, "boot.cfg", p])
        if last:
            open(p, "w").write("last=%s\n" % last)
            sh(FAT + ["put", f, "trx/seesaw.state", p])
        with open(f, "r+b") as h:
            h.seek(0xFE8000)
            h.write(session)
        return f
    def to(b, title):
        for k in ("down",) * 12 + ("up",) * 12:                   # the cursor may stand below the row (F7 keeps F1's place)
            if titles(b, "") == [title]:
                return True
            b.e.keys(k)
        raise RuntimeError("no row %r: %s" % (title, titles(b, "")))
    ROW = "Take over settings from ..."
    f = flash("take", ENT, "/Usb0/fw/c110.ue2")
    b = Board("take", scr, f, ["--usb", u0], page)

    # F1: into a firmware that never ran, from the one that ran last (S2); first a no
    to(b, "Never started")
    b.e.keys("right")
    to(b, ROW)
    b.pic("take-1-row", True)
    for answer in ("larrow", "return"):
        b.e.keys("return")
        t = b.e.upto("The old Elite II", 60)
        row(s + "S4 the list: every other one with settings, name and version", all(x in t for x in ("Commodore 1.1.0", "Commodore 1.2.1", "The old Elite II 3.15")) and "Never" not in json.dumps(b.e.st().get("items")), t[:400])
        to(b, "Commodore 1.1.0")
        b.pic("take-2-list", True)
        b.e.keys("return")
        t = b.e.upto("are replaced", 30)
        b.pic("take-3-question", True)
        row(s + "S5 the question names both and has nothing to warn of", all(x in t for x in ("From: Commodore 1.1.0", "To: Never started 1.2.0", "Its own settings are replaced.")) and "may not fit" not in t, t[:400])
        b.e.keys(answer)
        t = b.e.upto(["Nothing was changed", "taken over"], 60)
        b.pic("take-4-" + ("no" if answer == "larrow" else "done"), True)
        row(s + "the overlay is back and says it (%s)" % answer, ("Cancelled. Nothing was changed." if answer == "larrow" else "Settings of Commodore 1.1.0 taken over. In use from the next start.") in t and ROW in t, t[:400])
    b.e.keys("larrow")

    # F7: 1.2.1 from the other maker's .cor (S5: the other board), on the page where there is one
    b.e.keys("f7")
    to(b, "Commodore 1.2.1")
    b.e.keys("right")
    to(b, ROW)
    if b.pw:
        time.sleep(1.5)
        b.pw.click("A", "#bd .row:has-text('%s') button" % ROW)
        b.e.upto("The old Elite II", 60)
        time.sleep(1.5)
        row(s + "the page shows the same list and starts nothing", "The old Elite II 3.15" in b.pw.text("A") and "Take over settings from" in b.pw.text("A"), "")
        b.pw.click("A", "#bd .row:has-text('The old Elite II') button")
    else:
        b.e.keys("return")
        b.e.upto("The old Elite II", 60)
        to(b, "The old Elite II 3.15")
        b.e.keys("return")
    t = b.e.upto("are replaced", 30)
    b.pic("take-5-other-board", True)
    row(s + "S5 it warns between a U64 and a C64U firmware", "U64 to C64U firmware: some settings may not fit." in t.replace('", "', " "), t[:400])    # the board wraps it
    if b.pw:
        time.sleep(1)
        b.pw.click("A", "button:has-text('Take over')")
    else:
        b.e.keys("return")
    t = b.e.upto("taken over", 60)
    b.pic("take-6-done", True)
    row(s + "S5 ... and still takes them", "Settings of The old Elite II 3.15 taken over." in t, t[:400])
    b.e.keys("larrow", "f1", "home", "right")

    # an older version (S5), answered with no
    to(b, ROW)
    b.e.keys("return")
    b.e.upto("The old Elite II", 60)
    to(b, "Commodore 1.2.1")
    b.e.keys("return")
    t = b.e.upto("are replaced", 30)
    b.pic("take-7-older", True)
    row(s + "S5 it warns of an older version", "To an older version: some settings may not fit." in t, t[:400])
    b.e.keys("larrow", "larrow", "down")

    # S1: 1.2.1 starts with them; the settings of 1.1.0 are its session's
    at = titles(b, "")
    b.e.key("return", 1500)
    b.e.key("return", 300)
    go = b.e.waitlog("settings seesaw:", 120)
    time.sleep(4)
    b.end()
    now, st = tree(u0), open(f, "rb").read()[0xFE8000:0xFE8000 + 98304]
    saved = hashlib.sha256(session[:65536] + bytes.fromhex("2e4e454708020101") + session[65544:]).hexdigest()     # the host's own 8-byte record in the store it saves
    h = lambda x: hashlib.sha256(x).hexdigest()
    row(s + "S2 what the one that ran last left in the flash is what the other got", now.get("/fw/never.cfw.settings.bin") == saved, "")
    row(s + "S1 1.2.1 starts with the settings taken over", at == ["Commodore 1.2.1"] and go and st == sets(3), "%s %s" % (at, h(st)[:16]))
    row(s + "S1 the sources keep theirs", now.get("/fw/c110.ue2.settings.bin") == saved and now.get("/cores/elite/settings/flash_config.bin") == h(sets(3)), "")

    # S4: nobody else has settings
    f = flash("take-none", ENT[3:], "")
    b = Board("take-none", scr, f, ["--usb", u0])
    b.e.keys("right")
    to(b, ROW)
    b.e.keys("return")
    b.e.ctl("wait 1500", 30)
    t = json.dumps(b.e.modal())
    b.pic("take-8-none")
    row(s + "S4 none there: the row says so and does nothing", "No other stock firmware in the boot menu has settings yet." in t and titles(b, "") == [ROW], t[:400])
    b.end()


def f_pin(scr, page, fl0, im):
    """T360 D21: the web PIN at the board (row, entry, refusal, store). T383 D9 (#539): a board with a stick and no card: the logs go to the stick and hold the settings, no PIN and no key."""
    s = scr + " "
    u0, f = os.path.join(W, scr + "-pin-u0.img"), os.path.join(W, scr + "-pin.bin")
    subprocess.check_call(["cp", "-c", im["u0"], u0])
    shutil.copy(fl0, f)
    b = Board("pin", scr, f, ["--usb", u0], page)
    b.e.ctl("wait 20000", 120)                                           # the menu timing is written once the reader is idle
    pin = lambda p: b.e.js("POST", "/v1/ui/pin", {"pin": p})
    vals = lambda: json.dumps(b.e.st().get("items", []), ensure_ascii=False)
    row(s + "D21 without a PIN the board says so", pin("4711")[0] == 409, str(pin("4711")[0]))
    b.tab(2)
    b.e.keys(*["down"] * 5)
    b.pic("pin-1-row", True)
    row(s + "D21 the row Web PIN: not set", titles(b, "") == ["Web PIN"] and "not set" in vals(), str(titles(b, "")))
    b.e.keys("return", "1", "2")
    b.pic("pin-2-entry")
    b.e.keys("return")
    time.sleep(1)
    b.pic("pin-3-refused")
    row(s + "D21 two digits are no PIN", pin("4711")[0] == 409, "")
    b.tab(2)
    b.go("settings.webpin")
    b.e.keys("4", "7", "1", "1")
    b.pic("pin-4-entry-full")
    b.e.keys("return")
    time.sleep(1.5)
    b.pic("pin-5-stored", True)
    good, bad = pin("4711"), [pin("%04d" % n)[0] for n in range(12)]
    row(s + "D21 the PIN gives the key, wrong ones are refused without a pause", good[0] == 200 and good[1].get("key") == b.e.tok and set(bad) == {403} and pin("4711")[0] == 200, str(bad))
    st, body, _ = b.e.http("GET", "/v1/report")
    rep = body.decode("latin1") if isinstance(body, bytes) else body
    want = ["Core program: SD card", "Web PIN: set", "Script access: set", "Boot behaviour: ", "ESP32 module: ", "WiFi: "]
    row(s + "T383 D9 the report has the settings", st == 200 and all(w in rep for w in want), "; ".join(w for w in want if w not in rep))
    row(s + "T383 D9 ... and the start log of the stick", "last start by power cycle: " in rep and "settings: Boot behaviour: " in rep, "")
    row(s + "T383 D9 ... and neither the PIN nor the key", "4711" not in rep and b.e.tok not in rep, "")
    b.tab(1)
    b.go("settings.report")
    b.e.ctl("wait 6000", 60)
    b.pic("pin-6-report")
    b.end()
    t = tree(u0)
    txt = [k for k in t if k.startswith("/report/") and k.endswith(".txt") and "log" not in k and "menutime" not in k]
    raw = open(u0, "rb").read()
    row(s + "T383 D9 the report written at the board names the flash drive", len(txt) == 1 and b"Flash Slots: bitstream " in raw and b"Flash Check: " in raw, str(txt))
    logs = sorted(k for k in t if k.lower().endswith(("startlog.txt", "menutime.txt")))
    row(s + "T383 D9 no card: both logs lie on the stick", logs == ["/report/menutime.txt", "/report/startlog.txt"], str(logs))


def flip(image, chunk):
    """One bit of the one place in an image that holds `chunk`; the place."""
    d = open(image, "rb").read()
    at = d.find(chunk)
    if at < 0 or d.find(chunk, at + 1) >= 0:
        raise RuntimeError("%s holds the core's bytes not once" % os.path.basename(image))
    with open(image, "r+b") as h:
        h.seek(at)
        h.write(bytes([chunk[0] ^ 0x10]))
    return at


def f_copy(scr, fl0, im):
    """T297 D17 (#539): Check the core copy. The same core started again and again; between the starts one bit of its copy in the flash, then of its file on the stick, is another one."""
    s = scr + " T297 D17 "
    u0, f = os.path.join(W, scr + "-copy-u0.img"), os.path.join(W, scr + "-copy.bin")
    subprocess.check_call(["cp", "-c", im["u0"], u0])
    shutil.copy(fl0, f)
    cor = open(os.path.join(CORS, "amiga.cor"), "rb").read()
    chunk = next(cor[o:o + 64] for o in range(2000000, 3000000, 4096) if len(set(cor[o:o + 64])) > 40)      # inside the bitstream

    def start(name, toggle=False, stays=False):
        b = Board("copy-" + name, scr, f, ["--usb", u0])
        if toggle:
            b.tab(3)
            b.go("settings.corecheck")
            b.pic("copy-" + name)
            b.e.keys("f1")
            time.sleep(0.6)
        focus = titles(b, "")
        b.e.key("return", 300)
        up = b.e.waitlog("core check: the" if stays else "legacy handover", 150)
        time.sleep(2)
        if stays:
            b.pic("copy-" + name)
            up = up and "legacy handover" not in b.e.text() and b.e.http("GET", "/v1/report")[0] == 200
        t = b.e.text()
        b.e.stop()
        return up and focus == ["Core amiga"], t

    up, t = start("1-on", True)
    row(s + "the first start: written once and right", up and "core check: no copy yet; written 1 times, now right; 0 wrong reads" in t, "")
    up, t = start("2-right")
    row(s + "a right copy: started, nothing written", up and "core check: copy right, 0 wrong reads from the medium" in t and "record written" not in t, "")
    flip(f, chunk)
    up, t = start("3-wrong")
    row(s + "one wrong bit in the copy: found, written again, started", up and "core check: bitstream copy wrong in 1 bytes from 0x" in t and "written 1 times, now right" in t, "")
    row(s + "... and the copy is right again", open(f, "rb").read().count(chunk) == 1, "")
    flip(f, chunk)
    up, t = start("4-off", True)
    row(s + "Off: the start is the one of before, nothing is compared", up and "core check:" not in t and "bitstream in flash" in t, "")
    at = flip(u0, chunk)
    up, t = start("5-file", True, True)
    row(s + "one wrong bit in the file: read three times, not started, the menu stays", up and "core check: the bitstream was read wrong 3 times from the medium: not started" in t, "")
    with open(u0, "r+b") as h:
        h.seek(at)
        h.write(chunk[:1])
    log = [k for k in tree(u0) if k.endswith("startlog.txt")]
    raw = open(u0, "rb").read()
    row(s + "the start log on the stick has the findings", len(log) == 1 and b"core check: bitstream copy wrong in 1 bytes" in raw and b"core check: the bitstream was read wrong 3 times" in raw, str(log))


def f_compact(scr, fl0, im):
    """T327 D11: Compact with a network drive password and the access key on the flash drive, over the application's own file manager. 480p: the backup in DDR2; else on the stick."""
    s = scr + " T327 D11 "
    u0, f, h = os.path.join(W, scr + "-compact-u0.img"), os.path.join(W, scr + "-compact.bin"), os.path.join(W, scr + "-hole")
    subprocess.check_call(["cp", "-c", im["u0"], u0])
    shutil.copy(fl0, f)
    pw = "made-up-name\tmade-up-password\n"
    for path, data in (("hole.bin", "h" * 409600), ("after.txt", "after\n"), ("trx/netdrives.pw", pw), ("hole.bin", "h\n")):       # the short hole.bin leaves its room between two files
        open(h, "w").write(data)
        sh(FAT + ["put", f, path, h])
    key = fl(f, "trx/ui.token")
    b = Board("compact", scr, f, ["--usb", u0])
    b.tab(3)
    if not scr.startswith("480"):
        b.go("settings.fhbackup")
    b.go("settings.compact")
    b.pic("compact-1-question")
    b.e.key("return", 300)
    b.e.ctl("wait 90000", 200)
    b.pic("compact-2-done")
    t = json.dumps(b.e.st(), ensure_ascii=False)
    st, body, _ = b.e.http("GET", "/v1/report")
    rep = body.decode("latin1") if isinstance(body, bytes) else body
    b.end()
    row(s + "the drive is compacted", "Not compacted" not in t and "Compact: free space is split" not in rep and "Flash Check: " in rep, "; ".join(l for l in rep.splitlines() if l.startswith("Flash ")))
    row(s + "the password, the access key and the file behind the hole are as before", fl(f, "trx/netdrives.pw") == pw and fl(f, "trx/ui.token") == key and fl(f, "after.txt") == "after\n", "")
    row(s + "no backup stays on the stick", not [k for k in tree(u0) if "flashdrive" in k], "")


def main():
    only = OPT.get("--only", "boot,check,roms,fw,tab3,damaged,moves,ask,take,pin,copy,compact").split(",")
    shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), os.path.join(W, "hostapp_emu.elf"))
    for m, k in (("TRXVSTAMP", "hostapp"), ("TRXHSTAMP", "host"), ("TRXBSTAMP", "bundle")):
        v = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), k]).decode().strip()
        sh([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", m, "--version", v])
    ents, im = media()
    fl0 = flash_new(ents)
    for scr in OPT.get("--screens", "480p60,720p60").split(","):
        page = scr.startswith("480") and "--no-page" not in OPT
        def part(name, fn):
            if name in only:
                try:
                    fn()
                except Exception as x:
                    row("%s %s ran to its end" % (scr, name), False, repr(x)[:300])
                    for e in list(LIVE):
                        e.kill()
                    if Board.now and Board.now.pw:
                        Board.now.pw.stop()
                LIVE.clear()
        part("boot", lambda: f_boot(scr, page, fl0, im, ents))
        def one(fn):
            def run():
                t = "%s-%s" % (scr, fn.__name__)
                o = {n: os.path.join(W, "%s-%s.img" % (t, n)) for n in ("u0", "sd", "u1")}
                for n in o:
                    subprocess.check_call(["cp", "-c", im[n], o[n]])
                f = os.path.join(W, t + ".bin")
                shutil.copy(fl0, f)
                if fn is f_check:
                    stale_menu(f)
                b = Board(fn.__name__, scr, f, ["--sd", o["sd"], "--usb", o["u0"], "--usb", o["u1"]], page)
                fn(b, o["u0"]) if fn is f_roms else fn(b)
                b.end()
                if fn is f_roms:
                    im2 = tree(o["u0"])
                    for core, _, _, path, data, name in LISTED:
                        row("%sp T378 S1 %s lies in the folder of %s as %s" % (scr, path, core, name), im2.get("/cores/%s/roms/%s" % (core, name)) == hashlib.sha256(data).hexdigest(), "")
                    row("%sp T378 S2 the KERNAL that is not the listed one is taken as before" % scr, "/cores/c264/roms/kernal-318004-05.bin" in im2, "")
                if getattr(b, "dropped", False):
                    row("T373 S7 ... and the page's folder is gone", not [k for k in tree(o["sd"]) if "rom-drop" in k], "")
            return run
        for name, fn in (("check", f_check), ("roms", f_roms), ("fw", f_fw), ("tab3", f_tab3)):
            part(name, one(fn))
        part("damaged", lambda: f_damaged(scr, page, fl0))
        if page:
            part("roms", lambda: f_drop(scr, fl0))
        part("moves", lambda: f_moves(scr, page, fl0, im))
        part("ask", lambda: f_ask(scr, page, fl0))
        part("take", lambda: f_take(scr, page))
        part("pin", lambda: f_pin(scr, page, fl0, im))
        part("copy", lambda: f_copy(scr, fl0, im))
        part("compact", lambda: f_compact(scr, fl0, im))
    bad = [r for r in REP if r.startswith("FAIL")]
    print("emu_host040: %d rows, %d FAIL" % (len(REP), len(bad)))
    if "--keep" not in OPT:
        shutil.rmtree(W, ignore_errors=True)
    return 1 if bad else 0


LIVE = []
_init = Emu.__init__


def _live(self, *a, **k):
    _init(self, *a, **k)
    LIVE.append(self)


Emu.__init__ = _live
_kill = Emu.kill


def _dead(self):
    if self.p.poll() is None:
        _kill(self)


Emu.kill = _dead
if __name__ == "__main__":
    sys.exit(main())
