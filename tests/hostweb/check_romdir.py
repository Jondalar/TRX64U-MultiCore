#!/usr/bin/env python3
"""T414 D9 (S13): the web page against mock_host.py in a headless Firefox with a profile of its own: the file browser's `Set as ROM folder` sends roms.folder, Cores and ROMs
shows the folder. By hand only: python3 tests/hostweb/check_romdir.py [out dir]. Needs node >= 22 and Firefox (FIREFOX=<binary>). Exit 0 = both seen."""
import json
import os
import subprocess
import sys
import tempfile
import threading
import time
from http.server import ThreadingHTTPServer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv, OUT = sys.argv[:1], (sys.argv[1] if len(sys.argv) > 1 else tempfile.mkdtemp())
import mock_host as M  # noqa: E402

# the mock does not know the ROM folder: the operation and the head row, as host/app/lib/hostops.cc and host_core_cm.cc (hc_cm_head) make them
plain_do_op = M.do_op


def do_op(item, a):
    if item == "roms.folder":
        M.B["ops"].append([item, a])
        rows, ops, lines = M.SUBS["settings/cores"]
        M.SUBS["settings/cores"] = ([("settings.cores.head", "info", "Cores with ROM needs", "ROM folder: " + a["path"], "")], ops, lines)
        return M.ok()
    return plain_do_op(item, a)


M.do_op = do_op

JS = r"""
const [ws_url, base, token, out] = process.argv.slice(2)
const fs = require('fs')
const ws = new WebSocket(ws_url), wait = ms => new Promise(r => setTimeout(r, ms))
let n = 0; const open = {}
ws.onmessage = e => { const m = JSON.parse(e.data); if (open[m.id]) { open[m.id](m); delete open[m.id] } }
const cmd = (method, params) => new Promise((res, rej) => { open[++n] = m => m.type === 'error' ? rej(new Error(method + ': ' + m.message)) : res(m.result); ws.send(JSON.stringify({ id: n, method, params })) })
ws.onopen = async () => {
  try {
    await cmd('session.new', { capabilities: {} })
    const context = (await cmd('browsingContext.getTree', {})).contexts[0].context
    const js = async x => { const r = await cmd('script.evaluate', { expression: x, target: { context }, awaitPromise: true }); if (r.type === 'exception') throw new Error(r.exceptionDetails.text); return r.result.value }
    const until = async (x, what) => { for (let i = 0; i < 50; i++) { if (await js(x)) return; await wait(100) } throw new Error('not seen: ' + what + '\n' + await js('document.body.innerText')) }
    const shot = async name => fs.writeFileSync(out + '/' + name, Buffer.from((await cmd('browsingContext.captureScreenshot', { context })).data, 'base64'))
    const go = target => js(`fetch('/v1/ui/intent', { method: 'POST', headers: { 'X-Trx-Token': '${token}' }, body: JSON.stringify({ do: 'open', target: '${target}' }) }).then(() => 1)`)
    await cmd('browsingContext.setViewport', { context, viewport: { width: 1280, height: 900 } })
    await cmd('browsingContext.navigate', { context, url: base, wait: 'complete' })
    await js(`localStorage.setItem('trx64-web-token', '${token}')`)
    await cmd('browsingContext.navigate', { context, url: base, wait: 'complete' })
    await wait(1000)
    await go('browse:/SD/roms')
    await until(`!!document.querySelector('[data-a=setrom]')`, 'the button Set as ROM folder')
    await shot('web-1-file-browser.png')
    await js(`document.querySelector('[data-a=setrom]').click()`)
    await wait(700)
    await go('settings/cores')
    await until(`document.body.innerText.includes('ROM folder: /SD/roms')`, 'the folder on Cores and ROMs')
    await shot('web-2-cores-and-roms.png')
    await go('browse:/')
    await until(`!!document.querySelector('[data-a=clearrom]')`, 'the button Clear ROM folder')
    await js(`document.querySelector('[data-a=clearrom]').click()`)
    await until(`!document.querySelector('[data-a=clearrom]')`, 'the button gone: no ROM folder')
    console.log('page: ok')
    process.exit(0)
  } catch (e) { console.log(String(e.message || e)); process.exit(1) }
}
"""


def main():
    os.makedirs(OUT, exist_ok=True)
    srv = ThreadingHTTPServer(("127.0.0.1", 0), M.H)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    profile = tempfile.mkdtemp()
    ff = os.environ.get("FIREFOX", "/Applications/Firefox.app/Contents/MacOS/firefox")
    p = subprocess.Popen([ff, "--headless", "--no-remote", "--profile", profile, "--remote-debugging-port", "0"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        url = None
        end = time.time() + 40
        while not url and time.time() < end:
            line = p.stdout.readline()
            if "WebDriver BiDi listening on " in line:
                url = line.split("listening on ", 1)[1].strip() + "/session"
        if not url:
            sys.exit("Firefox did not come up")
        js = os.path.join(profile, "drive.js")
        with open(js, "w") as f:
            f.write(JS)
        rc = subprocess.call(["node", js, url, "http://127.0.0.1:%d/" % srv.server_port, M.TOKEN, OUT], timeout=90)
        sent = [o for o in M.B["ops"] if o[0] == "roms.folder"]
        print("sent: %s" % json.dumps(sent))
        return 0 if rc == 0 and sent == [["roms.folder", {"path": "/SD/roms"}]] else 1
    finally:
        p.terminate()


if __name__ == "__main__":
    rc = main()
    print("pictures in %s" % OUT)
    sys.exit(rc)
