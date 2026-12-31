// T360 D13: a headless browser that stays open and is driven from outside, one call at a time (tests/hostweb/pwrig.py starts it in the Playwright container on the builder).
// node driver.js <base url of the host> <control port>
// POST /rpc {"page": "A", "fn": "click", "args": ["selector"]}  -> {"ok": true, "v": result}.  fn "document" {html, csp} serves that document at / in place of the application's page, "open" {width, token} makes a page with its own context (own storage), "shot" answers {png: base64},
// "eval" runs an expression in the page, "close" closes the page; every other fn is a method of the page, dotted names reach its members ("keyboard.press"). An argument
// {"__gen": {"name", "size"}} is a file made here (byte i = (i*7 + (i>>8)) & 255), {"__b64": "..."} a file sent. "log" answers what the pages wrote to their console.
const http = require('http')
const { chromium } = require('playwright')
const [base, port] = process.argv.slice(2)
const pages = {}, ctxs = {}, log = []
const fix = a => a && typeof a === 'object' && a.__gen ? { name: a.__gen.name, mimeType: 'application/octet-stream', buffer: Buffer.from(Uint8Array.from({ length: a.__gen.size }, (_, i) => (i * 7 + (i >> 8)) & 255)) }
  : a && typeof a === 'object' && a.__b64 ? { name: a.name || 'f.bin', mimeType: 'application/octet-stream', buffer: Buffer.from(a.__b64, 'base64') } : a
;(async () => {
  const b = await chromium.launch({ args: ['--no-sandbox'] })
  http.createServer((req, res) => {
    let body = ''
    req.on('data', d => body += d)
    req.on('end', async () => {
      let out
      try {
        const m = JSON.parse(body || '{}'), id = m.page, args = (m.args || []).map(fix)
        if (m.fn === 'log') out = { ok: true, v: log.splice(0) }
        else if (m.fn === 'open') {
          const o = args[0] || {}
          if (pages[id]) await ctxs[id].close()
          const c = ctxs[id] = await b.newContext({ viewport: { width: o.width || 1440, height: o.height || (o.width === 390 ? 844 : 1024) } })
          const p = pages[id] = await c.newPage()
          p.on('console', x => x.type() === 'error' && log.push(id + ' console: ' + x.text() + ' ' + (x.location()?.url || '')))
          p.on('pageerror', e => log.push(id + ' pageerror: ' + e.message))
          p.on('request', r => { const u = r.url(); if (!u.startsWith(base) && !u.startsWith('ws://' + base.slice(7)) && !u.startsWith('data:') && !u.startsWith('blob:')) log.push(id + ' EXTERNAL ' + u) })
          if (o.token) await c.addInitScript(t => localStorage.setItem('trx64-web-token', t), o.token)
          await p.goto(base + '/')
          out = { ok: true }
        } else if (m.fn === 'document') {                  // the page's document from this tree in place of the application's: {html (base64), csp}; the API stays the board's
          await pages[id].route(base + '/', r => r.fulfill({ status: 200, contentType: 'text/html; charset=utf-8', headers: { 'Content-Security-Policy': args[0].csp }, body: Buffer.from(args[0].html, 'base64') }))
          await pages[id].reload()
          out = { ok: true }
        } else if (m.fn === 'close') { await ctxs[id].close(); delete pages[id]; delete ctxs[id]; out = { ok: true } }
        else if (m.fn === 'shot') out = { ok: true, png: (await pages[id].screenshot({ fullPage: false })).toString('base64') }
        else if (m.fn === 'eval') out = { ok: true, v: await pages[id].evaluate(args[0]) }
        else {
          let t = pages[id]
          const parts = m.fn.split('.')
          for (const k of parts.slice(0, -1)) t = t[k]
          out = { ok: true, v: await t[parts[parts.length - 1]](...args) }
        }
      } catch (e) { out = { ok: false, err: String(e).split('\n')[0] } }
      const s = JSON.stringify(out === undefined ? { ok: true } : out)
      res.writeHead(200, { 'Content-Type': 'application/json', 'Content-Length': Buffer.byteLength(s) })
      res.end(s)
    })
  }).listen(+port, '127.0.0.1', () => console.log('driver ready'))
})()
