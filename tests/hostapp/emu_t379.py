#!/usr/bin/env python3
"""T379 (#531): F5 with a patch (.txp) on a maker's firmware, walked with the board's keys in ue2emu: install, update with U, "does not fit", "needs firmware", remove.

  tests/hostapp/emu_t379.py <images dir> <out dir> --kit=DIR [--screens=480p60,720p60]

<images dir>: hostapp_emu.elf and registry.u2a of one build (tools/dev.sh riscv). Nothing is asked of GitHub or a maker: the registry, the patches and the firmware are made up here and served
by an HTTPS server of this script on 127.0.0.1, which the emulated board reaches as 10.0.2.2 (--net user). The script works on a copy of registry.u2a in which three texts and one root
certificate are replaced by ones of the same length (the official registry's address, the allowed prefix and host of a file, this run's own root); its code is the build's, so the TLS, the size
and SHA-256 checks and the files on the card are the board's own. The registry's cell therefore reads "443/registry00000".
Pictures <out>/<480|720>-<step>.png, <out>/report.txt. Exit 0 = no FAIL."""
import hashlib, http.server, json, os, re, shutil, ssl, subprocess, sys, threading, time
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
if len(sys.argv) < 3 or not any(a.startswith("--kit=") for a in sys.argv):
    sys.exit(__doc__)
sys.argv += ["--cors=none", "--no-page"]
sys.path[:0] = [HERE, os.path.join(ROOT, "tools")]
import emu_host040 as E4  # noqa: E402  (its Board: ue2emu, its keys, its pictures)
import test_cor_pack as TC  # noqa: E402
import txp_pack as TP  # noqa: E402
C, FX, W, OUT, IMG, row, sh, FAT = E4.FX.C, E4.FX, E4.W, E4.OUT, E4.IMG, E4.row, E4.sh, E4.FAT
PORT = 38443
BASE = "https://10.0.2.2:%d/" % PORT
SOURCE = BASE + "registry00000"
FILES = {}                                                                # path -> bytes, what the server gives
sha = FX.sha


class Web(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def do_GET(self):
        b = FILES.get(self.path)
        self.send_response(200 if b is not None else 404)
        self.send_header("Content-Length", str(len(b or b"")))
        self.end_headers()
        self.wfile.write(b or b"")

    def log_message(self, *a):
        with open(os.path.join(OUT, "server.log"), "a") as f:
            f.write("%s %s\n" % (self.path, a[1:]))


def roots():
    """The DER bytes of the roots in registry.u2a, from the header they are compiled from."""
    t = open(os.path.join(ROOT, "apps/registry/src/https_roots.h")).read()
    return [bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", m)) for m in re.findall(r"uint8_t \w+\[\w*\]\s*=\s*\{(.*?)\}", t, re.S)]


def certs(app):
    """A root of exactly the length of one the app carries, and a server certificate of it."""
    def ssl_(*a):
        subprocess.run(["openssl"] + list(a), check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=W)
    old = next(r for r in roots() if app.count(r) == 1 and len(r) > 600)
    ssl_("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "ca.key")
    ssl_("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "srv.key")
    pad = 100
    for _ in range(400):                                                  # an ECDSA signature is 70 to 72 bytes: made again until the length is right
        with open(os.path.join(W, "ca.cnf"), "w") as f:
            f.write("[req]\ndistinguished_name=d\nprompt=no\n[d]\nCN=T379 test root\n[v]\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,keyCertSign\nnsComment=%s\n" % ("x" * pad))
        ssl_("req", "-x509", "-new", "-key", "ca.key", "-sha256", "-days", "3000", "-config", "ca.cnf", "-extensions", "v", "-outform", "DER", "-out", "ca.der")
        new = open(os.path.join(W, "ca.der"), "rb").read()
        if len(new) == len(old):
            break
        pad += len(old) - len(new)
    else:
        raise RuntimeError("no root of %d bytes could be made" % len(old))
    ssl_("x509", "-inform", "DER", "-in", "ca.der", "-out", "ca.pem")
    ssl_("req", "-new", "-key", "srv.key", "-subj", "/CN=10.0.2.2", "-out", "srv.csr")
    open(os.path.join(W, "srv.ext"), "w").write("subjectAltName=IP:10.0.2.2\n")          # mbedTLS takes an address from here only, never from the CN
    ssl_("x509", "-req", "-in", "srv.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "300", "-sha256", "-extfile", "srv.ext", "-out", "srv.pem")
    return old, new


def test_app():
    app = open(os.path.join(IMG, "registry.u2a"), "rb").read()
    n = len(app)
    old, new = certs(app)
    for a, b in ((b"https://github.com/trx64-mc/registry", SOURCE.encode()), (b"https://github.com/\0", BASE.encode()[:19] + b"\0"),
                 (b"\0downloads.commodore.net\0", b"\0" + b"10.0.2.2".ljust(24, b"\0")), (old, new)):
        if len(a) != len(b) or a not in app:
            raise RuntimeError("registry.u2a does not hold %r as expected" % a[:40])
        app = app.replace(a, b)
    assert len(app) == n
    p = os.path.join(W, "registry.u2a")
    open(p, "wb").write(app)
    return p


BIT = {v: TC.full_bit(frames=f) for v, f in (("1.2.1", 300), ("1.3.0", 310), ("3.16", 320))}


def txp(name, version, fw, seed):
    return TP.pack(name, version, "tester", "Test firmware", fw, [BIT[fw]], bytes((i * seed + 3) & 0xFF for i in range(1200000)), "1.14")


def offer(patches, commodore):
    """The registry's list with these patches [(id, name, version, firmware id, its name, its version, seed)]."""
    rows = []
    for pid, name, ver, fid, fname, fver, seed in patches:
        b, path = txp(name, ver, fver, seed), "/f/%s-%s.txp" % (pid, ver)
        FILES[path] = b
        rows.append({"bits": sha(BIT[fver]), "fw": fid, "fwname": fname, "fwver": fver, "id": pid, "idcode": "0362c093", "kind": "patch", "listed": "stable", "maintainer": "tester", "name": name,
                     "repository": "tester/x", "sha256": sha(b), "size": len(b), "state": "maintained", "url": BASE + path[1:], "version": ver})
    v1, v2 = FX.pk("alpha", "Alpha made-up core", "0.1.0", 7), FX.pk("alpha", "Alpha made-up core", "0.2.0", 9)
    core = dict(FX.row("alpha", "Alpha made-up core", v2, [v1]), url=BASE + "f/alpha.cor")
    fw = [{"id": i, "idcode": "0362c093", "name": n, "offset": 100, "packed": 1000, "unpacked": 2000, "sha256": "0" * 64, "site": s, "size": 5945809, "url": BASE + "f/none.zip", "version": v}
          for i, n, s, v in (("fw-commodore", "Commodore firmware", "commodore.net", commodore), ("fw-gideon", "Ultimate firmware (Gideon)", "ultimate64.com", "3.16"))]
    FILES["/registry00000/releases/download/index/index-t50.json"] = (json.dumps({"entries": [core], "firmware": fw, "format": 1, "part": "t50", "patches": rows}, indent=1, sort_keys=True) + "\n").encode()


PRKL = ("prkl", "prkl", "1.2.1s2p9", "fw-commodore", "Commodore firmware", "1.2.1", 7)
LATER = ("later", "Later patch", "1.3.0s2p1", "fw-commodore", "Commodore firmware", "1.3.0", 11)
OTHER = ("other", "Other patch", "3.16.0s1p2", "fw-gideon", "Ultimate firmware (Gideon)", "3.16", 13)


def media(scr):
    ver = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), "hostapp"]).decode().strip()
    fl = os.path.join(W, "flash-%s.bin" % scr)
    shutil.copy(os.path.join(E4.KIT, "flash.bin"), fl)
    sh(FAT + ["section", fl, "trx/host.cfg", "Setup", "Wizard=none", "Version=" + ver])
    m = os.path.join(W, "menu.cfg")
    open(m, "w").write("countdown=0\ndirect=0\ndefault=0\ncore=/SD/cores/fw-commodore.cor|Commodore firmware|||0|0\nend=1\n")
    for d, s in (("trx/menu.cfg", m), ("boot.cfg", m), ("trx/registry.u2a", os.path.join(W, "registry.u2a"))):
        sh(FAT + ["put", fl, d, s])
    card = os.path.join(W, "card-" + scr)                                # a folder made into an image by ue2emu: its names are long ones
    os.makedirs(os.path.join(card, "cores", "fw-commodore"))
    open(os.path.join(card, "cores", "fw-commodore.cor"), "wb").write(
        C.pack_large("fw-commodore", "Commodore firmware", "1.2.1", BIT["1.2.1"], bytes((i * 7 + 1) & 0xFF for i in range(9001)), icon=bytes(2048)))
    open(os.path.join(card, "cores", "fw-commodore", "fw-commodore.source"), "w").write("url=%s\nname=x\nversion=1.2.1\n" % SOURCE)
    sd = E4.mkimg("sd-" + scr, card, E4.SD_SER, "128M")
    return fl, sd


def on_card(sd):
    return {k.lower(): v for k, v in E4.tree(sd).items() if "/patches/" in k.lower() and not k.endswith("/")}


def walk(scr):
    offer([PRKL, LATER, OTHER], "1.2.1")
    fl, sd = media(scr)
    b = E4.Board("start", scr, fl, ["--sd", sd])
    s = scr.split("p")[0] + "p "

    def dl():
        return b.e.st().get("dl") or {}

    def settled(secs=300):
        time.sleep(2)
        return bool(E4.EW.until(lambda: not dl().get("busy") and not dl().get("reading") and dl().get("state") not in ("reading", "loading"), secs))

    def mark(pid):
        R = b.e.js("GET", "/v1/web/registry")[1]
        r = next((r for r in R.get("rows", []) if r["id"].split("@")[0] == pid), {})
        return r.get("mark"), r.get("installed"), r.get("needs"), R.get("note")

    def read():
        b.e.keys("r")
        settled()
        b.e.ctl("wait 3000", 60)
    b.e.keys("f5")
    settled()
    b.e.ctl("wait 5000", 60)
    row(s + "S1 prkl is a row of F5, its firmware is in the boot menu", b.dl_find("prkl") and mark("prkl")[0] == "", json.dumps(mark("prkl")))
    b.pic("1-list")
    row(s + "S3 a patch for a later version of the firmware says so", b.dl_find("later") and mark("later")[0] == "no fit" and "1.3.0" in (mark("later")[2] or ""), json.dumps(mark("later")))
    b.pic("2-no-fit")
    row(s + "S3 a patch whose firmware is not installed says so", b.dl_find("other") and mark("other")[0] == "needs fw", json.dumps(mark("other")))
    b.pic("3-needs-fw")
    b.dl_find("prkl")
    b.e.keys("return")
    settled()
    b.pic("4-installed")
    row(s + "S1 RETURN installs it", mark("prkl")[:2] == ("installed", "1.2.1s2p9"), json.dumps(mark("prkl")))
    b.e.keys("f1")
    b.e.keys("right")
    b.e.ctl("wait 2500", 60)
    b.pic("5-boot-menu-config")
    b.e.keys("left", "f5")
    settled()
    offer([PRKL[:2] + ("1.2.1s2p24",) + PRKL[3:6] + (17,), LATER, OTHER], "1.2.1")
    read()
    b.dl_find("prkl")
    b.pic("6-update")
    row(s + "S2 the newer version is an update", mark("prkl")[0] == "update", json.dumps(mark("prkl")))
    b.e.keys("u")
    b.pic("7-update-ask")
    b.e.keys("return")
    settled()
    b.dl_find("prkl")
    b.pic("8-updated")
    row(s + "S2 U updates it", mark("prkl")[:2] == ("installed", "1.2.1s2p24"), json.dumps(mark("prkl")))
    offer([PRKL[:2] + ("1.3.0s2p1", "fw-commodore", "Commodore firmware", "1.3.0", 19), LATER, OTHER], "1.3.0")
    read()
    b.dl_find("prkl")
    b.pic("9-maker-moved-on")
    m = mark("prkl")
    b.e.keys("return")
    settled()
    b.pic("10-not-replaced")
    row(s + "S3 a version for the next firmware does not replace the patch that fits", m[0] == "installed" and mark("prkl")[1] == "1.2.1s2p24", "%s %s" % (json.dumps(m), json.dumps(mark("prkl"))))
    if scr.startswith("480"):
        b.e.keys("del")
        b.pic("11-remove-ask")
        b.e.keys("return")
        settled()
        b.pic("12-removed")
        row(s + "S2 DEL removes it", not mark("prkl")[1], json.dumps(mark("prkl")))
    b.end()
    got = on_card(sd)
    if scr.startswith("480"):
        row(s + "the card holds no rest of it", not got, json.dumps(got))
    else:
        row(s + "the card holds the patch of the list, whole, and its record", got.get("/patches/prkl.txp") == sha(FILES["/f/prkl-1.2.1s2p24.txp"]) and len(got) == 2, json.dumps(got))


def main():
    shutil.copy(os.path.join(IMG, "hostapp_emu.elf"), os.path.join(W, "hostapp_emu.elf"))
    for m, k in (("TRXVSTAMP", "hostapp"), ("TRXHSTAMP", "host"), ("TRXBSTAMP", "bundle")):
        v = subprocess.check_output([os.path.join(ROOT, "ci", "version.sh"), k]).decode().strip()
        sh([sys.executable, "-I", os.path.join(ROOT, "tools", "stamp_version.py"), "stamp", os.path.join(W, "hostapp_emu.elf"), "--marker", m, "--version", v])
    test_app()
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", PORT), Web)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(os.path.join(W, "srv.pem"), os.path.join(W, "srv.key"))
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    for scr in E4.OPT.get("--screens", "480p60,720p60").split(","):
        try:
            walk(scr)
        except Exception as x:
            row("%s ran to its end" % scr, False, repr(x)[:300])
            for e in list(E4.LIVE):
                e.kill()
        E4.LIVE.clear()
    bad = [r for r in E4.REP if r.startswith("FAIL")]
    print("emu_t379: %d rows, %d FAIL" % (len(E4.REP), len(bad)))
    if "--keep" not in E4.OPT:
        shutil.rmtree(W, ignore_errors=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
