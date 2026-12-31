"""T360 D13: the page's browser (Playwright, in a throwaway container on the builder) driven from this Mac one call at a time, so that ONE page session stays open and is clicked.
The host (the mock, or ue2emu's network) is reached by the browser through an ssh reverse tunnel, the driver's control port by a forward tunnel; nothing is installed, the container is
removed with --rm: PW(port).stop() ends it.   pw = PW(<port of the host on this Mac>); pw.open("A", 1440, token); pw.click("A", "button[data-a=bnewcfg]"); png = pw.shot("A").
It uses ssh, so it refuses to start without HOSTWEB_SSH=1 in the environment (T377).
HOSTWEB_CONTAINER=1 instead: the Playwright image runs on this Mac with Apple's `container`; the browser reaches the host on this Mac's 127.0.0.1 through two small forwarders
(in the container 127.0.0.1:<port> -> the VM network's gateway, here the gateway -> 127.0.0.1:<port>), so the page's address and Host header stay 127.0.0.1:<port>. No ssh.
`HOSTWEB_CONTAINER=1 python3 tests/hostweb/pwrig.py <host port> <control port>` keeps one driver open for single calls from a shell (POST /rpc, see driver.js) until it is killed.
HOSTWEB_LOCAL=1 instead: the caller already runs inside the Playwright image (node and the module playwright, NODE_PATH), so the driver starts here and there is no ssh."""
import base64, json, os, random, signal, socket, subprocess, sys, threading, time, urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def forward(listen, target, tries=240):
    """A TCP forwarder in threads: listen (address, port) -> target. The address of the VM network exists only once a container runs, so the bind is tried for a while."""
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)

    def pump(a, b):
        try:
            while True:
                d = a.recv(65536)
                if not d:
                    break
                b.sendall(d)
        except OSError:
            pass
        for x in (a, b):
            try:
                x.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass

    def serve():
        for _ in range(tries):
            try:
                srv.bind(listen)
                break
            except OSError:
                time.sleep(0.5)
        srv.listen(16)
        while True:
            c, _a = srv.accept()
            try:
                t = socket.create_connection(target, timeout=20)
                t.settimeout(None)
            except OSError:
                c.close()
                continue
            for a, b in ((c, t), (t, c)):
                threading.Thread(target=pump, args=(a, b), daemon=True).start()

    threading.Thread(target=serve, daemon=True).start()


# inside the container: 127.0.0.1:<host port> -> the gateway's forwarder, and the published control port -> the driver (which listens on loopback only)
FWD_JS = """const n=require('net');const [hp,gw,gp,cp,dp]=process.argv.slice(1);const f=(l,a,h,p)=>n.createServer(c=>{const t=n.connect(+p,h);c.pipe(t).pipe(c);c.on('error',()=>t.destroy());t.on('error',()=>c.destroy())}).listen(+l,a);f(hp,'127.0.0.1',gw,gp);f(cp,'0.0.0.0','127.0.0.1',dp)"""


class PW:
    def __init__(self, host_port, builder_ctl=None, ctl=None):
        self.name = None
        if os.environ.get("HOSTWEB_CONTAINER") == "1":
            gw = json.loads(subprocess.check_output(["container", "network", "inspect", "default"]))[0]["status"]["ipv4Gateway"]
            self.host_port, self.cport, self.rd, self.name = host_port, ctl or free_port(), None, "hostweb-pw-%d" % os.getpid()
            gport, dport = free_port(), 29999
            inner = ("node -e \"$1\" %d %s %d %d %d & cp /w/driver.js /tmp/ && cd /tmp && npm i playwright@1.49.1 >/dev/null 2>&1 && NODE_PATH=/tmp/node_modules node driver.js http://127.0.0.1:%d %d"
                     % (host_port, gw, gport, self.cport, dport, host_port, dport))
            self.p = subprocess.Popen(["container", "run", "--rm", "--name", self.name, "-c", "4", "-m", "4g", "-e", "HOME=/tmp", "-p", "127.0.0.1:%d:%d" % (self.cport, self.cport), "-v", HERE + ":/w",
                                       "mcr.microsoft.com/playwright:v1.49.1-noble", "bash", "-c", inner, "bash", FWD_JS], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            forward((gw, gport), ("127.0.0.1", host_port))
            return self.wait()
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
            if self.name:
                subprocess.call(["container", "stop", self.name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if self.rd:
                subprocess.call(["ssh", "builder", "docker rm -f hostweb-pw-%d >/dev/null 2>&1; rm -rf %s" % (os.getpid(), self.rd)])
        finally:
            self.p.terminate()


if __name__ == "__main__":
    pw = PW(int(sys.argv[1]), ctl=int(sys.argv[2]))
    signal.signal(signal.SIGTERM, lambda *a: (pw.stop(), sys.exit(0)))
    print("driver on 127.0.0.1:%s" % sys.argv[2], flush=True)
    try:
        pw.p.wait()
    finally:
        pw.stop()
