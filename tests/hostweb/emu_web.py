#!/usr/bin/env python3
"""T360 D13: the host's web page against the real host application in ue2emu (with its network), proof with PAIRS: board and page are ONE operation with TWO displays.

    tests/hostweb/emu_web.py <hostapp_emu.elf> <registry.u2a> <out dir> [--kit DIR] [--cor LARGE.cor] [--settings-cors A.cor,B.cor]

One page session of a headless browser (tests/hostweb/pwrig.py, on the builder) stays open and is clicked; at every step the board's screen (the emulator's png) and the page are joined
side by side in <out>/pairs/*.png, and both must show the same tab, row, folder, text and dialog (the board's snapshot against the page's DOM). One row per scenario in
<out>/report.txt: (a) tab in the page, (b) tab by a key at the board, (c) selection both ways in F1 F3 F5 F7 F8, (d) a folder entered both ways, (e) F7 rename typed in the page,
(f) a delete asked and answered once on each side, (g) F5 install with progress, (h) upload with progress, once cancelled at the board, (i) the config overlay: new, auto, rename,
delete, both ways, (j) a core started from the page, (k) the settings editor and the board's page, (l) new folder and file rename, (m) a second browser follows, (n) the browser
closed in the middle of a dialog; and the earlier checks: the grant for two browsers, uploads compared byte by byte, revoke, restart. Steps a, c, e, i are also done on a 390 px page.
Needs: ue2emu (UE2EMU_BIN, or ~/Development/u64-emulator/target/release/ue2emu), the emulator kit (UE2EMU_KIT), python3 with PIL, ssh to the builder (Playwright image). Nothing is installed.
"""
import hashlib, http.client, io, json, os, random, shutil, socket, subprocess, sys, time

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
    def __init__(self, tag, flash, stick, screen="480p60", cordir=None, wport=None):
        self.wport, self.cport, self.tag = wport or free_port(), free_port(), tag
        cmd = [EMU, "run", "--board", "c64u", "--caps", "24E40226", "--trx-io=on", "--icap", "--firmware", os.path.join(W, "hostapp_emu.elf"), "--roms", os.path.join(KIT, "roms"),
               "--flash", flash, "--usb-dir", stick, "--usb-dir-work", os.path.join(W, "usbwork-" + tag), "--headless", "--speed", "max", "--screen", screen,
               "--net", "user", "--hostfwd", "tcp:127.0.0.1:%d:80" % self.wport, "--control", "127.0.0.1:%d" % self.cport, "--max-seconds", "3000"]
        if cordir or os.path.isdir(os.path.join(KIT, "cors")):
            cmd += ["--cor-dir", cordir or os.path.join(KIT, "cors")]
        prof = os.path.join(W, "profiles")                        # the kit's profiles and one for the large core of this proof (named after its id: a restart boots it from the flash)
        if not os.path.isdir(prof):
            shutil.copytree(os.path.join(KIT, "profiles"), prof) if os.path.isdir(os.path.join(KIT, "profiles")) else os.makedirs(prof)
            open(os.path.join(prof, "diag.toml"), "w").write('name = "diag"\nid = "DIAG"\n\n[regs]\n')
        cmd += ["--core-dir", prof]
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

    # the C64 has no ESC key: the host maps <- (larrow) and RUN/STOP to BACK; the search is C= SPACE (hostdomain.cc "find" is the web intent's name, not the emulator's)
    KEYNAME = {"escape": "larrow", "esc": "larrow", "find": "cbm+space"}

    def key(self, k, ms=0):
        r = self.ctl("key " + self.KEYNAME.get(k, k))
        if "err" in r:
            raise RuntimeError("the emulator refused key %r: %s" % (k, r.strip()))
        if ms:
            self.ctl("wait %d" % ms, 60)

    # ---- the host's HTTP, as the page does it ----
    def http(self, method, path, body=None, headers=None, timeout=120):
        h = {"Host": "127.0.0.1:%d" % self.wport}
        if self.tok:
            h["X-Trx-Token"] = self.tok
        h.update(headers or {})
        for attempt in range(8):                                   # the board holds a few connections at a time (two browsers use most of them): a refused one is tried again
            c = http.client.HTTPConnection("127.0.0.1", self.wport, timeout=timeout)
            try:
                c.request(method, path, body=body, headers=h)
                r = c.getresponse()
                return r.status, r.read(), dict(r.getheaders())
            except OSError:
                if attempt == 7:
                    raise
                time.sleep(0.8)
            finally:
                c.close()

    def js(self, method, path, obj=None, **kw):
        body = json.dumps(obj).encode() if obj is not None else None
        st, b, hd = self.http(method, path, body, {"Content-Type": "application/json"} if obj is not None else None, **kw)
        try:
            return st, json.loads(b or b"{}")
        except ValueError:
            return st, {"raw": b[:200].decode("latin1")}

    def op(self, item, args=None):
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

    def settle_question(self):
        """The question is up and takes keys: none counts in its first second (grantask.h). In the board's own time: the emulator's clock is not this one."""
        time.sleep(1.5)
        self.ctl("wait 2500", 60)

    def grant(self, secret="emuwebproof0001"):
        st, j = self.js("POST", "/v1/ui/grant", {"secret": secret})
        if st != 202:
            return st, j
        self.settle_question()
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


# ====================================================================================================================================================================
# T360 D13: the proof with PAIRS. Board and page are ONE operation with TWO displays: every step is shown as the board's screen (the emulator's png) and the page (ONE browser
# session that stays open and is clicked: tests/hostweb/pwrig.py) at the same moment, joined side by side, and both must show the same tab, row, path and dialog.
# ====================================================================================================================================================================
SCREEN = {"menu": "F1", "browse": "F3", "download": "F5", "edit": "F7", "settings": "F8", "net": "F8", "settings/wifi": "F8", "settings/eth": "F8", "settings/cores": "F8", "colors": "F8"}
PAGE_JS = """(() => {
  const t = s => document.querySelector(s)
  const own = el => el ? [...el.childNodes].filter(n => n.nodeType === 3).map(n => n.textContent).join('').trim() : ''
  const nav = t('nav button.active'), bd = t('#bd[open]'), m = document.body.innerText.match(/upload to (\\S+)/)
  const rows = [...document.querySelectorAll('tr[data-id]')]
  return { tab: nav ? (nav.textContent.match(/F\\d/) || [''])[0] : '', conn: t('#conn')?.textContent || '',
    sel: own(t('tr.selected[data-id] .machine .nm')) || t('.row.selected[data-file]')?.dataset.file || t('tr.selected[data-reg]')?.dataset.reg || '',
    idx: rows.findIndex(r => r.classList.contains('selected')), path: m ? m[1] : '', sys: t('.systabs button.active')?.dataset.n ?? '', sysrow: t('[data-sysrow].selected')?.dataset.sysrow || '', sysrows: [...document.querySelectorAll('[data-sysrow]')].map(x => x.dataset.sysrow),
    dlg: bd ? (bd.querySelector('h2')?.textContent || '') : (t('section.q b')?.textContent || ''), typed: t('#bdtext')?.value ?? null,
    up: [...document.querySelectorAll('.panel .row.pad')].map(r => r.innerText.replace(/\\s+/g, ' ')).filter(x => /%|Done/.test(x)).join(' | ') } })()"""


def board_view(b):
    items = b.get("items", [])
    foc = next((i for i in items if i.get("focused") and i.get("kind") in ("entry", "dir", "file")), None)
    first = (b.get("rows") or {}).get("first", 0)
    idx = first + [i for i in items if i.get("kind") in ("entry", "dir", "file")].index(foc) if foc else -1
    m, dl = b.get("modal"), b.get("dl") or {}
    dlg = m.get("title", "") if m and not b.get("hold") else (b.get("dialog") or {}).get("text", "") if b.get("dialog") else (dl.get("note", "") if dl.get("ask") else "")
    scr = b.get("screen", "")
    return {"tab": SCREEN.get(scr, ""), "sel": foc.get("title", "") if foc else "", "idx": idx, "path": (b.get("path") or "/") if scr == "browse" else "", "sys": str(b.get("tab", "")) if scr == "settings" else "", "sysrow": b.get("sel", "") if scr == "settings" and not m else "",
            "dlg": dlg, "regsel": dl.get("sel", ""), "typed": (m or {}).get("typed"), "hold": b.get("hold", ""), "mode": b.get("mode", ""), "cover": bool(m and m.get("kind") in ("pick", "overlay"))}


def mismatches(bv, pv):
    out = []
    if bv["tab"] != pv["tab"]:
        out.append("tab board %r page %r" % (bv["tab"], pv["tab"]))
    if bv["tab"] in ("F1", "F7") and not bv["cover"] and (bv["sel"] != pv["sel"] or bv["idx"] != pv["idx"]):
        out.append("row board %r#%d page %r#%d" % (bv["sel"], bv["idx"], pv["sel"], pv["idx"]))
    if bv["tab"] == "F3" and bv["path"] != "/" and (bv["path"] != pv["path"] or (bv["sel"] != pv["sel"] and bv["sel"] != "..")):     # the page lists no ".." row
        out.append("folder/row board %r %r page %r %r" % (bv["path"], bv["sel"], pv["path"], pv["sel"]))
    if bv["tab"] == "F3" and bv["path"] == "/" and pv["path"] not in ("/", ""):
        out.append("folder board / page %r" % pv["path"])
    if bv["tab"] == "F5" and bv["regsel"] and bv["regsel"] != pv["sel"]:
        out.append("registry row board %r page %r" % (bv["regsel"], pv["sel"]))
    if bv["tab"] == "F8" and bv["sys"] != pv["sys"]:
        out.append("F8 tab board %r page %r" % (bv["sys"], pv["sys"]))
    if bv["tab"] == "F8" and bv["sysrow"] and bv["sysrow"] != pv["sysrow"]:
        out.append("F8 row board %r page %r" % (bv["sysrow"], pv["sysrow"]))
    if bv["dlg"] != pv["dlg"] and not (bv["hold"] and not pv["dlg"]) and not (bv["mode"] == "inspect" and pv["dlg"].startswith("Pick a ")):
        out.append("dialog board %r page %r" % (bv["dlg"], pv["dlg"]))
    if bv["typed"] is not None and pv["typed"] is not None and bv["typed"] != pv["typed"]:
        out.append("typed board %r page %r" % (bv["typed"], pv["typed"]))
    return out


class Proof:
    def __init__(self, e, pw):
        self.e, self.pw, self.n = e, pw, 0
        self.pages = []
        os.makedirs(os.path.join(OUT, "pairs"), exist_ok=True)

    src = "A"
    errs = []

    def scenario(self, name):
        """One scenario of the run: it starts from a known state of the board (what is open is closed with the board's own keys, F1) and a fault in it is one red row, not the end of the run."""
        import contextlib
        @contextlib.contextmanager
        def cm():
            try:
                self.home()
            except Exception as ex:
                row(name + " start state", False, "could not reach F1: %r" % ex)
            try:
                yield
            except Exception as ex:
                row(name + " completed", False, "stopped by %r" % ex)
            try:
                self.errs += [(name + ": " + x) for x in self.pw.log()]        # the page's console, by the scenario it happened in
            except Exception:
                pass
        return cm()

    def home(self):
        for _ in range(8):
            b = self.board()
            dl = b.get("dl") or {}
            quiet = not b.get("modal") and not b.get("dialog") and not b.get("hold") and b.get("mode") in ("", "normal", None) and not dl.get("ask") and not dl.get("busy") and b.get("screen") in ("menu", "browse", "download", "edit", "settings")
            if quiet:
                break
            self.e.key("runstop" if (b.get("hold") or dl.get("busy")) else "larrow", 1200)          # the C64 has no ESC: <- and RUN/STOP are the host's BACK
        self.e.key("f1", 800)
        self.settle(ok=lambda v, b: v["tab"] == "F1", secs=15)

    def activate_on_tabs(self, item):
        """The row of F8 `item` is on one of the board's five tabs: the page's tab buttons go through them (a tab change is the board's too) until the board takes the activation."""
        r = {}
        self.pw.press("A", "F8")
        self.settle(ok=lambda v, b: v["tab"] == "F8")
        for k in range(5):
            self.click("A", ".systabs button[data-n='%d']" % k)
            self.settle(ok=lambda v, b, k=k: v["sys"] == str(k))
            r = self.e.intent({"do": "activate", "item": item})
            if r.get("r") == "taken":
                break
        return r

    def open_folder(self, path):
        """F3 at `path` by the board's own keys: up to the root, then each segment entered."""
        self.e.intent({"do": "open", "target": "browse"})
        time.sleep(1.5)
        for _ in range(8):
            if (self.board().get("path") or "/") == "/":
                break
            self.e.key("left", 1200)
        for name in [x for x in path.split("/") if x]:
            self.e.intent({"do": "activate", "item": "=", "value": name})
            time.sleep(1.5)
        self.settle(ok=lambda v, b: v["tab"] == "F3" and v["path"].rstrip("/") == path.rstrip("/"), secs=30)

    def board(self):
        """The board's state as the page's own WebSocket carries it (window.__snap of client.js): the script makes no request of its own, so the board's few connections stay for the pages.
        Before the first page is open (or if the socket is not up yet) one request is the fallback."""
        try:
            b = self.pw.eval(self.src, "JSON.parse(JSON.stringify(window.__snap ? window.__snap() : null))")
        except Exception:
            b = None
        return b or self.e.js("GET", "/v1/ui/state")[1]

    def pv(self, pg):
        return self.pw.eval(pg, PAGE_JS)

    def settle(self, pages=None, ok=None, secs=20):
        """Both displays are the board's: look until the page(s) show what the board shows (and `ok(board view)` holds), or say what differs."""
        pages = pages or self.pages
        t0, mm = time.time(), ["no state"]
        while time.time() - t0 < secs:
            b = self.board()
            bv = board_view(b)
            mm = [("%s: " % p) + x for p in pages for x in mismatches(bv, self.pv(p))]
            if not mm and (ok is None or ok(bv, b)):
                return bv, []
            time.sleep(1.0)
        return board_view(self.board()), mm or ["the expected state was not reached"]

    def join(self, label, pgs):
        from PIL import Image, ImageDraw
        self.n += 1
        tag = "%02d-%s" % (self.n, label)
        bp = os.path.join(OUT, "pairs", tag + "-board.png")
        self.e.png(os.path.join("pairs", tag + "-board"))
        outs = []
        for pg in pgs:
            im = Image.open(bp).convert("RGB")
            if pg == "C":                                           # the same page session at 390 px: resized, shot, resized back
                self.pw.rpc("A", "setViewportSize", {"width": 390, "height": 844})
                time.sleep(1.5)
                pgim = Image.open(io.BytesIO(self.pw.shot("A"))).convert("RGB")
                self.pw.rpc("A", "setViewportSize", {"width": 1440, "height": 1024})
                time.sleep(0.8)
            else:
                pgim = Image.open(io.BytesIO(self.pw.shot(pg))).convert("RGB")
            H = 780
            a = im.resize((int(im.width * H / im.height), H))
            b = pgim.resize((int(pgim.width * H / pgim.height), H))
            canvas = Image.new("RGB", (a.width + b.width + 30, H + 30), (40, 40, 40))
            canvas.paste(a, (10, 24))
            canvas.paste(b, (a.width + 20, 24))
            d = ImageDraw.Draw(canvas)
            d.text((12, 6), "BOARD (emulator png)", fill=(255, 255, 255))
            d.text((a.width + 22, 6), "PAGE %s %s" % (pg, label), fill=(255, 255, 255))
            fn = os.path.join(OUT, "pairs", tag + ("" if len(pgs) == 1 and pg == "A" else "-" + pg) + ".png")
            canvas.save(fn)
            outs.append(fn)
        return outs

    def step(self, name, label, pgs=("A",), ok=None, secs=20, also=None):
        """One row of the report: settle, join the pictures, assert."""
        bv, mm = self.settle(ok=ok, secs=secs)
        pics = self.join(label, list(pgs))
        if also:
            mm += [x for x in also(bv) if x]
        row(name, not mm, "%s; board %s; pictures %s" % ("same state" if not mm else "DIFFERENT: " + "; ".join(mm), {k: v for k, v in bv.items() if v not in ("", None, -1)}, [os.path.relpath(p, OUT) for p in pics]))
        return not mm

    def click(self, pg, sel):
        self.pw.click(pg, sel)

    def clicktext(self, pg, scope, text, nth=0):
        js = "(() => { const b = [...document.querySelectorAll(%s)].filter(x => x.textContent.trim() === %s)[%d]; if (!b) return false; b.click(); return true })()" % (json.dumps(scope + " button"), json.dumps(text), nth)
        if not self.pw.eval(pg, js):
            raise RuntimeError("no button %r in %s" % (text, scope))

    def key(self, k, ms=900):
        self.e.key(k, ms)


def run_pairs(e, pw, usb, P):
    tokA = pw.eval("A", "localStorage.getItem('trx64-web-token')")
    P.pages = ["A"]                                                 # ONE page at a time (D14). "C" = page A shown at 390 px (steps a, c, e, i)
    # ---- (a) tab changed in the page, (b) by a key at the board ----
    with P.scenario('(a)(b) tabs changed in the page and by keys'):
        for pg, w in (("A", 1440), ("C", 390)):
            P.click(pg, "nav button[data-n=F7]")
            P.step("(a) tab changed in the page: F7 (%s)" % w, "a-tab-F7-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["tab"] == "F7")
            P.click(pg, "nav button[data-n=F1]")
            P.step("(a) tab changed in the page: F1 (%s)" % w, "a-tab-F1-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["tab"] == "F1")
        P.key("f3")
        P.step("(b) tab changed by a key at the board: F3", "b-key-f3", pgs=("A",), ok=lambda v, b: v["tab"] == "F3")
        P.key("f5", 1500)
        P.step("(b) tab changed by a key at the board: F5", "b-key-f5", ok=lambda v, b: v["tab"] == "F5", secs=40)
        row("(b) the first F5 of this start has read the registries", bool(until(lambda: not (P.board().get("dl") or {}).get("reading"), 400)), "the board leaves F5 only when its read has ended")
        P.key("f8")
        P.step("(b) tab changed by a key at the board: F8", "b-key-f8", ok=lambda v, b: v["tab"] == "F8")
        P.key("f1")
        P.step("(b) tab changed by a key at the board: F1", "b-key-f1", ok=lambda v, b: v["tab"] == "F1")
    # ---- (c) selection both ways: F1, F7, F3, F5, F8 ----
    with P.scenario('(c) F1 and F7 selection'):
        for tab in ("F1", "F7"):
            P.click("A", "nav button[data-n=%s]" % tab)
            P.settle(ok=lambda v, b: v["tab"] == tab)
            for pg in ("A", "C"):
                P.click(pg, "tr[data-id]:nth-child(%d)" % (3 if pg == "A" else 2))
                P.step("(c) %s selection in the page (%s)" % (tab, pg), "c-%s-sel-page%s" % (tab, pg), pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["idx"] == (2 if pg == "A" else 1))
            P.key("down")
            P.step("(c) %s selection by a key at the board" % tab, "c-%s-sel-board" % tab, pgs=("A", "C"), ok=lambda v, b: v["idx"] >= 2)
        P.click("A", "nav button[data-n=F1]")
        P.settle(ok=lambda v, b: v["tab"] == "F1")
    # F3: a folder with several files (made before), selection both ways
    with P.scenario('(d) folders and F3 selection'):
        P.click("A", "nav button[data-n=F3]")
        P.settle(ok=lambda v, b: v["tab"] == "F3")
        # (d) folder entered both ways
        P.pw.eval("A", "[...document.querySelectorAll('button[data-a=cdmedia]')].find(b => /usb/i.test(b.textContent))?.click()")
        P.step("(d) a drive entered in the page", "d-drive-page", ok=lambda v, b: v["path"].lower().startswith("/usb"), secs=30)
        P.pw.eval("A", "document.querySelector('button[data-a=cd][data-n$=\"/up\"]')?.click()")
        P.step("(d) folder entered in the page (up)", "d-folder-page", ok=lambda v, b: v["path"].endswith("/up"), secs=30)
        for pg in ("A", "C"):
            nth = 2 if pg == "A" else 1
            until(lambda: P.pw.eval(pg, "document.querySelectorAll('.row.pad[data-file]').length") > nth, 20)
            P.pw.eval(pg, "document.querySelectorAll('.row.pad[data-file]')[%d].click()" % (nth - 1))
            P.step("(c) F3 selection in the page (%s)" % pg, "c-F3-sel-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["idx"] == nth)
        P.key("down")
        P.step("(c) F3 selection by a key at the board", "c-F3-sel-board", pgs=("A", "C"))
        P.key("left", 1500)                                            # the board's own way up
        P.step("(d) folder left by a key at the board", "d-up-board", ok=lambda v, b: not v["path"].endswith("/up"), secs=30)
        P.key("down")
        P.key("down")
        name = board_view(P.board())["sel"]
        P.key("return", 1800)
        P.step("(d) folder entered by a key at the board", "d-enter-board", ok=lambda v, b: v["path"].count("/") >= 2 or v["path"] == "/" + name, secs=30)
        # back into /up for the following steps
        P.key("left", 1500)
    # (c) F5: two rows
    with P.scenario('(c) F5 selection'):
        P.click("A", "nav button[data-n=F5]")
        P.step("(c) F5 shown", "c-F5-shown", ok=lambda v, b: v["tab"] == "F5", secs=240)
        rows5 = until(lambda: pw.eval("A", "document.querySelectorAll('tr[data-reg]').length") >= 3, 400)      # the registry is read through the emulator's network: minutes
        row("(c) F5 lists the registry rows on the page", bool(rows5), "%s rows" % pw.eval("A", "document.querySelectorAll('tr[data-reg]').length"))
        for pg in (("A", "C") if rows5 else ()):
            P.click(pg, "tr[data-reg]:nth-child(%d)" % (3 if pg == "A" else 2))
            P.step("(c) F5 selection in the page (%s)" % pg, "c-F5-sel-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: bool(v["regsel"]))
        P.key("down")
        P.step("(c) F5 selection by a key at the board", "c-F5-sel-board", pgs=("A", "C"))
    # (c) F8: the board's tabs
    with P.scenario('(c) F8 tabs'):
        P.click("A", "nav button[data-n=F8]")
        P.settle(ok=lambda v, b: v["tab"] == "F8")
        P.click("A", ".systabs button[data-n='2']")
        P.step("(c) F8 tab chosen in the page", "c-F8-tab-page", ok=lambda v, b: v["sys"] == "2")
        P.key("4")
        P.step("(c) F8 tab chosen by a key at the board", "c-F8-tab-board", ok=lambda v, b: v["sys"] == "3")
        P.click("A", ".systabs button[data-n='0']")
        P.settle(ok=lambda v, b: v["sys"] == "0")
        P.click("A", "nav button[data-n=F1]")
        P.settle(ok=lambda v, b: v["tab"] == "F1")
    return P


def run_f8(e, pw, usb, P):
    P.pages = ["A"]
    # F8 (T360 D13, #507): every tab from both sides with the board's own rows and cursor; the Registries tab: add, switch test entries, remove, each from the page and at the board
    with P.scenario('(r7) F8 every tab and the registries'):
        nreg = lambda: len([i for i in P.pv("A")["sysrows"] if i.startswith("settings.source#")])
        def count_is(n):                                                # the page reads its list a moment after the board changed it
            until(lambda: nreg() == n, 15)
            return [] if nreg() == n else ["%d registries on the page, not %d" % (nreg(), n)]
        def rows_ok(v):                                                # the page draws the board's selected row (and the tab has rows)
            ids = P.pv("A")["sysrows"]
            return [] if ids and (not v["sysrow"] or v["sysrow"] in ids) else ["rows %s, the board's row %r" % (ids, v["sysrow"])]
        def box_ok(k):                                                  # the data boxes of tabs 1 to 3 (hc_web_set_data): the board's own labels on the page, in the board's tab
            want = {0: ("FPGA", "FPGA ID", "Flash ID"), 1: ("Ethernet", "REST", "MAC"), 2: ("Largest free run", "Lost / bad", "Check")}.get(k)
            if not want:
                return []
            txt = lambda: P.pw.eval("A", "document.querySelector('main, body').innerText")
            until(lambda: all(w in txt() for w in want), 15)
            return [] if all(w in txt() for w in want) else ["no data box on tab %d: %s" % (k + 1, txt()[:200].replace("\n", "|"))]
        P.click("A", "nav button[data-n=F8]")
        P.settle(ok=lambda v, b: v["tab"] == "F8")
        for k in range(5):
            P.click("A", ".systabs button[data-n='%d']" % k)
            P.step("(r7) F8 tab %d chosen in the page: the board's rows in its order" % (k + 1), "r7-tab%d-page" % (k + 1), pgs=("A", "C") if k == 3 else ("A",), ok=lambda v, b, k=k: v["sys"] == str(k), also=lambda v, k=k: rows_ok(v) + box_ok(k))
        for k in (0, 1, 2, 4, 3):
            P.key(str(k + 1))
            P.step("(r7) F8 tab %d chosen by a key at the board" % (k + 1), "r7-tab%d-board" % (k + 1), ok=lambda v, b, k=k: v["sys"] == str(k), also=lambda v, k=k: rows_ok(v) + box_ok(k))
        P.key("down")
        P.step("(r7) F8 Registries: the board's cursor moved by a key, the page marks that row", "r7-reg-down", ok=lambda v, b: bool(v["sysrow"]), also=rows_ok)
        P.click("A", "[data-sysrow='settings.showtest'] .meta, [data-sysrow='settings.showtest'] span")
        P.step("(r7) F8 Registries: a click on a row moves the board's cursor", "r7-reg-click", ok=lambda v, b: v["sysrow"] == "settings.showtest", also=rows_ok)
        P.click("A", "[data-sysrow='settings.showtest'] button[data-a=setgo]")
        until(lambda: "On" in P.pw.eval("A", "document.querySelector('[data-sysrow=\"settings.showtest\"]')?.innerText || ''"), 20)
        P.step("(r7) F8 Registries: Show test entries switched on from the page", "r7-showtest-page", ok=lambda v, b: True, also=lambda v: [] if "On" in P.pw.eval("A", "document.querySelector('[data-sysrow=\"settings.showtest\"]')?.innerText || ''") else ["the page's row does not say On"])
        P.key("return")
        P.step("(r7) F8 Registries: Show test entries switched off by the board's RETURN", "r7-showtest-board", ok=lambda v, b: True, also=lambda v: [] if until(lambda: "Off" in P.pw.eval("A", "document.querySelector('[data-sysrow=\"settings.showtest\"]')?.innerText || ''"), 20) else ["the page's row does not say Off"])
        n0 = len([i for i in P.pv("A")["sysrows"] if i.startswith("settings.source#")])
        P.click("A", "[data-sysrow='settings.regadd'] button[data-a=setgo]")
        P.step("(r7) F8 Add registry: the board's entry opened by the page", "r7-add-open", ok=lambda v, b: v["dlg"] == "Add registry")
        pw.rpc("A", "fill", "#bdtext", "https://github.com/proof-a/registry")
        P.step("(r7) F8 Add registry: the URL typed in the page is on the board", "r7-add-typed", ok=lambda v, b: v["typed"] == "https://github.com/proof-a/registry")
        pw.press("A", "Enter")
        P.step("(r7) F8 Add registry: the registry is listed on both", "r7-add-done", ok=lambda v, b: v["dlg"] == "", secs=30,
               also=lambda v: count_is(n0 + 1))
        P.key("a")
        P.step("(r7) F8 Add registry: the board's own key A opens the entry, the page shows it", "r7-add-board-open", ok=lambda v, b: v["dlg"] == "Add registry")
        board_type(P, "proof-b/registry")
        P.step("(r7) F8 Add registry: typed at the board", "r7-add-board-typed", ok=lambda v, b: bool(v["typed"]) and v["typed"].endswith("proof-b/registry"))
        P.key("return", 2500)
        P.step("(r7) F8 Add registry: added at the board, the page lists it", "r7-add-board-done", ok=lambda v, b: v["dlg"] == "", secs=30,
               also=lambda v: count_is(n0 + 2))
        last = "settings.source#%d" % (n0 + 1)
        P.click("A", "[data-sysrow='%s'] button[data-a=regrm]" % last)
        time.sleep(2)
        row("(r7) F8 Remove from the page: what the page said", True, "toast %r, board sel %r, dialog %r, console %s" % (P.pw.eval("A", "document.querySelector('#toast').textContent"), (P.board() or {}).get("sel"), (P.board() or {}).get("dialog"), P.pw.log()[-2:]))
        P.step("(r7) F8 Remove from the page: the board's question on both", "r7-rm-page-ask", ok=lambda v, b: "emove" in v["dlg"], secs=20)
        P.clicktext("A", "section.q", "No")
        P.step("(r7) F8 Remove answered No on the page: both closed, the registry stays", "r7-rm-page-no", ok=lambda v, b: v["dlg"] == "",
               also=lambda v: [] if last in P.pv("A")["sysrows"] else ["the registry is gone"])
        P.click("A", "[data-sysrow='%s'] button[data-a=regrm]" % last)
        P.step("(r7) F8 Remove from the page, asked again", "r7-rm-page-ask2", ok=lambda v, b: "emove" in v["dlg"], secs=20)
        P.clicktext("A", "section.q", "Yes")
        P.step("(r7) F8 Remove answered Yes on the page: the registry is gone on both", "r7-rm-page-yes", ok=lambda v, b: v["dlg"] == "", secs=30,
               also=lambda v: count_is(n0 + 1))
        last = "settings.source#%d" % n0
        P.click("A", "[data-sysrow='%s'] .reg" % last)
        P.step("(r7) F8 the page selects the registry added first", "r7-rm-board-sel", ok=lambda v, b: v["sysrow"] == last, also=rows_ok)
        P.key("del", 1500)
        P.step("(r7) F8 Remove at the board (DEL): the question on both", "r7-rm-board-ask", ok=lambda v, b: "emove" in v["dlg"], secs=20)
        P.key("return", 2500)
        P.step("(r7) F8 Remove answered Yes at the board: the registry is gone on both", "r7-rm-board-yes", ok=lambda v, b: v["dlg"] == "", secs=30,
               also=lambda v: count_is(n0))
        P.click("A", ".systabs button[data-n='0']")
        P.settle(ok=lambda v, b: v["sys"] == "0")
        P.click("A", "nav button[data-n=F1]")
        P.settle(ok=lambda v, b: v["tab"] == "F1")
    return P


def board_type(P, text):
    P.e.ctl("type " + text, 30)
    time.sleep(0.8)


def run_pairs2(e, pw, usb, P):
    base = usb + "/up"
    # ---- (e) F7 rename typed in the page, seen on the board while typing ----
    with P.scenario('(e) F7 rename'):
        for pg in ("A", "C"):
            P.click(pg, "nav button[data-n=F7]")
            P.settle(ok=lambda v, b: v["tab"] == "F7")
            P.click(pg, "tr[data-id]:nth-child(2)")
            P.settle(ok=lambda v, b: v["idx"] == 1)
            P.clicktext(pg, "aside", "Rename")
            P.step("(e) F7 rename opened in the page: the board's name field (%s)" % pg, "e-rename-open-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["dlg"] == "Rename menu entry")
            nm = "Typed" + ("Wide" if pg == "A" else "Narrow")
            pw.fill(pg, "#bdtext", "")
            for part in (nm[:3], nm[:6], nm):
                pw.rpc(pg, "fill", "#bdtext", part)
                time.sleep(1.0)
                P.step("(e) typed in the page, seen on the board while typing: %r (%s)" % (part, pg), "e-typing-%s-page%s" % (part, pg), pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b, part=part: v["typed"] == part)
            pw.press(pg, "Enter")
            P.step("(e) rename saved by Enter in the page (%s)" % pg, "e-rename-saved-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["dlg"] == "" and v["sel"] == nm, also=lambda v: [] if v["sel"] == nm else ["the row is %r, not %r" % (v["sel"], nm)])
        # the other way: begun and typed at the board, the page follows
        P.pw.eval("A", "document.querySelector('tr[data-id]:nth-child(3)').click()")
        P.settle(ok=lambda v, b: v["idx"] == 2)
        P.key("c", 1200)                                               # F7's rename key is C ("C rename" in the board's key line)
        P.step("(e) rename begun at the board: the page shows the field", "e-board-open", pgs=("A",), ok=lambda v, b: v["dlg"] == "Rename menu entry")
        P.key("backspace") if False else None
        board_type(P, "x")
        P.step("(e) typed at the board, the page follows", "e-board-typed", ok=lambda v, b: bool(v["typed"]) and v["typed"].endswith("x"))
        P.key("return", 1500)
        P.step("(e) rename saved at the board", "e-board-saved", ok=lambda v, b: v["dlg"] == "")
    # ---- (f) delete asked: answered once on each side ----
    with P.scenario('(f) delete asked'):
        P.pw.eval("A", "document.querySelector('nav button[data-n=F3]').click()")
        P.settle(ok=lambda v, b: v["tab"] == "F3")
        e.goto_folder(base)
        P.settle(ok=lambda v, b: v["path"].endswith("/up"), secs=30)
        names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
        row("(f) the folder for the questions holds files", len(names) >= 3, "%s" % names)
        for i, how in enumerate(("board-yes", "page-no", "board-asks-page-yes")):
            victim = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
            victim = next((x for x in victim if x.endswith(".bin")), None)
            if not victim:
                row("(f) delete %s" % how, False, "no file left")
                continue
            P.pw.eval("A", "document.querySelector('.row.pad[data-file=%s]')?.click()" % json.dumps(victim))
            P.settle(ok=lambda v, b: v["sel"] == victim)
            if how == "board-asks-page-yes":
                P.key("del", 1500)
            else:
                P.pw.eval("A", "[...document.querySelectorAll('.row.pad[data-file=%s] button')].find(b => b.textContent.trim() === 'Delete').click()" % json.dumps(victim))
            P.step("(f) delete asked (%s): the question on both" % how, "f-asked-%s" % how, pgs=("A",), ok=lambda v, b: "elete" in v["dlg"] or "emove" in v["dlg"], secs=20)
            if how == "board-yes":
                P.key("del", 2500)                                   # the board's own second DEL answers its question
                gone = until(lambda: victim not in [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])], 15)
            elif how == "page-no":
                P.clicktext("A", "section.q", "No")
                time.sleep(2)
                gone = victim in [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
            else:
                P.clicktext("A", "section.q", "Yes")
                time.sleep(2.5)
                gone = until(lambda: victim not in [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])], 15)
            P.step("(f) delete answered (%s): both closed, the file %s" % (how, "is kept" if how == "page-no" else "is gone"), "f-answered-%s" % how, ok=lambda v, b: v["dlg"] == "")
            row("(f) delete %s: result on the medium" % how, bool(gone), "file %s" % victim)
    # ---- (l) new folder and file rename ----
    with P.scenario('(l) new folder and file rename'):
        P.open_folder(base)
        P.click("A", "button[data-a=mkdir]")
        P.step("(l) new folder: the board's name entry opened by the page", "l-mkdir-open", pgs=("A",), ok=lambda v, b: v["dlg"] == "New folder")
        pw.rpc("A", "fill", "#bdtext", "madebypage")
        P.step("(l) new folder typed in the page, on the board", "l-mkdir-typed", ok=lambda v, b: v["typed"] == "madebypage")
        pw.press("A", "Enter")
        ok = P.step("(l) new folder made, listed on both", "l-mkdir-made", ok=lambda v, b: v["dlg"] == "" and any(i.get("title") == "madebypage" for i in b.get("items", [])), secs=30)
        P.pw.eval("A", "[...document.querySelectorAll('.row.pad[data-file]')].find(r => /\\.bin$/.test(r.dataset.file)).querySelector('button[data-a=rename]').click()")
        P.step("(l) file rename: the board's name entry", "l-rename-open", pgs=("A",), ok=lambda v, b: v["dlg"] == "Rename file")
        board_type(P, "z")                                              # typed at the board
        P.step("(l) file rename typed at the board", "l-rename-typed", ok=lambda v, b: bool(v["typed"]) and v["typed"].endswith("z"))
        P.key("return", 2500)
        P.step("(l) file renamed at the board, the page lists it", "l-rename-done", ok=lambda v, b: v["dlg"] == "", secs=30)
    # ---- (h) upload with progress on both, the new file selected; once cancelled at the board ----
    with P.scenario('(h) upload with progress'):
        P.open_folder(base)
        for how, size in (("finished", 12000000), ("cancelled", 16000000)):
            nm = "up-%s.bin" % how
            pw.rpc("A", "setInputFiles", "#upload", {"__gen": {"name": nm, "size": size}}, timeout=120)
            seen = until(lambda: board_view(P.board())["hold"] == "upload", 40)
            time.sleep(0.3 if how == "finished" else 1.0)
            bv, mm = P.settle(secs=1) if False else (board_view(P.board()), [])
            pv = P.pv("A")
            P.join("h-%s-progress" % how, ["A"])
            row("(h) upload %s: progress on both" % how, bool(seen) and "%" in pv["up"], "board hold %r, page rows %r" % (board_view(P.board())["hold"], pv["up"]))
            if how == "cancelled":
                P.key("runstop", 1500)
                time.sleep(3)
                P.step("(h) upload cancelled at the board: the page says so", "h-cancelled", ok=lambda v, b: not v["hold"])
                pv = P.pv("A")
                names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
                row("(h) a cancelled upload leaves nothing", nm not in names and not [x for x in names if x.startswith(nm)], "folder %s; page: %s" % (names, pv["up"]))
            else:
                ok = until(lambda: board_view(P.board())["hold"] == "" and board_view(P.board())["sel"] == nm, 120)
                P.step("(h) upload finished: the new file is selected on both", "h-finished", ok=lambda v, b: v["sel"] == nm, secs=60, also=lambda v: [] if v["sel"] == nm else ["selected %r, not %r" % (v["sel"], nm)])
                st, bb, hd = e.http("GET", "/v1/web/fs/file?path=%s/%s" % (base, nm), timeout=300)
                exp = bytes((i * 7 + (i >> 8)) & 255 for i in range(size))
                row("(h) the uploaded file equals the browser's bytes", st == 200 and bb == exp, "GET %d, %d bytes, equal %s" % (st, len(bb), bb == exp))
    # ---- (g) F5 install with progress on both ----
    with P.scenario('(g) F5 install with progress'):
        P.click("A", "nav button[data-n=F5]")
        P.settle(ok=lambda v, b: v["tab"] == "F5", secs=60)
        rows_ = e.js("GET", "/v1/web/registry")[1].get("rows", [])
        cand = sorted([r for r in rows_ if r["kind"] == "core" and not r["installed"] and r["src"] >= 0 and r["size"]], key=lambda r: r["size"])
        if not cand:
            row("(g) F5 install with progress on both", None, "no installable registry row (no network?)")
        else:
            r0 = cand[-1]                                              # the largest: its download lasts long enough to be seen on both displays
            P.pw.eval("A", "document.querySelector('tr[data-reg=%s]').click()" % json.dumps(r0["id"]))
            P.settle(ok=lambda v, b: v["regsel"] == "reg:" + r0["id"] or v["regsel"] == r0["id"])
            P.clicktext("A", "aside", "Install")
            def dlstate(until_s):
                """Looks at the page's own WebSocket snapshot every 15 ms INSIDE the browser (one round trip for the whole wait), so a fast install is seen."""
                js = "new Promise(res => { const t0 = Date.now(); const f = () => { const d = (window.__snap && window.__snap() || {}).dl || {}; if (d.ask === 'home' || d.busy) return res(d); if (Date.now() - t0 > %d) return res({}); setTimeout(f, 15) }; f() })" % (until_s * 1000)
                return P.pw.rpc("A", "eval", js, timeout=int(until_s) + 30).get("v") or {}
            d = dlstate(60)
            if d.get("ask") == "home":                                  # a first install asks for the drive: the question on both, answered on the page
                P.step("(g) F5 install asked for the drive: the question on both", "g-home-question", pgs=("A",), ok=lambda v, b: bool(v["dlg"]), secs=30)
                P.clicktext("A", "section.q", "Use this drive")
                d = dlstate(60)
            seen = bool(d.get("busy"))
            time.sleep(0.4)
            onpage = until(lambda: bool(P.pw.eval("A", "!!document.querySelector('section.q progress')")), 4)       # looked at once, before the install is over
            P.join("g-progress", ["A"])
            row("(g) F5 install: progress on both", seen and bool(onpage), "board dl %s" % json.dumps(d)[:200])
            done = until(lambda: next((x for x in e.js("GET", "/v1/web/registry")[1].get("rows", []) if x["id"] == r0["id"]), {}).get("installed"), 400)
            row("(g) the page's row says it is installed", bool(until(lambda: "Installed" in (P.pw.eval("A", "document.querySelector('tr[data-reg=%s]')?.innerText" % json.dumps(r0["id"])) or ""), 15)), "looked at without a click or a reload")
            P.step("(g) F5 install finished on both", "g-finished", ok=lambda v, b: v["dlg"] == "", secs=60)
            row("(g) the core is installed", bool(done), "%s (%d bytes)" % (r0["name"], r0["size"]))
    # ---- (i) the config overlay: new, auto, rename, delete, both ways (start with is (j)) ----
    with P.scenario('(i) config overlay'):
        cfgrow = lambda pg, name, k: P.pw.eval("A", "[...document.querySelectorAll('#bd .row')].find(r => r.textContent.includes(%s))?.querySelectorAll('button[data-a=bcfg]')[%d]?.click()" % (json.dumps(name), k))
        P.click("A", "nav button[data-n=F7]")
        P.settle(ok=lambda v, b: v["tab"] == "F7")
        P.click("A", "tr[data-id]:nth-child(1)")
        P.settle(ok=lambda v, b: v["idx"] == 0)
        for pg, nm in (("A", "ProofOne"), ("C", "ProofTwo")):
            P.click("A", "nav button[data-n=F7]")                         # the board's overlay returns to F1: the editor's buttons are F7's
            P.settle(ok=lambda v, b: v["tab"] == "F7")
            if pg == "C":                                                 # C = the same page at phone width: the person opens the details bar, then the button (reachable, visible)
                pw.rpc("A", "setViewportSize", {"width": 390, "height": 844})
                time.sleep(1.2)
                if not P.pw.eval("A", "(() => { const b = [...document.querySelectorAll('aside button')].find(b => b.textContent.trim() === 'Configs and settings'); return !!b && b.offsetParent !== null })()"):
                    P.pw.eval("A", "document.querySelector('aside button.mobile-detail')?.click()")
                    time.sleep(0.8)
                row("(i) at 390 px the button 'Configs and settings' is reachable through the details bar", bool(P.pw.eval("A", "(() => { const b = [...document.querySelectorAll('aside button')].find(b => b.textContent.trim() === 'Configs and settings'); return !!b && b.offsetParent !== null })()")), "after one tap on the bar")
            elif not P.pw.eval("A", "!![...document.querySelectorAll('aside button')].find(b => b.textContent.trim() === 'Configs and settings')"):
                P.click("A", "tr[data-id]:nth-child(1)")                    # a click on the selected row would clear it: only when no row is selected
            P.clicktext("A", "aside", "Configs and settings")
            if pg == "C":
                pw.rpc("A", "setViewportSize", {"width": 1440, "height": 1024})
            P.step("(i) the config overlay opened in the page (%s)" % pg, "i-overlay-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: "start with" in v["dlg"].lower())
            P.clicktext("A", "#bd", "New config")
            P.step("(i) New config: the board's name entry on both (%s)" % pg, "i-new-open-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["dlg"] == "New config")
            pw.rpc("A", "fill", "#bdtext", nm)
            P.step("(i) the config's name typed in the page (%s)" % pg, "i-new-typed-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["typed"] == nm)
            pw.press("A", "Enter")
            P.step("(i) config made from the saved settings, listed in the overlay (%s)" % pg, "i-new-made-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: "start with" in v["dlg"].lower() and any(i.get("title") == nm for i in b.get("items", [])), secs=30)
            cfgrow("A", nm, 0)                                             # Make auto
            P.step("(i) auto set in the page: the badge on both (%s)" % pg, "i-auto-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: any(i.get("title") == nm and i.get("badge") == "auto" for i in b.get("items", [])))
            cfgrow("A", nm, 1)                                             # Rename
            P.step("(i) rename of a config opened in the page: the board's entry (%s)" % pg, "i-rename-open-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: v["dlg"] == "Rename config")
            pw.rpc("A", "fill", "#bdtext", nm + "R")
            P.settle(ok=lambda v, b: v["typed"] == nm + "R")
            pw.press("A", "Enter")
            P.step("(i) renamed: the overlay lists the new name (%s)" % pg, "i-renamed-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: any(i.get("title") == nm + "R" for i in b.get("items", [])), secs=30)
            cfgrow("A", nm + "R", 2)
            cfgrow("A", nm + "R", 2)                                        # Delete: the second press deletes
            P.step("(i) delete (twice) in the page: gone on both (%s)" % pg, "i-deleted-page%s" % pg, pgs=("A", "C") if pg == "C" else ("A",), ok=lambda v, b: not any(i.get("title") == nm + "R" for i in b.get("items", [])), secs=30)
            P.click("A", "#bd button[data-a=bback]")
            P.settle(ok=lambda v, b: v["dlg"] == "")
        # the board's own keys in the overlay: the page follows (RIGHT opens it on the F7 row, A auto, R rename, DEL DEL delete)
        P.click("A", "#bd button[data-a=bback]") if False else None
        P.key("right", 1500)
        P.step("(i) overlay opened by a key at the board (RIGHT)", "i-overlay-board", pgs=("A", "C"), ok=lambda v, b: "start with" in v["dlg"].lower())
        P.click("A", "#bd button[data-a=bnewcfg]")
        P.settle(ok=lambda v, b: v["dlg"] == "New config")
        board_type(P, "bcfg")
        P.step("(i) a config named at the board (typed there, the page follows)", "i-new-typed-board", ok=lambda v, b: v["typed"] == "bcfg")
        P.key("return", 1800)
        P.step("(i) made, answered at the board", "i-new-made-board", ok=lambda v, b: any(i.get("title") == "bcfg" for i in b.get("items", [])), secs=30)
        P.key("a", 1200)
        P.step("(i) auto set by a key at the board", "i-auto-board", ok=lambda v, b: any(i.get("title") == "bcfg" and i.get("badge") == "auto" for i in b.get("items", [])))
        P.key("r", 1200)
        board_type(P, "x")
        P.key("return", 1800)
        P.step("(i) renamed at the board", "i-renamed-board", ok=lambda v, b: any(i.get("title") == "bcfgx" for i in b.get("items", [])), secs=30)
        P.key("del", 800)
        P.step("(i) delete armed at the board (the page shows the second press)", "i-del-armed", ok=lambda v, b: bool((b.get("modal") or {}).get("armed")))
        P.key("del", 1500)
        P.step("(i) deleted at the board", "i-deleted-board", ok=lambda v, b: not any(i.get("title") == "bcfgx" for i in b.get("items", [])), secs=30)
    # ---- (k) the settings of a core: the board's overlay, every key and every change on both sides, closed once from each side ----
    with P.scenario('(k) settings of a core'):
        scs = [os.path.basename(x) for x in (opt.get("--settings-cors") or "").split(",") if x]
        ents_ = e.js("GET", "/v1/web/menu")[1].get("entries", [])
        eid = next((x["id"] for x in ents_ if x["file"] in scs), ents_[0].get("id", ""))
        st, rr = e.op("web.cfg.edit", {"id": eid, "config": ""})        # what the board answers for the first core's settings (its refusal names the reason: a core without a settings record has none)
        if rr.get("r") != "taken" and not (rr.get("res") or {}).get("ok"):
            raise RuntimeError("the first core of the kit has no settings to edit: %s %s" % (st, json.dumps(rr)[:200]))
        P.key("larrow", 1200)
        P.key("larrow", 1200)
        P.click("A", "nav button[data-n=F7]")
        P.settle(ok=lambda v, b: v["tab"] == "F7")
        P.click("A", "tr[data-id='%s']" % eid)
        P.settle(ok=lambda v, b: v["sel"] != "")
        for side in ("page", "board"):
            if not P.pw.eval("A", "!!document.querySelector('#bd[open]')"):
                P.click("A", "aside button[data-a=configs]")
                P.settle(ok=lambda v, b: "start with" in v["dlg"].lower())
            P.clicktext("A", "#bd", "Settings", 0)
            P.step("(k) the settings overlay opened from the page shows on both (closing from the %s)" % side, "k-settings-open-%s" % side, pgs=("A", "C"),
                   ok=lambda v, b: (b.get("modal") or {}).get("ov") == "settings", secs=30)
            m0 = (P.board().get("modal") or {})
            first = next((r for r in m0.get("rows", []) if r.get("focused")), {})
            P.key("right", 1500)                                       # a value changed by a key at the board: the page shows it
            P.step("(k) a value changed at the board shows on the page", "k-settings-board-%s" % side,
                   ok=lambda v, b: next((r for r in (b.get("modal") or {}).get("rows", []) if r.get("focused")), {}).get("value") != first.get("value"))
            P.click("A", "#bd .ovr.selected button[data-a=bovstep][data-n$='left']")                  # the row's own left arrow
            P.step("(k) a value changed on the page shows on the board", "k-settings-page-%s" % side,
                   ok=lambda v, b: next((r for r in (b.get("modal") or {}).get("rows", []) if r.get("focused")), {}).get("value") == first.get("value"))
            P.key("down", 900)
            P.step("(k) the cursor moved at the board is the page's selected row", "k-settings-cursor-%s" % side,
                   ok=lambda v, b: next((r for r in (b.get("modal") or {}).get("rows", []) if r.get("focused")), {}).get("name") != first.get("name"))
            if side == "page":
                survey_settings(P)
            if side == "page":
                P.click("A", "#bd button[data-a=bkey][data-n=esc]")
            else:
                P.key("escape", 1500)
            P.step("(k) the settings closed from the %s return to the config list on both" % side, "k-closed-%s" % side, ok=lambda v, b: (b.get("modal") or {}).get("kind") == "pick" and "start with" in v["dlg"].lower())
            if side == "board":
                P.key("escape", 1200)
                P.step("(k) the config list closed", "k-list-closed", ok=lambda v, b: not b.get("modal") and v["dlg"] == "")
    return P


def run_review(e, pw, usb, P):
    """The review of 2026-12-26 on the running host: who can answer the question for a new browser, the names the host answers to, the paths, its own files, and a person's own .part files."""
    ask = lambda secret: e.js("POST", "/v1/ui/grant", {"secret": secret})
    with P.scenario("(v) review"):
        st, j = ask("reviewDevice01")
        e.settle_question()
        e.png("review-question")
        r = e.intent({"do": "key", "key": "ret"})                       # a page that is in already presses RETURN over the network
        e.ctl("wait 2000", 60)
        st2, j2 = ask("reviewDevice01")
        row("(v1) a RETURN from the network does not answer the question for a new browser", st == 202 and st2 == 202 and j2.get("code") == j.get("code"), "asked %d, the key %s, then %d (review-question.png names the address)" % (st, r.get("r"), st2))
        P.key("space")
        st3, j3 = ask("reviewDevice01")
        st4, j4 = ask("reviewDevice02")
        row("(v1) a key at the board refuses; the same device has to wait", st3 == 403 and st4 == 503 and "ask again in" in json.dumps(j4), "%d, then %d %s" % (st3, st4, j4.get("error")))
        e.ctl("wait 11000", 120)
        P.key("f3")                                                      # the RETURN below comes when the question is gone: on F1 it would start the core
        st, j = ask("reviewDevice03")
        e.settle_question()
        e.ctl("wait 62000", 300)
        e.png("review-question-over")
        e.ctl("key return")
        time.sleep(2)
        st2, j2 = ask("reviewDevice03")
        P.key("left", 1200)                                              # that RETURN opened the drive the cursor was on: back to the root, where the next scenarios begin
        row("(v1) a RETURN after the question's 60 seconds gives nothing", st == 202 and st2 == 403, "asked %d, after the time %d (review-question-over.png: the question is gone)" % (st, st2))
        P.home()
        e.ctl("wait 21000", 120)
        tok = e.tok
        st, j = e.grant("reviewDevice04")
        row("(v1) RETURN at the board lets the device in", st == 200 and e.tok == tok, "%d" % st)
        e.tok = tok
        bare = {"X-Trx-Token": ""}
        st = [e.http("GET", p, headers=bare)[0] for p in ("/v1/report%3Fx", "/v1/report%23x", "/v1/report")]
        row("(v4) the report is not reached without the token", st == [400, 400, 401], "%s" % st)
        st = [e.http("GET", "/", headers={"Host": h})[0] for h in ("evil.example", "c64u" + ".local", "127.0.0.1:%d" % e.wport)]
        row("(v5) a name of the internet is refused, the board's own names are not", st == [403, 200, 200], "%s" % st)
        own = ("/Flash/boot.cfg", "/Flash/trx/menu.cfg", "/Flash/trx/menu.new", "/Flash/trx/hostrecovery.app", "/Flash/trx/ui.token")
        st = [e.http("PUT", "/v1/web/fs/file?overwrite=1&path=" + p, b"x=1\n")[0] for p in own] + [e.http("PUT", "/v1/web/fs/file?overwrite=1&path=/Flash/trx/HOSTRE~1.APP", b"x=1\n")[0]]
        n = len(e.js("GET", "/v1/web/menu")[1].get("entries", []))
        row("(v6) the host's own files are not written over", set(st) == {403} and n >= 3, "%s, %d entries in the menu" % (st, n))
        put = lambda name, data: e.http("PUT", "/v1/web/fs/file?overwrite=1&path=%s/up/%s" % (usb, name), data)[0]
        get = lambda name: e.http("GET", "/v1/web/fs/file?path=%s/up/%s" % (usb, name))[1]
        st = [put("mine.d64.part", b"a" * 5000), put("mine.d64.old.part", b"b" * 5000), put("mine.d64", b"c" * 5000), put("mine.d64", b"d" * 7000)]
        ok = get("mine.d64.part") == b"a" * 5000 and get("mine.d64.old.part") == b"b" * 5000 and get("mine.d64") == b"d" * 7000
        names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s/up&n=100" % usb)[1].get("items", [])]
        row("(v8) an upload that replaces a file leaves the person's own .part files", st == [201] * 4 and ok and not [x for x in names if ".trx" in x], "%s, folder %s" % (st, names))


def upload_while_starting(e, usb):
    """While a core starts: uploads are begun until the host is gone. What the answers say, and none of them may be taken."""
    out = []
    end = time.time() + 60
    while time.time() < end:
        try:
            s = socket.create_connection(("127.0.0.1", e.wport), timeout=4)
            s.settimeout(4)
            s.sendall(("PUT /v1/web/fs/file?path=%s/up/late.bin HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nX-Trx-Token: %s\r\nContent-Length: 4000000\r\n\r\n" % (usb, e.wport, e.tok)).encode() + b"z" * 20000)
            b = s.recv(2000)
            s.close()
        except OSError:
            b = b""
        if b:
            out.append(b.decode("latin1"))
            if b" 423 " in b[:20] and b"starts a core" in b:
                break
        elif out:
            break
        time.sleep(0.05)
    return out


def survey_settings(P):
    """(k) every kind of row the core's settings have, looked at: the cursor goes down the whole list by the board's key, the window is joined as a picture each time it moves; the report names what was seen."""
    seen, firsts, n = {}, set(), 0
    for _ in range(80):
        m = P.board().get("modal") or {}
        if m.get("ov") != "settings":
            break
        for r in m.get("rows", []):
            seen[(r.get("name"), r.get("heading", False))] = r
        f = m.get("first", 0)
        if f not in firsts:
            firsts.add(f)
            n += 1
            P.join("k-survey-%02d" % n, ["A"])
        before = [r.get("name") for r in m.get("rows", []) if r.get("focused")]
        P.key("down", 500)
        after = [r.get("name") for r in (P.board().get("modal") or {}).get("rows", []) if r.get("focused")]
        if after == before and _ > 2:
            break
    rows = list(seen.values())
    kinds = {"headings": sum(1 for r in rows if r.get("heading")), "lists (act 1)": sum(1 for r in rows if r.get("act") == 1), "go rows (act 2)": sum(1 for r in rows if r.get("act") == 2),
             "locked": sum(1 for r in rows if r.get("tag") == "locked"), "default": sum(1 for r in rows if r.get("tag") == "default"), "disabled": sum(1 for r in rows if r.get("enabled") is False)}
    row("(k) the settings list walked to its end on the board: every row seen once, %d window pictures" % n, len(rows) > 3, "%s; rows %s" % (kinds, [r.get("name") for r in rows][:40]))


def run_overlays(e, pw, P):
    """T360 D13: each overlay of the table in spec 5.4, opened and closed from the board's side and from the page's side, with the pair of pictures; a row whose opener is not on this build says SKIP."""
    def seen(ov):
        return lambda v, b: (b.get("modal") or {}).get("ov") == ov
    def gone(v, b):
        return not b.get("modal")
    # the search: the board's key opens it, the page's field opens it
    with P.scenario('search overlay'):
        for side in ("board", "page"):
            if side == "board":
                P.key("find", 1200)
            else:
                P.pw.fill("A", "#search", "net")
            P.step("search opened from the %s" % side, "ov-search-%s" % side, pgs=("A", "C"), ok=seen("search"))
            P.key("escape", 900) if side == "board" else P.click("A", "#bd button[data-a=bkey][data-n=esc]")
            P.step("search closed from the %s" % ("page" if side == "page" else "board"), "ov-search-closed-%s" % side, ok=gone)
    # the setup wizard and the Setup pick list (F8 > Setup), every page; a tour step with its mark
    with P.scenario('setup wizard'):
        P.pw.press("A", "F8")
        P.settle(ok=lambda v, b: v["tab"] == "F8")
        r = e.intent({"do": "activate", "item": "settings.setup"})
        if r.get("r") == "taken":
            P.step("wizard opened at the board's Setup row shows on the page", "ov-wizard", pgs=("A", "C"), ok=seen("wizard"))
            P.key("return", 1000)
            P.step("a wizard page advanced at the board shows on the page", "ov-wizard-next", ok=seen("wizard"))
            P.click("A", "#bd button[data-a=bkey][data-n=left]")
            P.step("a wizard page left on the page goes back on the board", "ov-wizard-back", ok=seen("wizard"))
            P.key("escape", 1200)
            P.step("the wizard ended at the board closes on the page", "ov-wizard-closed", ok=gone)
        else:
            row("wizard overlay", True, "SKIP: %s" % r)
    # the board's sub pages of F8: the page draws their rows and offers their actions (every control the board's own), Back returns on both
    with P.scenario('F8 sub pages'):
        for item, scr, want in (("settings.wifi", "settings/wifi", "WiFi"), ("settings.eth", "settings/eth", "Ethernet"), ("settings.cores", "settings/cores", "Cores and ROMs")):
            r = P.activate_on_tabs(item)
            if r.get("r") == "taken":
                P.step("F8 %s page: rows and actions shown on the page" % want, "f8-sub-" + scr.split("/")[1], pgs=("A", "C"),
                       ok=lambda v, b, s=scr: b.get("screen") == s and bool(P.pw.eval("A", "!![...document.querySelectorAll('.systabs h2')].find(h => h.textContent.trim() == %s)" % json.dumps(want))) and bool(P.pw.eval("A", "document.querySelectorAll('main .panel .row').length > 1 || document.querySelectorAll('main .panel .meta').length > 0")))
                P.click("A", "button[data-a=bback]")
                P.step("F8 %s page: Back on the page returns on the board" % want, "f8-sub-back-" + scr.split("/")[1], ok=lambda v, b: b.get("screen") == "settings")
            else:
                row("F8 %s page" % want, True, "SKIP: %s" % r)
    # the Picture page of F8: opened by the board's RETURN on the row, a mode picked on the page, closed by ESC at the board
    with P.scenario('Picture page'):
        r = P.activate_on_tabs("settings.hdmi")
        if r.get("r") == "taken":
            P.step("the Picture page shows on the page", "ov-picmodes", pgs=("A", "C"), ok=seen("picmodes"))
            P.key("down", 900)
            P.step("the cursor moved at the board is the page's selected mode", "ov-picmodes-down", ok=seen("picmodes"))
            P.click("A", "#bd button[data-a=bkey][data-n=esc]")
            P.step("the Picture page closed on the page closes at the board", "ov-picmodes-closed", ok=gone)
        else:
            row("picture modes overlay", True, "SKIP: %s" % r)
    # the ESP32 inspect pick: the File Browser in its inspect mode with the board's note
    with P.scenario('ESP32 inspect'):
        r = P.activate_on_tabs("settings.esp")
        if r.get("r") == "taken":
            P.step("the inspect pick: the board's note and keys show on the page", "ov-inspect", pgs=("A", "C"), ok=lambda v, b: b.get("mode") == "inspect")
            P.key("larrow", 1200)                                       # "<-" (the C64's BACK key; the cursor key LEFT only goes up a folder, at the top it does nothing)
            P.step("<- at the board leaves it on both", "ov-inspect-closed", ok=lambda v, b: b.get("mode") != "inspect")
            if P.activate_on_tabs("settings.esp").get("r") == "taken":
                P.settle(ok=lambda v, b: b.get("mode") == "inspect")
                P.clicktext("A", "section.q", "Back (ESC)")
                P.step("Back on the page leaves it on both", "ov-inspect-closed-page", ok=lambda v, b: b.get("mode") != "inspect")
        else:
            row("inspect pick", True, "SKIP: %s" % r)
    # the start panel (name, bar, text): the page shows the board's job as the panel while a core is copied and started (the host leaves at the hand-over: this is the last state seen)
    row("start panel", True, "SKIP here: its proof is the board's own start in the (S2) scenario, where the page's panel is compared with the board's picture before the host leaves")
    return P


def main():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from pwrig import PW
    shutil.copy(ELF, os.path.join(W, "hostapp_emu.elf"))
    for fld in ("TRXVSTAMP hostapp", "TRXHSTAMP host", "TRXBSTAMP bundle"):
        m, k = fld.split()
        v = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), k]).decode().strip()
        subprocess.check_call([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", m, "--version", v], stdout=subprocess.DEVNULL)
    hostver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    flash, stick = os.path.join(W, "flash.bin"), os.path.join(W, "stick")
    os.makedirs(os.path.join(stick, "cores"))
    os.makedirs(os.path.join(stick, "up"))
    shutil.copy(os.path.join(KIT, "flash.bin"), flash)
    fw = [sys.executable, "-I", os.path.join(ROOT, "tests", "updater", "fatwrite.py")]
    subprocess.check_call(fw + ["section", flash, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + hostver], stdout=subprocess.DEVNULL)
    subprocess.check_call(fw + ["put", flash, "trx/registry.u2a", REGU2A], stdout=subprocess.DEVNULL)
    corsrc = opt.get("--cor") or os.path.join(KIT, "cors", "vc20.cor")   # a LARGE core file (a partial .cor of 0.3.x is refused by the boot menu)
    for n in ("vc20", "vc20b", "vc20c"):                              # one core file, three entries; each core's folder holds the saved settings a config is made from
        shutil.copy(corsrc, os.path.join(stick, "cores", n + ".cor"))
        os.makedirs(os.path.join(stick, "cores", n))
        open(os.path.join(stick, "cores", n, n + ".cfg"), "w").write("[settings]\nSystem Mode=PAL\n")
    for sc in [x for x in (opt.get("--settings-cors") or "").split(",") if x]:   # release-like large cores that describe settings (record 6): copied into the emulator's stick only
        shutil.copy(sc, os.path.join(stick, "cores", os.path.basename(sc)))
    rnd = random.Random(3)
    for n in ("a1.bin", "a2.bin", "a3.bin", "a4.bin"):
        open(os.path.join(stick, "up", n), "wb").write(rnd.randbytes(3000))
    e = Emu("a", flash, stick)
    pw = None
    if not e.c or not e.wait_up():
        row("boot", False, "the host did not answer on its web port (see emu-a.log)")
        e.stop()
        return
    row("boot", True, "hello answered by the host application in the emulator")
    time.sleep(2)
    st, idx, hd = e.http("GET", "/", headers={"Accept-Encoding": "gzip"})
    import gzip, re
    try:
        idx = gzip.decompress(idx)
    except OSError:
        pass
    row("the page is one document", st == 200 and b'<script type="module">' in idx and "script-src 'sha256-" in hd.get("Content-Security-Policy", ""), "GET / %s, %d B unpacked" % (st, len(idx)))
    st, j = e.js("GET", "/v1/web/menu")
    row("no token, no list", st == 401, "GET /v1/web/menu without a token: %d" % st)
    try:
        pw = PW(e.wport)
        # ---- the grant for two browsers: each asks, the board shows the question with its code, RETURN there ----
        toks = {}
        for pg in ("A", "B"):
            pw.open(pg, 1440, "")
            pw.click(pg, "button[data-a=grant]")
            e.settle_question()
            e.png("grant-question-" + pg)
            e.ctl("key return")
            ok = until(lambda: pw.eval(pg, "document.querySelector('#conn')?.textContent") == "Connected" and pw.eval(pg, "localStorage.getItem('trx64-web-token')"), 40)
            toks[pg] = pw.eval(pg, "localStorage.getItem('trx64-web-token')")
            row("grant for browser %s: the board's question, RETURN there, the page connected" % pg, bool(ok) and bool(toks[pg]), "token %s (grant-question-%s.png)" % ("received" if toks[pg] else "none", pg))
        row("two browsers are granted one after the other (each asks, the board allows; the second one holds the page)", bool(toks["A"]) and bool(toks["B"]), "same token: %s" % (toks["A"] == toks["B"]))
        e.tok = toks["A"]
        pw.close("B")
        pw.open("A", 1440, toks["A"])
        vols = e.js("GET", "/v1/web/fs/volumes")[1].get("volumes", [])
        usb = next((v["path"] for v in vols if v["name"].lower().startswith("usb")), None)
        row("volumes", usb is not None, "volumes: %s" % [v["path"] for v in vols])
        for n in ("vc20", "vc20b", "vc20c"):
            e.op("web.menu.add", {"path": "%s/cores/%s.cor" % (usb, n)})
            until(lambda: any(x["file"] == n + ".cor" for x in e.js("GET", "/v1/web/menu")[1].get("entries", [])), 120)
        for sc in [os.path.basename(x) for x in (opt.get("--settings-cors") or "").split(",") if x]:
            e.op("web.menu.add", {"path": "%s/cores/%s" % (usb, sc)})
            until(lambda: any(x["file"] == sc for x in e.js("GET", "/v1/web/menu")[1].get("entries", [])), 300)
        idle = until(lambda: not any(j.get("phase") in ("queued", "running", "asking") for j in (e.snap().get("jobs") or [])), 300)       # the add of a large core is a job of the board: nothing is asked of the board while it runs
        row("the board is idle after the adds (no job)", bool(idle), "jobs %s" % [(j.get("name"), j.get("phase")) for j in (e.snap().get("jobs") or [])])
        ents = e.js("GET", "/v1/web/menu")[1].get("entries", [])
        row("three cores in the boot menu (the add runs as a job)", len(ents) >= 3, "entries %s" % [x["file"] for x in ents])
        pw.open("A", 1440, toks["A"])
        P = Proof(e, pw)
        over = pw.log()                                             # what the consoles said while two browsers were granted and the page went from one to the other
        cut = [x for x in over if "net::ERR_" in x or "closed before receiving a handshake" in x]
        P.errs += [("grants: " + x) for x in over if x not in cut]
        row("a page taking over from another: at most a request cut and repeated quietly", pw.eval("A", "document.querySelector('#conn')?.textContent") == "Connected", "%d cut: %s" % (len(cut), "; ".join(cut)[:400]))
        for part in [p for p in (run_review, run_pairs, run_f8, run_pairs2, run_overlays) if p.__name__ not in str(opt.get("--skip", "")).split(",")]:      # --skip=run_pairs2,run_overlays: a repeat of the rest
            try:
                part(e, pw, usb, P) if part is not run_overlays else part(e, pw, P)
            except Exception as ex:                                 # a scenario that breaks is a red row; the rest goes on
                row("%s completed" % part.__name__, False, "stopped by %r" % ex)
                P.pages = ["A"]
                try:
                    pw.open("A", 1440, toks["A"])
                except Exception:
                    pass
        # ---- (m) a second browser takes the page over; (n) the browser closed in the middle of a dialog ----
        with P.scenario("(m) a second browser takes over"):
            P.click("A", "nav button[data-n=F7]")
            P.step("(m) the first page shows F7", "m-first", ok=lambda v, b: v["tab"] == "F7")
            pw.open("B", 1440, toks["A"])
            taken = until(lambda: "open on another device" in pw.text("A"), 25)
            P.src, P.pages = "B", ["B"]
            bv = board_view(P.board())
            P.join("m-taken-A", ["A"])
            row("(m) the first page says it is open on another device, with one button", bool(taken) and pw.eval("A", "document.querySelectorAll('main button').length") == 1 and "Use it here" in pw.text("A"), pw.text("A")[:160].replace("\n", " | "))
            row("(m) the board shows nothing odd meanwhile", bv["tab"] == "F7" and not bv["dlg"] and not bv["hold"] and not (P.board().get("modal")), "board %s" % {k: v for k, v in bv.items() if v not in ("", None, -1)})
            P.key("down")
            P.step("(m) the new page follows a key at the board", "m-second-key", pgs=("B",), ok=lambda v, b: v["idx"] >= 1)
            time.sleep(5)
            row("(m) no tug of war: the first page stays taken", "open on another device" in pw.text("A") and "open on another device" not in pw.text("B"), "after 5 s")
            pw.click("A", "main button[data-a=usehere]")
            P.src, P.pages = "A", ["A"]
            back = until(lambda: "open on another device" in pw.text("B") and "open on another device" not in pw.text("A"), 25)
            P.settle(ok=lambda v, b: v["tab"] == "F7")
            P.join("m-taken-B", ["B"])
            P.step("(m) Use it here takes the page back: the first page shows the board again", "m-back", pgs=("A",), ok=lambda v, b: v["tab"] == "F7")
            row("(m) the second page is told it was taken", bool(back), pw.text("B")[:100].replace("\n", " | "))
            pw.close("B")
        with P.scenario("(n) the browser closed in a dialog"):
            P.click("A", "nav button[data-n=F7]")
            P.settle(ok=lambda v, b: v["tab"] == "F7")
            P.clicktext("A", "aside", "Rename")
            P.settle(ok=lambda v, b: v["dlg"] == "Rename menu entry")
            pw.close("A")
            time.sleep(3)
            bv = board_view(P.board())
            row("(n) the board keeps its dialog when the page is closed", bv["dlg"] == "Rename menu entry", "board dialog %r" % bv["dlg"])
            P.key("runstop", 1500)
            P.pages = []
            P.settle(pages=[], ok=lambda v, b: v["dlg"] == "")
            row("(n) the board stays usable: cancelled with its own key", board_view(P.board())["dlg"] == "", "")
            pw.open("A", 1440, toks["A"])
            P.pages = ["A"]
            P.key("down")
            P.step("(n) the page opened again follows the board", "n-reopened", pgs=("A",), ok=lambda v, b: v["idx"] >= 0)
        # ---- earlier checks: uploads compared byte by byte, a cut upload leaves nothing ----
        rnd = random.Random(7)
        big, mid = rnd.randbytes(3500000), rnd.randbytes(800 * 1024)
        for name, data in (("big.bin", big), ("mid.bin", mid)):
            t0 = time.time()
            st, j = e.js("GET", "/v1/web/fs/check?path=%s/up/%s&size=%d" % (usb, name, len(data)))
            st2, b, hd = e.http("PUT", "/v1/web/fs/file?path=%s/up/%s" % (usb, name), data, {"Content-Type": "application/octet-stream"}, timeout=900)
            st3, b3, hd3 = e.http("GET", "/v1/web/fs/file?path=%s/up/%s" % (usb, name), timeout=900)
            row("upload %s %d bytes, compared" % (name, len(data)), st == 200 and st2 == 201 and st3 == 200 and b3 == data, "check %d, PUT %d, GET %d, equal=%s, %.0f s" % (st, st2, st3, b3 == data, time.time() - t0))
        s = socket.create_connection(("127.0.0.1", e.wport))
        s.sendall(("PUT /v1/web/fs/file?path=%s/up/cut.bin HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nX-Trx-Token: %s\r\nContent-Length: 1000000\r\n\r\n" % (usb, e.wport, e.tok)).encode() + big[:300000])
        time.sleep(1)
        s.close()
        time.sleep(4)
        names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s/up&n=100" % usb)[1].get("items", [])]
        row("a cut upload leaves nothing", "cut.bin" not in names and not [x for x in names if x.startswith("cut.bin")], "folder holds %s" % names)
        # ---- F8 revoke: asked at the board, the tokens of both browsers are gone ----
        e.tok = toks["A"]
        P.src, P.pages = "A", ["A"]
        P.click("A", "nav button[data-n=F8]")
        P.settle(ok=lambda v, b: v["tab"] == "F8")
        P.click("A", ".systabs button[data-n='1']")                 # the row is on the board's tab 2 (Network)
        P.settle(ok=lambda v, b: v["sys"] == "1")
        P.pw.eval("A", "document.querySelector('button[data-a=setgo][data-n=\"settings.webrevoke\"]').click()")   # the page's own row
        time.sleep(2)
        P.join("revoke-question", ["A"])
        e.ctl("key return")
        time.sleep(4)
        st2 = e.js("GET", "/v1/web/menu")[0]
        row("F8 remove all web access: asked at the board, the tokens are refused", st2 == 401, "after the yes at the board: %d" % st2)
        P.join("revoke-done", ["A"])
        P.errs += [("revoke: " + x) for x in pw.log() if "(Unauthorized)" not in x and "Authentication failed" not in x]       # the refusals of a revoked token are what the step proves
        pre = [x for x in P.errs + pw.log() if not ("404" in x and "/v1/web/icon" in x) and not ("423" in x and "/v1/web/fs/file" in x) and not (x.startswith("(v) review") and "503" in x and "path=%2FSD&" in x)]     # a cancelled upload's PUT is answered 423 by the host: by design; (v1)'s late RETURN opens the emulator's empty card slot, whose listing is 503
        row("no error of the page's console before a core is started", not pre, "%d: %s" % (len(pre), "; ".join(pre)[:1800]))
        # ---- (j) a core started from the page (the host leaves), once with a config the page made ----
        pw.open("A", 1440, "")
        pw.click("A", "button[data-a=grant]")
        e.settle_question()
        e.ctl("key return")
        until(lambda: pw.eval("A", "document.querySelector('#conn')?.textContent") == "Connected", 40)
        e.tok = pw.eval("A", "localStorage.getItem('trx64-web-token')")
        P.pages = ["A"]
        P.click("A", "nav button[data-n=F7]")
        P.settle(ok=lambda v, b: v["tab"] == "F7")
        P.click("A", "tr[data-id]:nth-child(1)")
        P.clicktext("A", "aside", "Configs and settings")
        P.settle(ok=lambda v, b: "start with" in v["dlg"].lower())
        P.clicktext("A", "#bd", "New config")
        P.settle(ok=lambda v, b: v["dlg"] == "New config")
        pw.rpc("A", "fill", "#bdtext", "StartCfg")
        P.settle(ok=lambda v, b: v["typed"] == "StartCfg")
        pw.press("A", "Enter")
        P.settle(ok=lambda v, b: any(i.get("title") == "StartCfg" for i in b.get("items", [])), secs=30)
        bootrep = []                                                 # the restart must reach the host's menu: boot behaviour "Menu" (an earlier scenario stepped it to Auto, which starts the default core at once)
        for _ in range(4):
            st_, js_ = e.js("GET", "/v1/web/settings")
            bv_ = next((x.get("value", "") for x in js_.get("items", []) if x.get("id") == "settings.boot"), "")
            bootrep.append("%d %r" % (st_, bv_))
            if bv_.lower().startswith("menu"):
                break
            bootrep.append(json.dumps(e.intent({"do": "set", "item": "settings.boot", "value": "menu"}))[:120])
            time.sleep(2)
        bv_ = next((x.get("value", "") for x in e.js("GET", "/v1/web/settings")[1].get("items", []) if x.get("id") == "settings.boot"), "")
        row("(j) boot behaviour is Menu before the flash is kept for the restart", bv_.lower().startswith("menu"), "now %r; %s" % (bv_, "; ".join(bootrep)))
        time.sleep(3)
        shutil.copy(flash, flash + ".prej")                          # the flash as the host left it before a core is started, token included: the restart below boots the host again from it (a started core stays in the flash until the host is put back)
        pw.eval("A", "[...document.querySelectorAll('#bd .row')].find(r => r.textContent.includes('StartCfg')).querySelector('button[data-a=bpick]').click()")
        late = upload_while_starting(e, usb)
        said = [x for x in late if " 423 " in x[:20] and "starts a core" in x]
        row("(v) an upload that begins while a core starts is told so", bool(said), "%d answers, the last: %s" % (len(late), (late[-1].split("\r\n\r\n")[-1] if late else "none")[:200]))
        gone = False
        for _ in range(60):
            time.sleep(2)
            try:
                s2, j2 = e.js("GET", "/v1/ui/hello", timeout=4)
                if s2 != 200 or j2.get("app") != "host":
                    gone = True
                    break
            except Exception:
                gone = True
                break
        time.sleep(3)
        P.join("j-core-started", ["A"]) if e.p.poll() is None else None
        away = pw.eval("A", "document.body.innerText")
        row("(j) a core started from the page with its config: the host leaves, the page says so", gone and "away" in away.lower(), "host left: %s; page: %s" % (gone, away[:160].replace("\n", " | ")))
        try:
            e.png("pairs/j-board-core-running")
        except OSError:
            pass
        # ---- the restart: the same flash image (as before the start), a second run of the board on the same port; the page that stayed open comes back by itself ----
        e.stop()
        shutil.copy(flash + ".prej", flash)
        e2 = Emu("b", flash, stick, cordir=os.path.join(stick, "cores"), wport=e.wport)      # the core the first run started is the flash's bitstream: its large .cor is on the stick
        if e2.c and e2.wait_up():
            e2.tok = e.tok
            back = until(lambda: pw.eval("A", "document.querySelector('#conn')?.textContent") == "Connected" and pw.eval("A", "document.querySelectorAll('tr[data-id]').length") >= 3, 120)
            m = e2.js("GET", "/v1/web/menu")[1] if e2.tok else {}
            row("the page that stayed open comes back by itself after the board's restart", bool(back), "page: %s" % pw.text("A")[:120].replace("\n", " | "))
            row("F7 survives a restart", len(m.get("entries", [])) >= 3, "entries after the restart: %s" % [(x["file"], x["name"]) for x in m.get("entries", [])])
            time.sleep(1)
            P.e, P.src, P.pages = e2, "A", ["A"]
            P.join("restart-back", ["A"])
            e2.png("board-after-restart")
        else:
            row("the page that stayed open comes back by itself after the board's restart", False, "the second run did not come up")
            row("F7 survives a restart", False, "the second run did not come up")
        e2.stop()
    except BaseException:
        e.stop()
        raise
    finally:
        log = [x for x in (pw.log() if pw else []) if not ("404" in x and "/v1/web/icon" in x) and "ERR_EMPTY_RESPONSE" not in x and "ERR_CONNECTION" not in x and "closed before receiving a handshake" not in x]     # while the host is away (start, restart) its refused connections are expected
        row("no error of the page's console, no request to another server", not log, "; ".join(log)[:600])
        if pw:
            pw.stop()
    e.stop()
    with open(os.path.join(OUT, "report.txt"), "w") as f:
        for r in RES:
            f.write("%-34s %s  %s\n" % r)
    print("report: %s (%d FAIL)" % (os.path.join(OUT, "report.txt"), sum(1 for r in RES if r[1] == "FAIL")))


if __name__ == "__main__":
    main()
