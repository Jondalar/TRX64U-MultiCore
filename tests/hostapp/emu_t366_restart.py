#!/usr/bin/env python3
"""T366 D1-D5 and #519 in ue2emu, host and core one after the other: Restart Core with media in, the kept media, the one access token.

  emu_t366_restart.py OUT [run ...]     runs: v720 v480 a720 a480 v039 vro vcard vjoy vdir (all without a name)
  environment: HOST (hostapp_emu.elf), VERSION (its version), HOST039 (the one of v0.3.9), VC20_COR VC20_ELF VC20_PROF, AMI_COR AMI_ELF AMI_PROF (the core's ue2emu.toml), UE2EMU, ROMS,
  FLASH (a flash image with an empty volume), VC20_OFF AMI_OFF (emu_t366_restart.gdb run on the ELF)
What the machine wrote and the core has not written back is made at the entry of boot_restart, by the emulator's gdb port: a changed sector in the drive's GCR track with its bit in
failed_tr_ (VIC-20), a changed track in the drive's window with its dirty bit (ADF). For the HDF the profile's mailbox asks for a write of the staging sector all the time.
The ROM files are zeros. Not part of CI. Tokens are never printed; the logs are searched for them."""
import json, os, re, shutil, socket, struct, subprocess, sys, threading, time, urllib.error, urllib.parse, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
ENV, OUT, CAPS, REP = os.environ, os.path.abspath(sys.argv[1]), "24E40226", []
OLD = "00112233445566778899aabbccddeeff"
BAD = "no token in this file\n"
START = r"start file \S+ read and deleted"


def row(ok, name, ev=""):
    REP.append(bool(ok))
    line = "%s %s%s" % ("PASS" if ok else "FAIL", name, "  [%s]" % str(ev)[:260] if ev != "" else "")
    print(line, flush=True)
    open(os.path.join(OUT, "report.txt"), "a").write(line + "\n")


def port():
    s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p


def symbols(elf):
    b = open(elf, "rb").read(); sh, = struct.unpack_from("<I", b, 32); n, = struct.unpack_from("<H", b, 48); r = {}
    secs = [struct.unpack_from("<10I", b, sh + i * 40) for i in range(n)]
    for s in secs:
        if s[1] == 2:
            so = secs[s[6]][4]
            for o in range(s[4], s[4] + s[5], 16):
                nm, val = struct.unpack_from("<II", b, o); r[b[so + nm:b.index(b"\0", so + nm)].decode()] = val
    return r


class Gdb:
    """the few packets this test needs; a connection stops the machine, off() lets it run on"""
    def __init__(self, p):
        for _ in range(100):
            try:
                self.s = socket.create_connection(("127.0.0.1", p), timeout=120); break
            except OSError:
                time.sleep(0.1)
        self.q("?")

    def recv(self):
        d = b""
        while True:
            c = self.s.recv(1)
            if not c:
                raise RuntimeError("gdb closed")
            if c == b"$":
                d = b""
            elif c == b"#":
                self.s.recv(2); self.s.sendall(b"+"); return re.sub(r"(.)\*(.)", lambda m: m[1] * (ord(m[2]) - 28), d.decode("latin1"), flags=re.S)      # the port packs runs: "0*x"
            else:
                d += c

    def send(self, t):
        self.s.sendall(b"$" + t.encode() + b"#%02x" % (sum(t.encode()) & 255))

    def q(self, t):
        self.send(t); return self.recv()

    def rd(self, a, n):
        r = b""
        while len(r) < n:
            r += bytes.fromhex(self.q("m%x,%x" % (a + len(r), min(512, n - len(r)))))
        return r

    def u32(self, a):
        return struct.unpack("<I", self.rd(a, 4))[0]

    def wr(self, a, d):
        for i in range(0, len(d), 512):
            c = d[i:i + 512]
            if self.q("M%x,%x:%s" % (a + i, len(c), c.hex())) != "OK":
                raise RuntimeError("gdb write %x" % a)

    def off(self):
        self.q("D"); self.s.close()


class Emu:
    def __init__(self, tag, host, flash, stick, screen, cores, sd=None, direct=False):
        self.tag, self.w = tag, os.path.join(OUT, "work-" + tag)
        shutil.rmtree(self.w, ignore_errors=True); os.makedirs(self.w + "/cors"); os.makedirs(self.w + "/profiles"); self.syms = {}
        for c in cores:
            shutil.copy(c["cor"], self.w + "/cors/"); shutil.copy(c["elf"], self.w + "/profiles/%s.elf" % c["id"])
            open(self.w + "/profiles/%s.toml" % c["id"], "w").write('symbols = "%s.elf"\n' % c["id"] + c["prof"])
            self.syms[c["id"]] = symbols(c["elf"])
        self.cp, self.hp, self.gp, self.logf = port(), port(), port(), os.path.join(OUT, tag + ".log")
        cmd = ["nice", "-n", "15", ENV["UE2EMU"], "run", "--board", "c64u", "--caps", CAPS, "--trx-io=on", "--icap", "--c64", "none", "--cor-dir", self.w + "/cors", "--core-dir", self.w + "/profiles",
               "--firmware", host, "--roms", ENV["ROMS"], "--flash", flash, *(["--sd", sd] if sd else ["--usb-dir", stick, "--usb-dir-work", self.w + "/usb"]), "--headless", "--speed", "max", "--screen", screen,
               "--net", "user", "--hostfwd", "tcp:127.0.0.1:%d:80" % self.hp, "--control", "127.0.0.1:%d" % self.cp, "--gdb", "127.0.0.1:%d" % self.gp, "--max-seconds", "1500"]
        if direct:                                           # the core alone, without the host: the emulator's joystick lines do not reach an application that came over the ICAP
            i = cmd.index("--icap"); cmd[i:i + 7] = ["--c64", "none", "--core", self.w + "/profiles/%s.toml" % cores[0]["id"], "--handover", "video=720p"]
            cmd[cmd.index("--caps") + 1] = "25E40202"; cmd[cmd.index("--firmware") + 1] = cores[0]["elf"]
        self.p = subprocess.Popen(cmd, stdout=open(self.logf, "wb"), stderr=subprocess.STDOUT, cwd=self.w)
        Gdb(self.gp).off()                                   # the machine waits at reset for a debugger
        for _ in range(100):
            try:
                self.c = socket.create_connection(("127.0.0.1", self.cp), timeout=400); break
            except OSError:
                time.sleep(0.1)
        self.f = self.c.makefile("rw", buffering=1)

    def ctl(self, line):
        self.f.write(line + "\n"); self.f.flush()
        while True:
            t = self.f.readline()
            if not t:
                raise RuntimeError("the control port closed (%s)" % self.logf)
            if t.startswith(("ok", "error")):
                return t

    def wait(self, ms): self.ctl("wait %d" % ms)

    def keys(self, *k):
        for x in k:
            self.ctl("key " + x); self.wait(400)

    def png(self, n): self.ctl("png %s/%s-%s.png" % (OUT, self.tag, n))

    def log(self): return open(self.logf, "rb").read().decode("latin1")

    def until(self, pat, n=1, secs=150):
        t = time.time()
        while time.time() - t < secs and self.p.poll() is None:
            if len(re.findall(pat, self.log())) >= n:
                return True
            time.sleep(0.05)
        return False

    def http(self, m, path, body=None, tok=None):
        r = urllib.request.Request("http://127.0.0.1:%d%s" % (self.hp, path), data=(body or "").encode() if m == "POST" else None, method=m, headers={"Authorization": "Bearer " + tok} if tok else {})
        try:
            with urllib.request.urlopen(r, timeout=25) as a:
                return a.status, a.read().decode("latin1")
        except urllib.error.HTTPError as e:
            return e.code, e.read().decode("latin1")
        except (OSError, ValueError) as e:
            return 0, str(e)

    def up(self, app, secs=120):
        t = time.time()
        while time.time() - t < secs and self.p.poll() is None:
            s, b = self.http("GET", "/v1/ui/hello")
            if s == 200 and '"app":"%s"' % app in b:
                return True
            time.sleep(0.4)
        return False

    def st(self, tok): return self.http("GET", "/v1/ui/state", tok=tok)

    def grant(self, secret):                                 # status, token, the text when there is no token
        s, b = self.http("POST", "/v1/ui/grant", '{"secret":"%s"}' % secret)
        t = json.loads(b).get("token", "") if s == 200 else ""
        return s, t, "" if t else b

    def ask(self, secret):                                   # after a refusal the same address waits 10 s, twice as long after each further one
        for _ in range(60):
            s = self.grant(secret)[0]
            if s != 503:
                return s
            self.wait(4000)
        return s

    def allow(self, secret, pic=None):                       # a new browser asks, RETURN at the board allows
        s, t, b = self.grant(secret)
        if s != 202:
            return s, t, b
        self.wait(1800)
        if pic:
            self.png(pic)
        self.keys("return"); self.wait(600)
        return self.grant(secret)

    def op(self, name, tok, **a): return self.http("POST", "/v1/ops/%s?%s" % (name, urllib.parse.urlencode(a)), tok=tok)

    def items(self, tok):
        try:
            return json.loads(self.st(tok)[1]).get("items", [])
        except ValueError:
            return []

    def pick(self, tok, title):                              # the focus on the row by the UI service, the RETURN at the board
        i = [x for x in self.items(tok) if x.get("title") == title]
        r = self.http("POST", "/v1/ui/intent", json.dumps({"do": "select", "item": i[0]["id"] if i else "-"}), tok); self.wait(300); return r

    def image(self):
        for d, _, fs in os.walk(self.w + "/usb"):
            if "image-1.img" in fs:
                return open(os.path.join(d, "image-1.img"), "rb").read()
        return b""

    def quit(self):
        try:
            self.ctl("quit")
        except Exception:
            pass
        try:
            self.p.wait(90)
        except subprocess.TimeoutExpired:
            self.p.kill()
        return self.p.returncode


# ---- the GCR of one sector: the data block behind the header of that sector
G = [10, 11, 18, 19, 14, 15, 22, 23, 9, 25, 26, 27, 13, 29, 30, 21]


def enc(d):
    r = b""
    for i in range(0, len(d), 4):
        v = 0
        for x in d[i:i + 4]:
            v = v << 10 | G[x >> 4] << 5 | G[x & 15]
        r += v.to_bytes(5, "big")
    return r


def dec(g):
    r = []
    for i in range(0, len(g), 5):
        v = int.from_bytes(g[i:i + 5], "big"); n = [G.index(v >> (35 - 5 * k) & 31) if (v >> (35 - 5 * k) & 31) in G else 0 for k in range(8)]
        r += [n[k] << 4 | n[k + 1] for k in range(0, 8, 2)]
    return bytes(r)


def gcr_put(t, sector, data):
    d = t + t[:400]
    for pos in range(len(t)):
        if d[pos] == 0xFF and d[pos + 1] != 0xFF:
            h = dec(d[pos + 1:pos + 11])
            if h[0] == 8 and h[2] == sector:
                q = pos + 11
                while not (d[q] == 0xFF and d[q + 1] != 0xFF):
                    q += 1
                x = 0
                for b in data:
                    x ^= b
                out = bytearray(t)
                for i, b in enumerate(enc(b"\x07" + data + bytes([x, 0, 0]))):
                    out[(q + 1 + i) % len(t)] = b
                return bytes(out)
    raise RuntimeError("no sector %d in the track" % sector)


def pat(s, n): return (s.encode() + b"." * 32)[:32] * (n // 32)


def core(cid, regs=""):
    vic = cid == "vc20"; k = "VC20" if vic else "AMI"
    return {"id": cid, "cor": ENV[k + "_COR"], "elf": ENV[k + "_ELF"], "prof": open(ENV[k + "_PROF"]).read().replace("[regs]\n", "[regs]\n" + regs), "name": "VIC-20" if vic else "Amiga 1200",
            "off": {a: int(b) for a, b in re.findall(r"^off (\S+) (\d+)", open(ENV[k + "_OFF"]).read(), re.M)}}


def sdcard(tag, stick, serial=None):
    """the volume of the stick as the image of an SD card: with a serial number, else one whose file cannot be written, the card's write protect switch"""
    w = os.path.join(OUT, "sd-" + tag); shutil.rmtree(w, ignore_errors=True); os.makedirs(w); open(w + "/q", "w").write("wait 1000\nquit\n")
    subprocess.call(["nice", "-n", "15", ENV["UE2EMU"], "run", "--board", "c64u", "--caps", CAPS, "--trx-io=on", "--c64", "none", "--firmware", ENV["HOST"], "--roms", ENV["ROMS"], "--flash", w + "/flash.bin",
                     "--usb-dir", stick, "--usb-dir-work", w + "/usb", "--headless", "--speed", "max", "--script", w + "/q"], stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT, cwd=w)
    img = next(os.path.join(d, "image-1.img") for d, _, fs in os.walk(w) if "image-1.img" in fs)
    if serial:
        subprocess.check_call([sys.executable, "-I", os.path.join(HERE, "t358_media.py"), "serial", img, w + "/sd.img", serial]); return w + "/sd.img"
    os.chmod(img, 0o444); return img


def medium(tag, cores, persist, mounts=""):
    d = os.path.join(OUT, "stick-" + tag); shutil.rmtree(d, ignore_errors=True)
    for c in cores:
        f = "%s/cores/%s" % (d, c["id"]); os.makedirs(f + "/roms"); shutil.copy(c["cor"], d + "/cores/")
        for n, s in ((("basic.bin", 8192), ("kernal.bin", 8192), ("char.bin", 4096), ("1541.rom", 16384)) if c["id"] == "vc20" else (("kick31.rom", 524288),)):
            open(f + "/roms/" + n, "wb").write(bytes(s))
        open("%s/%s.cfg" % (f, c["id"]), "w").write("[%s Settings]\nPersist medium mounts=%s\n%s" % (c["name"], persist, mounts))
        open(f + "/ui.token", "w").write(OLD)
    os.makedirs(d + "/disks")
    open(d + "/disks/work.d64", "wb").write(pat("D64-OLD-SECTOR", 256) + bytes(174848 - 256))
    open(d + "/disks/work.adf", "wb").write(bytes(3 * 5632) + pat("ADF-OLD-TRACK", 5632) + bytes(901120 - 4 * 5632))
    open(d + "/disks/work.hdf", "wb").write(bytes(100 * 512) + pat("HDF-OLD-SECTOR", 512) + bytes(4194304 - 101 * 512))
    return d


def menu_cfg(cores, root):
    return "# TRX64 boot menu\ncountdown=0\ndirect=0\ndefault=0\nvideo=-1,-1\n" + "".join("core=%s/cores/%s.cor|%s|%s|1|1|00000000\n" % (root, c["id"], c["name"], "0" * 64) for c in cores) + "end=%d\n" % len(cores)


def flash(tag, cores, version, root="/Usb0", token=None):
    p, m = os.path.join(OUT, "flash-%s.bin" % tag), os.path.join(OUT, "menu.cfg"); shutil.copy(ENV["FLASH"], p)
    fat = [sys.executable, "-I", os.path.join(ROOT, "tests", "updater", "fatwrite.py"), "--caps", CAPS]
    subprocess.check_call(fat + ["section", p, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + version], stdout=subprocess.DEVNULL)
    open(m, "w").write(menu_cfg(cores, root))
    if token:                                                # the board's token file, damaged
        open(m + "t", "w").write(token); subprocess.check_call(fat + ["put", p, "trx/ui.token", m + "t"], stdout=subprocess.DEVNULL)
    for n in ("boot.cfg", "trx/menu.cfg"):
        subprocess.check_call(fat + ["put", p, n, m], stdout=subprocess.DEVNULL)
    return p


def pages(e, tok, nm):
    e.ctl("rocker up"); e.wait(1500); e.png("f1"); t = [i.get("title") for i in e.items(tok)]
    row(t[:2] == ["Reset", "Restart Core"] and not [x for x in t[2:] if x and re.search(r"(?i)reset|reload|restart", x)], nm + ": F1 begins with Reset and Restart Core, no other reset or reload row", t)
    e.keys("f8"); e.wait(800); e.png("f8"); t = [i.get("title") for i in e.items(tok)]
    row(t and not [x for x in t if x and "restart" in x.lower()], nm + ": F8 has no Restart core", t)
    e.keys("f1"); e.pick(tok, "Reset"); e.keys("return"); e.wait(1500)
    row('"menu_open":false' in e.st(tok)[1].replace(" ", ""), nm + ": Reset closes the menu"); e.ctl("rocker up"); e.wait(1200)


def joystick(e, tok, nm):
    """the host's setting Joystick in menus is On (the start file says it): the stick moves the menu, but it is no answer to the question"""
    foc = lambda: json.loads(e.st(tok)[1]).get("focus")
    def moves():
        a = foc(); e.ctl("joy 2 down 200"); e.wait(700); return a != foc()
    e.ctl("rocker up"); e.wait(1500); m1 = moves()
    s = e.ask("browser0005"); e.wait(1400); e.ctl("joy 2 fire 200"); e.wait(400); e.ctl("joy 2 down 200"); e.wait(700); s2 = e.grant("browser0005")[0]; e.png("question-menu")
    row(m1 and s == 202 and s2 == 202, nm + ": the joystick moves the menu and is no answer to the question", (m1, s, s2))
    e.keys("a"); e.wait(600); s = e.grant("browser0005")[0]; m2 = moves(); e.png("question-over")
    row(s == 403 and m2, nm + ": after the question the menu is back and the joystick moves it again", (s, m2)); e.keys("runstop"); e.wait(800)
    row('"menu_open":false' in e.st(tok)[1], nm + ": RUN/STOP closes the menu")


def restart(e, c, tok, nm):
    """F1 Restart Core with a change that is in no file yet; the media as they are when the host has the board"""
    s, o = e.syms[c["id"]], c["off"]; vic = c["id"] == "vc20"
    if not vic:
        row("Shared folder.adf" in e.st(tok)[1], nm + ": the driver disk is in DF1")
    row(e.pick(tok, "Restart Core")[0] == 200, nm + ": the focus is on Restart Core")
    a = next(v for k, v in s.items() if k.startswith("_Z12boot_restart"))
    g = Gdb(e.gp); g.q("Z0,%x,4" % a); g.send("c")
    th = threading.Thread(target=lambda: e.keys("return")); th.start(); r = g.recv()
    if vic:
        ctx = struct.unpack("<I", bytes.fromhex(g.q("g"))[40:44])[0]                       # a0
        drv = g.u32(ctx + o["ctx_drive"]); tr = g.u32(drv + o["drv_gcr"]) + o["gcr_tracks"]; ta, tl = g.u32(tr), g.u32(tr + 4)
        g.wr(ta, gcr_put(g.rd(ta, tl), 0, pat("D64-NEW-" + nm, 256))); f = drv + o["drv_failed"]; g.wr(f, struct.pack("<I", g.u32(f) | 1)); ev = "track 1, %d GCR bytes" % tl
    else:
        w = s["_ZL5s_win"]; g.wr(0x01900000 + 3 * 5632, pat("ADF-NEW-" + nm, 5632)); d, n = w + o["win_dirty"], w + o["win_ndirty"]
        g.wr(d, bytes([g.rd(d, 1)[0] | 8])); g.wr(n, struct.pack("<I", g.u32(n) + 1)); ev = "DF0 track 3; HD0 unsynced %d" % g.rd(s["_ZL5s_sec"] + o["sec_unsynced"], 1)[0]
    g.q("z0,%x,4" % a); g.off(); th.join(); row(r[:3] in ("T05", "S05"), nm + ": Restart Core runs with a change that is in no file yet", ev)
    ok = e.until("a core asks to be started again"); img = e.image()
    row(ok and "WBSTAR 0, this core starts again" in e.log(), nm + ": the core left with the request, the host took it", re.findall(r"a core asks to be started again.*", e.log())[-1:])
    for m in (("D64",) if vic else ("ADF", "HDF")):
        row(pat("%s-NEW-%s" % (m, nm), 256) in img, nm + ": the change is in the .%s when the host has the board" % m.lower())
    ok = e.until(START, 2) and e.until("the media of before the restart go in again")
    names = ["Drive A"] if vic else ["DF0", "HD0"]
    row(ok and all(e.until(r"stored medium %s = \S+: mounted" % x, 1, 60) for x in names), nm + ": the same core started again and the media went in", re.findall(r"stored medium .*", e.log())[-2:])
    e.up("core"); e.wait(3000); row(e.log().count("phase Building the menu") <= 1, nm + ": without the host's menu")


def mount(e, cid, tok):
    if cid == "vc20":
        return [e.op("drive.mount", tok, slot="iec:drive_a", path="/Usb0/disks/work.d64", mode="rw")]
    return [e.op("window.mount", tok, path="/Usb0/disks/work.adf", slot=0), e.op("sectors.mount", tok, path="/Usb0/disks/work.hdf", unit=0), e.op("amiga.share_disk", tok)]


def media_in(e, tok): e.ctl("rocker up"); e.wait(1200); return "work." in e.st(tok)[1]


def back(e, tok):
    e.keys("f8"); e.wait(600); e.pick(tok, "Return to host menu"); e.keys("return"); ok = e.up("host"); e.wait(2500); return ok


def end(e, nm, tok, stick, cores):
    rc = e.quit(); t = e.log()
    row(rc == 0 and "halted:" not in t and "PANIC" not in t, nm + ": the run ended by itself", "rc %s" % rc)
    row(not (tok and tok in t), nm + ": no token in the log")
    row(not any(os.path.isfile("%s/cores/%s/restart.cfg" % (stick, c["id"])) for c in cores), nm + ": restart.cfg is gone")


def r_full(nm, cid, screen, persist, host_first):
    c, o = core(cid, "" if cid == "vc20" else "0x1A0 = 0x03\n0x1A4 = 0x64\n"), core("amiga1200" if cid == "vc20" else "vc20"); cs = [c, o]
    st = medium(nm, cs, persist); e = Emu(nm, ENV["HOST"], flash(nm, cs, ENV["VERSION"], token=None if host_first or cid != "vc20" else BAD), st, screen, cs); tok = ""
    row(e.up("host"), nm + ": the host is up"); e.wait(2500); e.png("host")
    if host_first:
        s, tok, b = e.allow("browser0001", "host-question"); row(len(tok) == 32, nm + ": a browser is allowed in the host", s)
    e.keys("return"); row(e.until(START, 1) and e.up("core"), nm + ": the core started from the menu", re.findall(START + ".*", e.log())[-1:]); e.wait(4000)
    s = e.st(OLD)[0]; row(s == 401, nm + ": the core's old ui.token opens nothing", s)
    if host_first:
        row(e.st(tok)[0] == 200, nm + ": the browser of the host is allowed in the core without a question", e.st(tok)[0])
    else:
        s, b = e.http("POST", "/v1/ui/grant"); row(s == 400, nm + ": an empty grant gives 400", b)
        s, tok, b = e.allow("browser0001", "question"); row(len(tok) == 32 and e.st(tok)[0] == 200, nm + ": the core asks, RETURN at the board allows", (s, b))
        s = e.grant("browser0002")[0]; e.wait(1300); r = e.http("POST", "/v1/ui/intent", '{"do":"key","key":"return"}', tok); s2 = e.grant("browser0002")[0]
        row(s == 202 and r[0] == 409 and s2 == 202, nm + ": a remote RETURN is no answer, the question stays", (s, r, s2))
        e.keys("a"); e.wait(500); s, t, b = e.grant("browser0002"); row(s == 403 and not t, nm + ": another key refuses", (s, b))
        s = e.ask("browser0004"); e.wait(700); e.ctl("key return 1500"); e.wait(300); s2 = e.grant("browser0004")[0]
        row(s == 202 and s2 == 202, nm + ": a RETURN pressed at 0.7 s and held 1.5 s is no answer", (s, s2)); e.keys("a")
        s = e.ask("browser0003"); e.wait(61500); s2, t, b = e.grant("browser0003"); row(s == 202 and s2 == 403 and not t, nm + ": 60 s without an answer refuse", (s, s2, b))
    if cid != "vc20":                                        # the sector the machine writes, before the disk is in: nothing is served while the menu holds the machine
        g = Gdb(e.gp); g.wr(0x01C80000, pat("HDF-NEW-" + nm, 512)); g.off()
    e.wait(500); r = mount(e, cid, tok); row(all(x[0] == 200 for x in r), nm + ": the media are in", r); e.wait(1500)
    pages(e, tok, nm); restart(e, c, tok, nm)
    if not host_first:
        row("a core made the board's access token: stored" in e.log(), nm + ": the host stored the token the core made")
    s = e.st(tok)[0]; row(s == 200, nm + ": the same browser is allowed after the restart without a question", s)
    row(media_in(e, tok), nm + ": the menu shows the media"); e.png("after-restart")
    if cid != "vc20":
        row("Shared folder.adf" not in e.st(tok)[1], nm + ": the core's own driver disk is out after the restart, DF1 is empty")
    ok = back(e, tok); s = e.st(tok)[0]; row(ok and s == 200, nm + ": back in the host's menu, the browser is allowed there", s)
    e.png("host-again"); e.keys("return"); ok = e.until(START, 3) and e.up("core"); e.wait(4000); m = media_in(e, tok)
    row(ok and m == (persist == "Yes"), nm + ": a normal start after that: media %s with Persist medium mounts = %s" % ("in" if m else "out", persist)); e.png("normal-start")
    if host_first:
        back(e, tok); e.keys("down", "return"); ok = e.until(START, 4) and e.up("core"); e.wait(3000); s = e.st(tok)[0]
        row(ok and s == 200 and "start file for /Usb0/cores/%s.cor" % o["id"] in e.log(), nm + ": the browser is allowed in the second core too", s)
    end(e, nm, tok, st, cs)


def r_inplace(nm, host, version, ro, trap):
    root = "/SD" if ro else "/Usb0"; c = core("vc20"); cs = [c]; st = medium(nm, cs, "Yes" if ro else "No", "Mount Drive A=/SD/disks/work.d64\n" if ro else "")
    if trap:                                                 # restart.cfg cannot be written: a folder with a file in it has the name
        os.makedirs(st + "/cores/vc20/restart.cfg"); open(st + "/cores/vc20/restart.cfg/x", "w").write("x")
    e = Emu(nm, host, flash(nm, cs, version, root), st, "720p60", cs, sdcard(nm, st) if ro else None)
    row(e.until("phase Building the menu", 1, 120), nm + ": the host is up"); e.wait(9000); e.png("host"); e.keys("return")
    row(e.up("core"), nm + ": the core started"); e.wait(6000); s, tok, b = e.allow("browser0001"); row(len(tok) == 32, nm + ": access", (s, b))
    if not ro:
        r = mount(e, "vc20", tok); row(r[0][0] == 200, nm + ": the disk is in", r)
    row(media_in(e, tok), nm + ": the menu shows the disk"); e.pick(tok, "Restart Core"); e.ctl("key return"); e.wait(4000); s, b = e.st(tok); n = e.log().count("[core] KERNAL:")
    row("returning to the host" not in e.log() and s == 200 and n == 2, nm + ": Restart Core stays in the core, the ROMs are loaded again and nothing hangs", (s, n))
    e.ctl("rocker up"); e.wait(1200); e.png("after"); b2 = e.st(tok)[1]
    if trap:                                                 # a card that takes no file gets no start file either: the core then knows of no host that starts it again, as under 0.3.9
        t = json.loads(b2)["status"]["text"]; row(t.startswith("Restarted without loading the core itself again"), nm + ": the menu's status says why", t)
    row("work.d64" in b2, nm + ": the disk is still in"); end(e, nm, tok, st, cs)


def r_card(nm):
    """the settings on the card (the pointer in the flash names it by its serial number): the core writes the token itself, over a token file without a token in it"""
    c = core("vc20"); cs = [c]; st = medium(nm, cs, "No"); os.makedirs(st + "/trx"); fl = flash(nm, cs, ENV["VERSION"], "/SD")
    for n, t in (("host.cfg", "[Setup]\nWizard=none\nVersion=%s\n" % ENV["VERSION"]), ("menu.cfg", menu_cfg(cs, "/SD")), ("boot.cfg", menu_cfg(cs, "/SD")), ("ui.token", BAD)):
        open(st + "/trx/" + n, "w").write(t)
    subprocess.check_call([sys.executable, "-I", os.path.join(HERE, "t358_media.py"), "ptr", fl, "multicore=sd\nsettings=multicore\nserial=00C0FFEE\n"])
    sd = sdcard(nm, st, "00C0FFEE"); e = Emu(nm, ENV["HOST"], fl, st, "720p60", cs, sd)
    row(e.up("host") and re.search(r"\[setloc\] pointer: sd, serial 00C0FFEE, settings on it.*there on /SD", e.log()), nm + ": the host is up with its settings on the card"); e.wait(3000); e.png("host")
    e.keys("return"); row(e.until(START, 1) and e.up("core"), nm + ": the core started"); e.wait(4000)
    s, tok, b = e.allow("browser0001"); row(len(tok) == 32 and e.st(tok)[0] == 200, nm + ": a damaged token file is no token: the core asks, RETURN allows", (s, b)); e.wait(2500)
    row(tok and tok.encode() in open(sd, "rb").read() and "the host stores the new token" not in e.log(), nm + ": the core wrote the token onto the card")
    media_in(e, tok); e.pick(tok, "Restart Core"); e.keys("return"); ok = e.until(START, 2) and e.up("core"); e.wait(4000); s = e.st(tok)[0]; row(ok and s == 200, nm + ": the same browser is allowed after the restart", s)
    e.ctl("rocker up"); e.wait(1200); ok = back(e, tok); s = e.st(tok)[0]; row(ok and s == 200, nm + ": and in the host", s); end(e, nm, tok, st, cs)


def r_joy(nm):
    c = core("vc20"); cs = [c]; st = medium(nm, cs, "No"); open(st + "/trx64-start.txt", "w").write("TRXSTART1\ncor=/Usb0/cores/vc20.cor\nconfig=\nsafe=0\njoymenu=1\nrestart=1\nagain=0\n")
    e = Emu(nm, "", flash(nm, cs, ENV["VERSION"]), st, "720p60", cs, direct=True)
    row(e.up("core") and "menus: joystick on" in e.log(), nm + ": the core is up, Joystick in menus is On"); e.wait(3000); s, tok, b = e.allow("browser0001"); row(len(tok) == 32, nm + ": access", (s, b)); e.wait(500)
    joystick(e, tok, nm); end(e, nm, tok, st, cs)


RUNS = {"v720": lambda: r_full("v720", "vc20", "720p60", "No", False), "v480": lambda: r_full("v480", "vc20", "480p60", "Yes", True),
        "a720": lambda: r_full("a720", "amiga1200", "720p60", "No", True), "a480": lambda: r_full("a480", "amiga1200", "480p60", "Yes", False),
        "v039": lambda: r_inplace("v039", ENV["HOST039"], "0.3.9", False, False), "vro": lambda: r_inplace("vro", ENV["HOST"], ENV["VERSION"], True, False),
        "vcard": lambda: r_card("vcard"), "vjoy": lambda: r_joy("vjoy"), "vdir": lambda: r_inplace("vdir", ENV["HOST"], ENV["VERSION"], False, True)}
if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for name in sys.argv[2:] or list(RUNS):
        try:
            RUNS[name]()
        except Exception as x:
            row(False, name + ": the script stopped", repr(x))
        subprocess.call(["pkill", "-P", str(os.getpid())])
    print("%d PASS, %d FAIL" % (sum(REP), len(REP) - sum(REP))); sys.exit(0 if all(REP) else 1)
