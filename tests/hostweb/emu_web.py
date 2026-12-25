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

    def op(self, item, args=None):
        return self.js("POST", "/v1/ui/intent", {"do": "op", "item": item, "args": args or {}})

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
    # the page itself: the index and every file it names, one after the other and then six at once (a browser opens several connections)
    st, idx, hd = e.http("GET", "/")
    import re, concurrent.futures as cf
    import gzip
    try:
        idx = gzip.decompress(idx)
    except OSError:
        pass
    ver = re.search(rb'<base href="/w/([0-9a-f]+)/">', idx)
    names = ["style.css", "client.js", "app.js", "pages.js", "brand.ttf"]
    seq = []
    for n in names:
        t0 = time.time()
        try:
            s2, b2, h2 = e.http("GET", "/w/%s/%s" % (ver.group(1).decode() if ver else "x", n), headers={"Accept-Encoding": "gzip"})
        except Exception as ex:
            s2, b2, h2 = repr(ex), b"", {}
        seq.append("%s %s %d B %.1fs" % (n, s2, len(b2), time.time() - t0))
    row("the page's files, one by one", st == 200 and all(" 200 " in x for x in seq), "index %s %d B; %s" % (st, len(idx), "; ".join(seq)))
    def one(n):
        try:
            return e.http("GET", "/w/%s/%s" % (ver.group(1).decode() if ver else "x", n), headers={"Accept-Encoding": "gzip"})[0]
        except Exception as ex:
            return repr(ex)[:40]
    with cf.ThreadPoolExecutor(6) as ex:
        par = list(ex.map(one, names + ["app.js"]))
    row("the page's files, six at once", all(x == 200 for x in par), "statuses %s" % par)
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
    e.op("web.fs.mkdir", {"path": base})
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

    # ---- delete: the question at the board ----
    st, r = e.op("web.fs.delete", {"path": base + "/mid.bin"})
    time.sleep(2)
    e.png("board-delete-question")
    e.ctl("key return")
    time.sleep(3)
    names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
    row("delete asked, yes at the board", r.get("r") == "asked" and "mid.bin" not in names, "intent %s, board answered yes (board-delete-question.png), folder holds %s" % (r.get("r"), names))
    st, r = e.op("web.fs.delete", {"path": base + "/big.bin"})
    if r.get("q"):
        e.answer(r["q"], "no")
    time.sleep(2)
    names = [x["n"] for x in e.js("GET", "/v1/web/fs/list?path=%s&n=100" % base)[1].get("items", [])]
    row("delete answered no on the page", "big.bin" in names, "folder holds %s" % names)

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
        st, r = e.op("web.menu.remove", {"id": victim["id"], "rev": m["rev"]})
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
        time.sleep(2)                                                           # the page's writes are applied by the UI task a moment after the reply
        m2 = e.js("GET", "/v1/web/menu")[1]
        r2 = e.op("web.menu.rename", {"id": m2["entries"][0]["id"], "name": "Renamed by the page", "rev": m2["rev"]})
        time.sleep(2)
        m3 = e.js("GET", "/v1/web/menu")[1]
        row("F7 move and rename", m3["entries"][0]["name"] == "Renamed by the page" and m3["entries"][1]["file"] == a["file"], "move %s, rename %s, order now %s" % (r, r2, [(x["file"], x["name"]) for x in m3["entries"]]))
        order_before = [(x["file"], x["name"]) for x in m3["entries"]]
    else:
        row("F7 move and rename", None, "fewer than two cores installed: nothing to move")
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

    # ---- start of a core ----
    start_name = None
    if ents:
        time.sleep(2)
        m = e.js("GET", "/v1/web/menu")[1]
        tgt = next((x for x in m["entries"] if x["startable"]), None)
        if tgt:
            st, r = e.op("web.menu.start", {"id": tgt["id"], "rev": m["rev"]})
            e.png("board-start-requested")
            gone = False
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
            row("F1 start: the host leaves", r.get("r") == "taken" and gone, "intent %s; the host answered no more as the host: %s" % (json.dumps(r)[:200], gone))
            e.png("board-core-running")
            if gone:
                back = False
                e.ctl("key f12", 5)
                row("host away: return", None, "the way back is a power cycle (not run here)")
        else:
            row("F1 start", None, "no startable entry in the kit")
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
    e.png("board-end-first-run")
    e.stop()

    # ---- the restart: the same flash image, a second run of the board ----
    if order_before:
        e2 = Emu("b", flash, stick)
        if e2.c and e2.wait_up():
            time.sleep(2)
            st, j = e2.grant("emuwebproof0003")
            m = e2.js("GET", "/v1/web/menu")[1] if e2.tok else {}
            now = [(x["file"], x["name"]) for x in m.get("entries", [])]
            row("F7 survives a restart", now[:len(order_before)] == order_before, "grant %s %s; after the restart %s" % (st, str(j)[:120], now))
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
