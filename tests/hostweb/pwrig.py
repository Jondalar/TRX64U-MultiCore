"""T360 D13: the page's browser (Playwright, in a throwaway container on the builder) driven from this Mac one call at a time, so that ONE page session stays open and is clicked.
The host (the mock, or ue2emu's network) is reached by the browser through an ssh reverse tunnel, the driver's control port by a forward tunnel; nothing is installed, the container is
removed with --rm: PW(port).stop() ends it.   pw = PW(<port of the host on this Mac>); pw.open("A", 1440, token); pw.click("A", "button[data-a=bnewcfg]"); png = pw.shot("A").
It uses ssh, so it refuses to start without HOSTWEB_SSH=1 in the environment (T377).
HOSTWEB_LOCAL=1 instead: the caller already runs inside the Playwright image (node and the module playwright, NODE_PATH), so the driver starts here and there is no ssh."""
import base64, json, os, random, socket, subprocess, sys, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


class PW:
    def __init__(self, host_port, builder_ctl=None):
        if os.environ.get("HOSTWEB_LOCAL") == "1":
            self.host_port, self.cport, self.rd = host_port, free_port(), None
            self.p = subprocess.Popen(["node", os.path.join(HERE, "driver.js"), "http://127.0.0.1:%d" % host_port, str(self.cport)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            return self.wait()
        if os.environ.get("HOSTWEB_SSH") != "1":
            sys.exit("pwrig.py: this browser runs on the builder and is reached over ssh, so it starts only when a person asks for it: HOSTWEB_SSH=1. Without it: python3 tests/hostweb/mock_host.py 8377 "
                     "and open http://127.0.0.1:8377/ in a browser of this machine.")
        self.host_port = host_port
        self.cport = free_port()
        self.bport = builder_ctl or random.randint(20000, 29000)
        self.rd = "/tmp/hostweb-pw-%d" % os.getpid()
        subprocess.check_call(["ssh", "builder", "mkdir -p %s" % self.rd])
        subprocess.check_call(["scp", "-q", os.path.join(HERE, "driver.js"), "builder:%s/driver.js" % self.rd])
        inner = ("cd /tmp && npm i playwright@1.49.1 >/dev/null 2>&1 && NODE_PATH=/tmp/node_modules node /w/driver.js http://127.0.0.1:%d %d" % (host_port, self.bport))
        cmd = ["ssh", "-o", "ExitOnForwardFailure=yes", "-R", "127.0.0.1:%d:127.0.0.1:%d" % (host_port, host_port), "-L", "127.0.0.1:%d:127.0.0.1:%d" % (self.cport, self.bport), "builder",
               "docker run --rm --name hostweb-pw-%d --network host -u $(id -u):$(id -g) -e HOME=/tmp -v %s:/w mcr.microsoft.com/playwright:v1.49.1-noble bash -c '%s'" % (os.getpid(), self.rd, inner)]
        self.p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.wait()

    def wait(self):
        for _ in range(240):
            try:
                self.rpc("-", "log")
                return
            except Exception:
                if self.p.poll() is not None:
                    raise RuntimeError("the browser container did not start: " + (self.p.stdout.read() or b"").decode()[:400])
                time.sleep(1)
        raise RuntimeError("the browser container did not answer")

    def rpc(self, page, fn, *args, timeout=60):
        page = {"C": "A"}.get(page, page)                           # "C" is the narrow view of page A: the board keeps only a few connections, so a third browser does not fit (see emu_web.py)
        req = urllib.request.Request("http://127.0.0.1:%d/rpc" % self.cport, json.dumps({"page": page, "fn": fn, "args": list(args)}).encode(), {"Content-Type": "application/json"})
        r = json.load(urllib.request.urlopen(req, timeout=timeout))
        if not r.get("ok"):
            raise RuntimeError("%s %s: %s" % (page, fn, r.get("err")))
        return r

    def open(self, page, width=1440, token="trx_MadeUpKeyForTheTestsNotARealOne01234"):
        self.rpc(page, "open", {"width": width, "token": token})
        time.sleep(1.5)

    def close(self, page):
        self.rpc(page, "close")

    def click(self, page, sel, **kw):
        return self.rpc(page, "click", sel, {"timeout": 8000}, **kw)

    def fill(self, page, sel, text):
        return self.rpc(page, "fill", sel, text)

    def press(self, page, key):
        return self.rpc(page, "keyboard.press", key)

    def eval(self, page, expr):
        return self.rpc(page, "eval", expr).get("v")

    def text(self, page):
        return self.eval(page, "document.body.innerText")

    def shot(self, page):
        return base64.b64decode(self.rpc(page, "shot")["png"])

    def log(self):
        return self.rpc("-", "log")["v"]

    def stop(self):
        try:
            if self.rd:
                subprocess.call(["ssh", "builder", "docker rm -f hostweb-pw-%d >/dev/null 2>&1; rm -rf %s" % (os.getpid(), self.rd)])
        finally:
            self.p.terminate()
