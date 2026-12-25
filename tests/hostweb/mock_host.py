#!/usr/bin/env python3
"""T360 C: a stand-in for the host's /v1 routes, to look at the page (host/web/) in a browser without a board: python3 tests/hostweb/mock_host.py [port].

Serves the page of host/web/ as the host does (one document at /, with its policy), and answers the routes of the page's contract with made-up data from
docs/host-web-ui/prototype/data. It is a picture rig, not a test of the host: the host's own routes are tested in tests/hostapp and in the emulator."""
import base64, hashlib, json, os, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlparse, parse_qs

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
WEB = os.path.join(ROOT, "host", "web")
sys.path.insert(0, WEB)
import build  # noqa: E402

VER, FILES, CSP = build.served(build.sources())
FILES = {n: (t, d) for n, t, d in FILES}
REG = json.load(open(os.path.join(ROOT, "docs/host-web-ui/prototype/data/registry.json")))
CORES = {c["name"]: c for c in REG["cores"]}
TOKEN = "mocktoken"
st = {"rev": 7, "boot": "menu", "def": "amiga1200.cor", "grants": 0, "entries": [
    {"id": "e%d" % i, "file": f, "name": t, "path": "/SD/cores/" + f, "state": "ok", "startable": True,
     "configs": 2 if f == "amiga1200.cor" else 0, "version": CORES.get(f, {}).get("version", "")}
    for i, (f, t) in enumerate(REG["menu"])]}
st["entries"][4]["state"] = "missing"
st["entries"][4]["startable"] = False
FS = {"/SD": ["cores", "roms", "demos", "readme.txt", "boot.bin"], "/SD/cores": [e["file"] for e in st["entries"]] + ["new-core.cor"]}
lock = threading.Lock()


class H(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def send(self, code, body, typ="application/json", extra=None):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", typ)
        self.send_header("Content-Length", str(len(body)))
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def authed(self):
        if self.headers.get("X-Trx-Token") == TOKEN or parse_qs(urlparse(self.path).query).get("t") == [TOKEN]:
            return True
        self.send(401, {"error": 401, "why": "This route needs the access token."})
        return False

    def do_GET(self):
        u = urlparse(self.path)
        q = parse_qs(u.query)
        p = u.path
        if p == "/v1/ui/hello":
            return self.send(200, {"ui": 1, "ui_min": 1, "app": "host", "grant": True, "asks": True, "version": "0.3.8"})
        if p.startswith("/v1/"):
            if not self.authed():
                return
            if p == "/v1/web/menu":
                with lock:
                    return self.send(200, {"rev": st["rev"], "boot": st["boot"], "def": st["def"], "entries": st["entries"]})
            if p == "/v1/web/icon":
                e = next((x for x in st["entries"] if x["id"] == q["id"][0]), None)
                c = CORES.get(e["file"]) if e else None
                if not c or not c.get("icon"):
                    return self.send(404, {"error": 404})
                return self.send(200, base64.b64decode(c["icon"]), "application/octet-stream")
            if p == "/v1/web/fs/volumes":
                return self.send(200, {"volumes": [{"name": "SD", "path": "/SD", "kind": "sd"}, {"name": "USB", "path": "/Usb1", "kind": "usb"}, {"name": "Flash", "path": "/Flash", "kind": "flash"}]})
            if p == "/v1/web/fs/list":
                path = q["path"][0].rstrip("/") or "/"
                names = FS.get(path)
                if names is None:
                    return self.send(503, {"error": 503, "why": "USB drive removed."}) if path.startswith("/Usb") else self.send(404, {"error": 404})
                n = min(int(q.get("n", ["100"])[0]), 100)
                items = [{"n": x, "dir": "." not in x, "size": 0 if "." not in x else 3287790 if x.endswith(".cor") else 1234} for x in names]
                items.sort(key=lambda i: (not i["dir"], i["n"].lower()))      # the host's order: folders first, then by name; the cursor is the last entry of the page before
                total = len(items)
                if q.get("after"):
                    a, ad = q["after"][0].lower(), q.get("adir", ["0"])[0] == "1"
                    items = [i for i in items if (i["dir"] != ad and not ad) or (i["dir"] == ad and i["n"].lower() > a)]
                return self.send(200, {"path": path, "total": total, "items": items[:n]})
            if p == "/v1/web/fs/check":
                return self.send(200, {"ok": True})
            return self.send(404, {"error": 404})
        if p == "/" or p == "/index.html" or not p.startswith("/w/"):
            return self.send(200, FILES["index.html"][1], FILES["index.html"][0], {"Cache-Control": "no-cache", "Content-Security-Policy": CSP})
        self.send(404, {"error": 404})

    def do_POST(self):
        u = urlparse(self.path)
        n = int(self.headers.get("Content-Length") or 0)
        body = json.loads(self.rfile.read(n) or b"{}") if n else {}
        if u.path == "/v1/ui/grant":
            st["grants"] += 1
            if st["grants"] % 3:
                return self.send(202, {"code": "4821"})
            return self.send(200, {"token": TOKEN})
        if not self.authed():
            return
        if u.path == "/v1/ui/intent":
            a, e = body.get("args", {}), st["entries"]
            names = [x["name"] for x in e]
            item = body.get("item", "")
            with lock:
                # T360 D13: what the page sends is the board's own intent: a row by its place and name (`ident`, `row`), never an id of the page's own list
                if body.get("do") == "op" and item.startswith("entry."):
                    i = int(a["row"]) if a.get("row", "").isdigit() else (names.index(a["ident"]) if a.get("ident") in names else -1)
                    if i < 0 or i >= len(e) or e[i]["name"] != a.get("ident"):
                        return self.send(200, {"r": "gone", "why": "no row or item with that id on this screen"})
                    if item in ("entry.move_up", "entry.move_down"):
                        t = i + (-1 if item == "entry.move_up" else 1)
                        if 0 <= t < len(e):
                            e[i], e[t] = e[t], e[i]
                            st["rev"] += 1
                    elif item == "entry.default":
                        st["def"] = e[i]["id"]
                        st["rev"] += 1
                elif body.get("do") in ("select", "open", "activate", "key", "back", "text"):
                    pass                                              # the mock has no board screen: the page's own state stands
                else:
                    return self.send(200, {"r": "gone", "why": "no such action: " + item})
            return self.send(200, {"rev": st["rev"], "r": "taken"})
        self.send(404, {"error": 404})


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8099
    print("mock host on http://127.0.0.1:%d/ (page version %s)" % (port, VER), flush=True)
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
