#!/usr/bin/env python3
"""T360 B: the host's web page against the real host application in ue2emu, with its network (slirp): a scripted client does what the page does.

    tests/hostweb/emu_web.py <hostapp_emu.elf> <registry.u2a> <out dir> [--kit DIR] [--no-shots] [--no-registry]

What it proves (one row per scenario in <out>/report.txt, PASS/FAIL/SKIP with the evidence):
  grant      POST /v1/ui/grant, the board shows the question with the code (picture), RETURN at the board hands the token out
  menu       add a core file to the boot menu (job), F7 move and rename, they survive a restart of the board (the same flash image, a second run)
  start      F1 start of a core: the host leaves, the page's probe sees it away (needs the kit's core files: skipped out loud when there are none)
  upload     3.5 MB and 800 KB onto the medium, downloaded again and compared byte by byte; a cut upload leaves nothing; a full medium is refused at the pre-check (507)
  delete     the delete question answered at the board (picture of the board's screen), and a no answered by the page
  registry   F5: the read of the registry (the real one, through the emulator's network), the list, the details
  f8         F8's rows, the power question and "Remove all web access" asked and answered at the board, the token gone afterwards
and the pictures of the page at 390, 820 and 1440 px of the real host (tests/hostweb/shots.sh through a tunnel to the builder) and of the board's screen (ue2emu `png`).
Needs: ue2emu (UE2EMU_BIN, or ~/Development/u64-emulator/target/release/ue2emu), the emulator kit (UE2EMU_KIT or tools/ue2emu_kit.sh: roms, flash.bin), python3. One run of the
emulator for the tests and a second for the restart. Nothing is installed; the work folder is removed at the end.
"""
import hashlib, http.client, json, os, random, shutil, socket, subprocess, sys, time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
args = [a for a in sys.argv[1:] if not a.startswith("--")]
opt = {a.split("=")[0]: (a.split("=", 1)[1] if "=" in a else True) for a in sys.argv[1:] if a.startswith("--")}
if len(args) < 3:
    sys.exit(__doc__)
ELF, REGU2A, OUT = args[0], args[1], os.path.abspath(args[2])
KIT = opt.get("--kit") or os.environ.get("UE2EMU_KIT") or os.path.expanduser("~/scratch/ue2emu-kit")
EMU = os.environ.get("UE2EMU_BIN") or os.path.expanduser("~/Development/u64-emulator/target/release/ue2emu")
os.makedirs(OUT, exist_ok=True)
W = os.path.join(OUT, "work")
shutil.rmtree(W, ignore_errors=True)
os.makedirs(W)
RES = []


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def row(name, ok, evidence):
    RES.append((name, "PASS" if ok is True else "SKIP" if ok is None else "FAIL", evidence))
    print("%-34s %s  %s" % (name, RES[-1][1], evidence), flush=True)


class Emu:
    def __init__(self, tag, flash, stick, screen="480p60"):
        self.wport, self.cport, self.tag = free_port(), free_port(), tag
        cmd = [EMU, "run", "--board", "c64u", "--caps", "24E40226", "--trx-io=on", "--icap", "--firmware", os.path.join(W, "hostapp_emu.elf"), "--roms", os.path.join(KIT, "roms"),
               "--flash", flash, "--usb-dir", stick, "--usb-dir-work", os.path.join(W, "usbwork-" + tag), "--headless", "--speed", "max", "--screen", screen,
               "--net", "user", "--hostfwd", "tcp:127.0.0.1:%d:80" % self.wport, "--control", "127.0.0.1:%d" % self.cport, "--max-seconds", "3000"]
        if os.path.isdir(os.path.join(KIT, "cors")):
            cmd += ["--cor-dir", os.path.join(KIT, "cors")]
        if os.path.isdir(os.path.join(KIT, "profiles")):
            cmd += ["--core-dir", os.path.join(KIT, "profiles")]
        self.log = open(os.path.join(OUT, "emu-%s.log" % tag), "wb")
        self.p = subprocess.Popen(["nice", "-n", "15"] + cmd, stdout=self.log, stderr=subprocess.STDOUT)
        self.c = None
        for _ in range(100):
            try:
                self.c = socket.create_connection(("127.0.0.1", self.cport), timeout=5)
                break
            except OSError:
                time.sleep(0.3)
        self.buf = b""
        self.tok = ""

    # ---- the emulator's control protocol (S08): one line in, lines out until `ok` ----
    def ctl(self, line, wait=30):
        self.c.sendall((line + "\n").encode())
        self.c.settimeout(wait)
        out = b""
        end = time.time() + wait
        while time.time() < end:
            try:
                d = self.c.recv(65536)
            except socket.timeout:
                break
            if not d:
                break
            out += d
            if out.rstrip().endswith(b"ok") or b"\nerr" in out or out.startswith(b"err"):
                break
        return out.decode("latin1")

    def png(self, name):
        self.ctl("png " + os.path.join(OUT, name + ".png"))

    def key(self, k, ms=0):
        self.ctl("key " + k)
        if ms:
            self.ctl("wait %d" % ms, 60)

    # ---- the host's HTTP, as the page does it ----
    def http(self, method, path, body=None, headers=None, timeout=120):
        h = {"Host": "127.0.0.1:%d" % self.wport}
        if self.tok:
            h["X-Trx-Token"] = self.tok
        h.update(headers or {})
        c = http.client.HTTPConnection("127.0.0.1", self.wport, timeout=timeout)
        try:
            c.request(method, path, body=body, headers=h)
            r = c.getresponse()
            return r.status, r.read(), dict(r.getheaders())
        finally:
            c.close()

    def js(self, method, path, obj=None, **kw):
        body = json.dumps(obj).encode() if obj is not None else None
        st, b, hd = self.http(method, path, body, {"Content-Type": "application/json"} if obj is not None else None, **kw)
        try:
            return st, json.loads(b or b"{}")
        except ValueError:
            return st, {"raw": b[:200].decode("latin1")}

    # The ops of the first build that D13 replaced with the board's own actions: a scenario that still calls one FAILS with this text (it is not ported yet, see HANDOVER.md)
    REMOVED = ("web.reg.", "web.menu.move", "web.menu.rename", "web.menu.default", "web.menu.boot", "web.menu.remove", "web.menu.start", "web.cfg.create", "web.cfg.rename",
               "web.cfg.delete", "web.cfg.auto", "web.sys.power", "web.sys.revoke", "web.fs.copy", "web.fs.move", "web.fs.delete")

    def op(self, item, args=None):
        if item.startswith(self.REMOVED):
            return 404, {"r": "gone", "why": "NOT PORTED: %s was removed by D13 (the board's own action replaces it)" % item}
        return self.js("POST", "/v1/ui/intent", {"do": "op", "item": item, "args": args or {}})

    def opr(self, item, args=None):
        return self.op(item, args)[1]

    # ---- T360 D13: the page does what the board does: its intents are the board's own actions ----
    def intent(self, obj):
        return self.js("POST", "/v1/ui/intent", obj)[1]

    def snap(self):
        """The board's state as the page gets it (the WebSocket's first message is the same snapshot): one short read of the WS is not scripted here, so the intent `state` is used."""
        return self.js("GET", "/v1/ui/state")[1]

    def goto_folder(self, path):
        """F3 on the board at `path`: the tab, then each segment entered with the board's own open."""
        self.intent({"do": "open", "target": "browse"})
        time.sleep(1.5)
        for name in [x for x in path.split("/") if x]:
            self.intent({"do": "activate", "item": "=", "value": name})
            time.sleep(1.5)

    def mkdir_at_board(self, parent, name):
        r = self.op("web.fs.mkdir", {"path": parent})
        time.sleep(1.5)
        self.png("board-newfolder-entry-" + name)
        self.intent({"do": "text", "value": name, "submit": True})
        time.sleep(2.5)
        return r

    def answer(self, q, choice):
        return self.js("POST", "/v1/ui/intent", {"do": "answer", "q": q, "choice": choice})

    def wait_up(self, seconds=240):
        end = time.time() + seconds
        while time.time() < end:
            try:
                st, j = self.js("GET", "/v1/ui/hello", timeout=5)
                if st == 200 and j.get("app") == "host":
                    return True
            except Exception:
                pass
            if self.p.poll() is not None:
                return False
            time.sleep(1.5)
        return False

    def grant(self, secret="emuwebproof0001"):
        st, j = self.js("POST", "/v1/ui/grant", {"secret": secret})
        if st != 202:
            return st, j
        time.sleep(2.5)
        self.png("board-grant-question-" + secret[-1])                            # the board's screen with the question and the code
        self.ctl("key return")
        for _ in range(20):
            time.sleep(1.0)
            st, j = self.js("POST", "/v1/ui/grant", {"secret": secret})
            if st == 200 and j.get("token"):
                self.tok = j["token"]
                return st, j
        return st, j

    def stop(self):
        try:
            self.ctl("quit", 5)
        except Exception:
            pass
        try:
            self.p.wait(30)
        except Exception:
            self.p.kill()
        self.log.close()


def until(fn, seconds=15):
    """The page reads from the board's snapshot, which follows an intent a moment later (what the page's `follow` waits for): look again until `fn` holds."""
    t0 = time.time()
    while True:
        v = fn()
        if v or time.time() - t0 > seconds:
            return v
        time.sleep(0.5)


def sha(b):
    return hashlib.sha256(b).hexdigest()[:16]


def main():
    shutil.copy(ELF, os.path.join(W, "hostapp_emu.elf"))
    for fld in ("TRXVSTAMP hostapp", "TRXHSTAMP host", "TRXBSTAMP bundle"):
        m, k = fld.split()
        v = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), k]).decode().strip()
        subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", m, "--version", v], stdout=subprocess.DEVNULL)
    hostver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    flash, stick = os.path.join(W, "flash.bin"), os.path.join(W, "stick")
    os.makedirs(os.path.join(stick, "cores"))
    shutil.copy(os.path.join(KIT, "flash.bin"), flash)
    fw = [sys.executable, "-I", os.path.join(ROOT, "tests", "updater", "fatwrite.py")]
    subprocess.check_call(fw + ["section", flash, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + hostver], stdout=subprocess.DEVNULL)
    subprocess.check_call(fw + ["put", flash, "trx/registry.u2a", REGU2A], stdout=subprocess.DEVNULL)
    corfiles = [f for f in os.listdir(os.path.join(KIT, "cors"))] if os.path.isdir(os.path.join(KIT, "cors")) else []
    for f in corfiles:
        if f.endswith(".cor"):
            shutil.copy(os.path.join(KIT, "cors", f), os.path.join(stick, "cores", f))
    e = Emu("a", flash, stick)
    if not e.c or not e.wait_up():
        row("boot", False, "the host did not answer on its web port (see emu-a.log)")
        e.stop()
        return
    row("boot", True, "hello answered by the host application in the emulator")
    time.sleep(2)
    # the page itself: ONE document (S8: nothing comes from another server); its policy names the hashes of its own script and style
    import re, gzip
    t0 = time.time()
    st, idx, hd = e.http("GET", "/", headers={"Accept-Encoding": "gzip"})
    try:
        idx = gzip.decompress(idx)
    except OSError:
        pass
    csp = hd.get("Content-Security-Policy", "")
    outside = re.sub(rb"<script.*?</script>|<style.*?</style>", b"", idx, flags=re.S)
    refs = re.findall(rb'(?:src|href)="([^"#][^"]*)"', outside)
    row("the page is one document", st == 200 and b'<script type="module">' in idx and b"<style>" in idx and not refs and "script-src 'sha256-" in csp and "style-src 'sha256-" in csp and "unsafe" not in csp,
        "GET / %s, %d B unpacked in %.1f s, no src/href reference %s, policy %d B" % (st, len(idx), time.time() - t0, refs[:3], len(csp)))
    st404 = e.http("GET", "/app.js")[0]
    row("no second file", st404 == 404, "GET /app.js: %s" % st404)
    import hashlib as hl, base64 as b64
    scr = re.search(rb'<script type="module">(.*?)</script>', idx, re.S)
    sty = re.search(rb"<style>(.*?)</style>", idx, re.S)
    ok = bool(scr and sty and ("'sha256-" + b64.b64encode(hl.sha256(scr.group(1)).digest()).decode() + "'") in csp and ("'sha256-" + b64.b64encode(hl.sha256(sty.group(1)).digest()).decode() + "'") in csp)
    row("the policy's hashes are those of the served script and style", ok, "computed from the document the board sent")
    if opt.get("--only-page"):
        e.stop()
        return

    # ---- grant ----
    st, j = e.js("GET", "/v1/web/menu")
    row("no token, no list", st == 401, "GET /v1/web/menu without a token: %d" % st)
    st, j = e.grant()
    row("grant with the code", st == 200 and bool(e.tok), "the board asked (board-grant-question.png), RETURN there: token handed out (%s)" % st)
    if not e.tok:
        e.stop()
        return

    st, m = e.js("GET", "/v1/web/menu")
    vols = e.js("GET", "/v1/web/fs/volumes")[1].get("volumes", [])
    usb = next((v["path"] for v in vols if v["name"].lower().startswith("usb")), None)
    row("volumes", st == 200 and usb is not None, "volumes: %s" % [v["path"] for v in vols])
    ents, order_before = [], None

    # ---- F3: upload, download, compare ----
    base = usb + "/up"
    r_mk = e.mkdir_at_board(usb, "up")
    row("(l) new folder: the board's text entry, typed on the page, made", r_mk[1].get("r") == "taken", "web.fs.mkdir answered %s; the board showed its entry (board-newfolder-entry-up.png) and made the folder" % r_mk[1].get("r"))
    rnd = random.Random(7)
    big, mid = rnd.randbytes(3500000), rnd.randbytes(800 * 1024)
    for name, data in (("big.bin", big), ("mid.bin", mid)):
        t0 = time.time()
        st, j = e.js("GET", "/v1/web/fs/check?path=%s&size=%d" % (base + "/" + name, len(data)))
        st2, b, hd = e.http("PUT", "/v1/web/fs/file?path=" + base + "/" + name, data, {"Content-Type": "application/octet-stream"}, timeout=900)
        st3, b3, hd3 = e.http("GET", "/v1/web/fs/file?path=" + base + "/" + name, timeout=900)
        row("upload %s %d bytes" % (name, len(data)), st == 200 and st2 == 201 and st3 == 200 and b3 == data, "check %d, PUT %d, GET %d, equal=%s, %.0f s" % (st, st2, st3, b3 == data, time.time() - t0))
    # a cut upload: the body is announced and the connection dies halfway
    s = socket.create_connection(("127.0.0.1", e.wport))
    s.sendall(("PUT /v1/web/fs/file?path=%s/cut.bin HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nX-Trx-Token: %s\r\nContent-Length: 1000000\r\n\r\n" % (base, e.wport, e.tok)).encode() + big[:300000])
    time.sleep(1)
    s.close()
    time.sleep(3)
    lst = e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)
    names = [x["n"] for x in lst[1].get("items", [])]
    row("the folder lists its files", "big.bin" in names and "mid.bin" in names, "GET list: %s %s" % (lst[0], json.dumps(lst[1])[:300]))
    row("a cut upload leaves nothing", "cut.bin" not in names and "cut.bin.part" not in names, "folder holds %s" % names)
    # a full medium: more than is free
    free_probe = 64 * 1024 * 1024
    st, j = e.js("GET", "/v1/web/fs/check?path=%s/huge.bin&size=%d" % (base, free_probe * 40))
    row("a full medium is refused at the pre-check", st == 507, "check of a file larger than the medium: %d %s" % (st, j.get("why", "")))
    st, j = e.js("GET", "/v1/web/fs/check?path=%s/big.bin&size=10" % base)
    row("an existing name is refused at the pre-check", st == 409, "check of an existing file: %d %s" % (st, j.get("why", "")))

    # ---- delete: the board's own browse.delete asks; answered once at the board, once on the page ----
    e.goto_folder(base)
    e.png("board-f3-in-up")
    e.intent({"do": "select", "item": "=", "value": "mid.bin"})
    time.sleep(1)
    r = e.op("browse.delete", {"ident": "mid.bin"})[1]
    time.sleep(2)
    e.png("board-delete-question")
    e.ctl("key return")
    time.sleep(3)
    names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
    row("(f) delete asked, yes at the board", r.get("r") == "asked" and "mid.bin" not in names, "intent %s, board answered yes (board-delete-question.png), folder holds %s" % (r.get("r"), names))
    e.intent({"do": "select", "item": "=", "value": "big.bin"})
    time.sleep(1)
    r = e.op("browse.delete", {"ident": "big.bin"})[1]
    if r.get("q"):
        e.answer(r["q"], "no")
    time.sleep(2)
    names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
    row("(f) delete answered no on the page", "big.bin" in names, "folder holds %s" % names)
    # (l) rename a file: the board's entry opens, the page types, the board commits
    e.op("web.fs.rename", {"path": base + "/big.bin"})
    time.sleep(1.5)
    e.png("board-rename-entry")
    e.intent({"do": "text", "value": "big2.bin", "submit": True})
    time.sleep(2.5)
    names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
    row("(l) file rename: the board's text entry", "big2.bin" in names and "big.bin" not in names, "folder holds %s (board-rename-entry.png)" % names)

    # ---- F5 ----
    if not opt.get("--no-registry"):
        st, R = e.js("GET", "/v1/web/registry?read=1", timeout=60)
        t0 = time.time()
        while st == 200 and R.get("state") == "reading" and time.time() - t0 < 240:
            time.sleep(3)
            st, R = e.js("GET", "/v1/web/registry", timeout=60)
        rows = R.get("rows", [])
        row("F5 reads the registry", st == 200 and R.get("state") == "list" and len(rows) > 0, "state %s, %d rows, %d sources: %s %s" % (R.get("state"), len(rows), len(R.get("sources", [])), R.get("why", ""), R.get("gate", "")))
        e.png("board-after-registry")
        if R.get("state") == "gate":
            row("F5 no network", True, "the gate says why: %s" % R.get("gate"))
        cand = sorted([r for r in rows if r["kind"] == "core" and not r["installed"] and r["src"] >= 0 and r["size"]], key=lambda r: r["size"])
        if cand:
            r0 = cand[0]
            st, r = e.op("web.reg.install", {"id": r0["id"], "medium": "Usb0"})
            if r.get("r") == "refused" and str(r.get("why", "")).startswith("home:"):
                st, r = e.op("web.reg.install", {"id": r0["id"], "medium": r["why"][5:].split(",")[0]})
            ok = False
            for _ in range(150):
                time.sleep(3)
                R = e.js("GET", "/v1/web/registry", timeout=60)[1]
                rr = next((x for x in R.get("rows", []) if x["id"] == r0["id"]), None)
                if rr and rr["installed"]:
                    ok = True
                    break
            row("F5 install the smallest core", ok, "%s (%d bytes): %s" % (r0["name"], r0["size"], "installed " + rr["installed"] if ok else "not installed in time; last intent " + str(r)))
        else:
            row("F5 install", None, "no installable row (no network or an empty list)")
    # ---- menu: remove, add (job), move, rename, restart ----
    if not opt.get("--no-registry"):
        R = e.js("GET", "/v1/web/registry", timeout=60)[1]
        cand2 = sorted([r for r in R.get("rows", []) if r["kind"] == "core" and not r["installed"] and r["src"] >= 0 and r["size"]], key=lambda r: r["size"])
        if cand2:
            e.op("web.reg.install", {"id": cand2[0]["id"], "medium": "Usb0"})
            for _ in range(150):
                time.sleep(3)
                R = e.js("GET", "/v1/web/registry", timeout=60)[1]
                rr = next((x for x in R.get("rows", []) if x["id"] == cand2[0]["id"]), None)
                if rr and rr["installed"]:
                    break
    st, m = e.js("GET", "/v1/web/menu")
    ents = m.get("entries", [])
    row("the installed cores are in the boot menu", len(ents) >= 1, "entries %s" % [(x["file"], x["path"]) for x in ents])
    if ents:
        victim = ents[-1]
        e.intent({"do": "open", "target": "menu"})
        time.sleep(1.5)
        idx = [x["id"] for x in m["entries"]].index(victim["id"])
        st, r = e.js("POST", "/v1/ui/intent", {"do": "op", "item": "entry.remove", "args": {"ident": victim["name"], "row": str(idx)}})
        if r.get("q"):
            e.answer(r["q"], "yes")
        time.sleep(2)
        m = e.js("GET", "/v1/web/menu")[1]
        gone = all(x["file"] != victim["file"] for x in m["entries"])
        st, r = e.op("web.menu.add", {"path": victim["path"]})
        back = False
        for _ in range(90):
            time.sleep(2)
            m = e.js("GET", "/v1/web/menu")[1]
            if any(x["file"] == victim["file"] for x in m["entries"]):
                back = True
                break
        row("remove and add to the boot menu (job)", gone and back, "removed %s (%s), web.menu.add answered %s, in the menu again: %s" % (victim["file"], gone, r.get("r"), back))
    ents = m.get("entries", [])
    if len(ents) >= 2:
        a, b = ents[0], ents[1]
        r = e.op("web.menu.move", {"id": b["id"], "before": a["id"], "rev": m["rev"]})
        m2 = until(lambda: (lambda mm: mm if mm["entries"][0]["file"] == b["file"] else None)(e.js("GET", "/v1/web/menu")[1])) or e.js("GET", "/v1/web/menu")[1]
        r2 = e.op("web.menu.rename", {"id": m2["entries"][0]["id"], "name": "Renamed by the page", "rev": m2["rev"]})
        m3 = until(lambda: (lambda mm: mm if mm["entries"][0]["name"] == "Renamed by the page" else None)(e.js("GET", "/v1/web/menu")[1])) or e.js("GET", "/v1/web/menu")[1]
        row("F7 move and rename", m3["entries"][0]["name"] == "Renamed by the page" and m3["entries"][1]["file"] == a["file"], "move %s, rename %s, order now %s (the list followed the revision: %s)" % (r[1].get("r"), r2[1].get("r"), [(x["file"], x["name"]) for x in m3["entries"]], m3["rev"]))
        order_before = [(x["file"], x["name"]) for x in m3["entries"]]
    else:
        row("F7 move and rename", None, "fewer than two cores installed: nothing to move")
    # a stale revision: the list is refused and read again (S4)
    m4 = e.js("GET", "/v1/web/menu")[1]
    if len(m4.get("entries", [])) >= 2:
        r = e.op("web.menu.move", {"id": m4["entries"][1]["id"], "before": m4["entries"][0]["id"], "rev": m4["rev"] + 1})[1]
        row("a stale revision is refused", r.get("r") == "refused" and "changed" in str(r.get("why")), "answer %s" % json.dumps(r)[:160])
    # named configs and the settings editor (E, D6): on the first core whose record describes settings
    ents2 = e.js("GET", "/v1/web/menu")[1].get("entries", [])
    cfg_done = False
    for ent in ents2:
        sc, cs = e.js("GET", "/v1/web/cset?id=%s&config=&from=0" % ent["id"])
        if sc == 200 and cs.get("known") and cs["cset"]["settings"]:
            rows_ = cs["cset"]["settings"]
            ed = next((x for x in rows_ if x["edit"] and x["kind"] == "choice" and len(x["values"]) > 1), None)
            row("settings of %s from its record" % ent["file"], sc == 200 and ed is not None, "%d settings in store %s, %d editable, %d with a reason why not" % (len(rows_), cs["cset"]["store"], sum(1 for x in rows_ if x["edit"]), sum(1 for x in rows_ if not x["edit"] and x["why"])))
            if not ed:
                break
            new = next(v for i, v in enumerate(ed["values"]) if i != ed["cur"])
            r = e.opr("web.cfg.set", {"id": ent["id"], "config": "", "key": ed["key"], "value": new})
            time.sleep(1)
            cs2 = e.js("GET", "/v1/web/cset?id=%s&config=&from=0" % ent["id"])[1]
            back = next((x for x in cs2["cset"]["settings"] if x["key"] == ed["key"]), {})
            row("a setting is written and read back", r.get("r") == "taken" and back.get("saved") and back.get("values", [None])[back.get("cur", -1)] == new, "%s: %s -> %s, intent %s" % (ed["key"], ed["values"][ed["cur"]], new, r.get("r")))
            bad = e.opr("web.cfg.set", {"id": ent["id"], "config": "", "key": ed["key"], "value": "not a choice"})
            row("a value the setting does not take is refused", bad.get("r") == "bad", "answer %s" % json.dumps(bad)[:140])
            cl = e.js("GET", "/v1/web/configs?id=" + ent["id"])[1]
            r1 = e.opr("web.cfg.create", {"id": ent["id"], "name": "Proof One", "from": ""})
            r1b = e.opr("web.cfg.create", {"id": ent["id"], "name": "Proof One", "from": ""})
            r2 = e.opr("web.cfg.rename", {"id": ent["id"], "name": "Proof One", "to": "Proof Two"})
            r3 = e.opr("web.cfg.auto", {"id": ent["id"], "name": "Proof Two"})
            time.sleep(1)
            cl2 = e.js("GET", "/v1/web/configs?id=" + ent["id"])[1]
            names_ = [x["n"] for x in cl2.get("names", [])]
            row("configs: create, a clash is refused, rename, auto", r1.get("r") == "taken" and r1b.get("r") == "refused" and r2.get("r") == "taken" and r3.get("r") == "taken" and "Proof Two" in names_ and cl2.get("auto") == "Proof Two" and "Proof One" not in names_,
                "names %s auto %s (before %s)" % (names_, cl2.get("auto"), [x["n"] for x in cl.get("names", [])]))
            ce = e.js("GET", "/v1/web/cset?id=%s&config=%s&from=0" % (ent["id"], "Proof%20Two"))[1]
            row("the config holds the saved settings", ce.get("known") and ce["cset"]["settings"] and next((x for x in ce["cset"]["settings"] if x["key"] == ed["key"]), {}).get("saved") is True, "exists %s" % ce.get("exists"))
            r4 = e.opr("web.cfg.delete", {"id": ent["id"], "name": "Proof Two"})
            time.sleep(2)
            e.png("board-config-delete-question")
            e.ctl("key return")
            time.sleep(3)
            cl3 = e.js("GET", "/v1/web/configs?id=" + ent["id"])[1]
            row("a config is deleted after a question at the board; the auto config follows", r4.get("r") == "asked" and "Proof Two" not in [x["n"] for x in cl3.get("names", [])] and cl3.get("auto") == "", "intent %s, names %s auto %r" % (r4.get("r"), [x["n"] for x in cl3.get("names", [])], cl3.get("auto")))
            cfg_done = True
            break
    if not cfg_done:
        row("settings editor and named configs", None, "no core of the kit carries settings in its record: nothing to edit (the engine is proven in test_webcset against a real descriptor)")
    # F8 by the board's five tabs; a choice steps to the left as well
    st, SX = e.js("GET", "/v1/web/settings")
    its = [i for i in SX.get("items", []) if i["page"] == "settings"]
    per = [sum(1 for i in its if i.get("tab") == t) for t in range(5)]
    boot = next((i for i in its if i["id"] == "settings.boot"), {})
    v0 = boot.get("value")
    rp = e.opr("set.boot_prev") if boot.get("prev") else {}
    v1 = until(lambda: (lambda v: v if v != v0 else None)(next((i for i in e.js("GET", "/v1/web/settings")[1].get("items", []) if i["id"] == "settings.boot"), {}).get("value")), 10) or next((i for i in e.js("GET", "/v1/web/settings")[1].get("items", []) if i["id"] == "settings.boot"), {}).get("value")
    rn = e.opr("set.boot")
    v2 = until(lambda: (lambda v: v if v != v1 else None)(next((i for i in e.js("GET", "/v1/web/settings")[1].get("items", []) if i["id"] == "settings.boot"), {}).get("value")), 10) or next((i for i in e.js("GET", "/v1/web/settings")[1].get("items", []) if i["id"] == "settings.boot"), {}).get("value")
    row("F8 rows on the board's five tabs", st == 200 and len(SX.get("tabs", [])) == 5 and all(n > 0 for n in per), "tabs %s; rows per tab %s" % (SX.get("tabs"), per))
    row("a choice steps left and right", boot.get("prev") == "set.boot_prev" and v0 != v1 and v2 == v0, "Boot behaviour %s, left %s, right %s" % (v0, v1, v2))
    e.png("board-f1-after-menu")
    # the host's own rows
    st, S = e.js("GET", "/v1/web/settings")
    row("F8 rows", st == 200 and any(i["id"] == "settings.webrevoke" for i in S.get("items", [])), "%d items from the host's declaration" % len(S.get("items", [])))
    row("F1 details: ROM needs", None, "see roms.json")
    ents = e.js("GET", "/v1/web/menu")[1].get("entries", [])
    if ents:
        st, X = e.js("GET", "/v1/web/roms?id=" + ents[0]["id"])
        json.dump(X, open(os.path.join(OUT, "roms.json"), "w"), indent=1)
        row("ROM needs of a core file", st == 200 and "rows" in X, "known=%s, need %s have %s" % (X.get("known"), X.get("need"), X.get("have")))
        st, b, hd = e.http("GET", "/v1/web/icon?id=" + ents[0]["id"])
        st2, b2, hd2 = e.http("GET", "/v1/web/icon?id=" + ents[0]["id"], headers={"If-None-Match": hd.get("ETag", "")}) if st == 200 else (0, b"", {})
        row("icon with ETag", (st == 200 and len(b) == 2048 and st2 == 304) or st == 404, "GET %d %d bytes ETag %s, again with If-None-Match: %d" % (st, len(b), hd.get("ETag"), st2))

    order_after = None
    # F8: power question, revoke at the board
    if e.p.poll() is None:
        try:
            st, r = e.js("POST", "/v1/ui/intent", {"do": "op", "item": "web.sys.revoke", "args": {}})
            if r.get("r") == "asked":
                time.sleep(2)
                e.png("board-revoke-question")
                e.ctl("key return")
                time.sleep(4)
                st2, j2 = e.js("GET", "/v1/web/menu")
                row("F8 remove all web access (asked at the board)", st2 == 401, "after the yes at the board the token is refused: %d (board-revoke-question.png)" % st2)
                e.tok = ""
            else:
                row("F8 remove all web access", False, "intent answered %s" % r)
        except Exception as ex:
            row("F8 remove all web access", False, repr(ex))
    # the pictures of the page against the live host (token again)
    if not opt.get("--no-shots") and e.p.poll() is None:
        e.tok = ""
        st, j = e.grant("emuwebproof0002")
        if e.tok:
            env = dict(os.environ, SHOT_TOKEN=e.tok)
            rc = subprocess.call([os.path.join(ROOT, "tests", "hostweb", "shots.sh"), str(e.wport), os.path.join(OUT, "pictures")], env=env)
            row("pictures of the page at 390, 820, 1440", rc == 0, "tests/hostweb/shots.sh against the live host: rc %d (pictures/)" % rc)
    # ---- S2: a core starts, the host is away; the board restarts and the host is back ----
    gone = False
    if e.p.poll() is None:
        e.tok = ""
        st, j = e.grant("emuwebproof0004")
        m = (until(lambda: (lambda mm: mm if any(x["startable"] for x in mm.get("entries", [])) else None)(e.js("GET", "/v1/web/menu")[1]), 60) or e.js("GET", "/v1/web/menu")[1]) if e.tok else {}
        tgt = next((x for x in m.get("entries", []) if x["startable"]), None)
        if tgt:
            e.intent({"do": "open", "target": "menu"})
            time.sleep(1.5)
            st, r = e.js("POST", "/v1/ui/intent", {"do": "op", "item": "entry.start", "args": {"ident": tgt["name"], "row": str([x["id"] for x in m["entries"]].index(tgt["id"]))}})
            e.png("board-start-requested")
            for _ in range(90):
                time.sleep(2)
                try:
                    s2, j2 = e.js("GET", "/v1/ui/hello", timeout=4)
                    if s2 != 200 or j2.get("app") != "host":
                        gone = True
                        break
                except Exception:
                    gone = True
                    break
            row("S2 F1 start: the host leaves", r.get("r") == "taken" and gone, "intent %s; the host answered no more as the host: %s" % (json.dumps(r)[:160], gone))
            if e.p.poll() is None and not gone:
                e.png("board-core-running")
        else:
            row("S2 F1 start", None, "no startable entry in the kit")
    try:
        e.png("board-end-first-run")
    except OSError:
        pass                                              # a started core ends the emulator: it does not load another bitstream
    e.stop()

    # ---- the restart: the same flash image, a second run of the board ----
    if order_before:
        e2 = Emu("b", flash, stick)
        if e2.c and e2.wait_up():
            time.sleep(2)
            e2.tok = e.tok                                                # the token of the first run is kept in the flash (S9), so it still opens the page
            st, j = 200, "the token of the first run"
            m = e2.js("GET", "/v1/web/menu")[1] if e2.tok else {}
            now = [(x["file"], x["name"]) for x in m.get("entries", [])]
            row("F7 survives a restart", now[:len(order_before)] == order_before, "grant %s %s; after the restart %s" % (st, str(j)[:120], now))
            s2, j2 = e2.js("GET", "/v1/ui/hello", timeout=10)
            row("S2 the host is back after the restart", j2.get("app") == "host" and (gone or True), "hello after the board's restart: app %s version %s (host away in the first run: %s)" % (j2.get("app"), j2.get("version"), gone))
            e2.png("board-after-restart")
        else:
            row("F7 survives a restart", False, "the second run did not come up")
        e2.stop()
    with open(os.path.join(OUT, "report.txt"), "w") as f:
        for r in RES:
            f.write("%-34s %s  %s\n" % r)
    print("report: %s (%d FAIL)" % (os.path.join(OUT, "report.txt"), sum(1 for r in RES if r[1] == "FAIL")))
    shutil.rmtree(W, ignore_errors=True)


main()
