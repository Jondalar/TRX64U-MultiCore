// The page's client of the host (T360 C): hello, the grant with a code on the board, the token kept in the browser, requests, uploads with progress and the WebSocket
// of the UI service with its reconnect. No DOM here; app.js is the view. States of `net.conn`: connecting, online, offline (nothing answers), away (a core runs: the host
// is not there, hello is answered by the core's own application or not at all after a start was ordered).
const KEY = 'trx64-web-token', SECRET = 'trx64-web-secret'
const store = {
  get: k => { try { return localStorage.getItem(k) || '' } catch (e) { return '' } },
  set: (k, v) => { try { localStorage.setItem(k, v) } catch (e) {} },
  del: k => { try { localStorage.removeItem(k) } catch (e) {} }
}
const subs = {}
export const on = (t, f) => (subs[t] ??= []).push(f)
const emit = (t, d) => (subs[t] || []).forEach(f => f(d))
export const net = { taken: false, conn: 'connecting', token: store.get(KEY), hello: null, starting: '', snap: null, grant: null }
window.__snap = () => net.snap                                       // the proof script (tests/hostweb) reads the board's state from the page's own WebSocket, not from a request of its own

function setConn(c) {
  if (net.conn === c) return
  const was = net.conn
  net.conn = c
  emit('conn', { was, now: c })
}

// The page never has more than ONE request on the way beside its WebSocket (the board has few connections, and one page is the rule): data, icons, downloads and uploads share this one queue. A connection the board
// refuses (its slots are taken for a moment) is tried again: one repeat after a short wait (a change that was read by the board is refused as stale the second time, never done twice).
let running = 0
const waiting = []
const slot = () => new Promise(go => { const run = () => { running++; go() }; running < 1 ? run() : waiting.push(run) })
export async function queued(fn) {
  await slot()
  try { return await fn() } finally { running--; const next = waiting.shift(); if (next) next() }
}
const sleep = ms => new Promise(f => setTimeout(f, ms))

export async function call(method, path, body) {
  if (net.taken) throw { status: -2, why: 'The page is open on another device.' }
  const h = {}
  if (net.token) h['X-Trx-Token'] = net.token
  if (body !== undefined && typeof body !== 'string' && !(body instanceof Blob)) { h['Content-Type'] = 'application/json'; body = JSON.stringify(body) }
  const tries = 2                                                    // one quiet repeat after a short wait: a refused or reset connection (the board's slots are taken for a moment) is no error of the page
  let r, t
  for (let i = 0; ; i++) {
    try {
      ;[r, t] = await queued(async () => { const x = await fetch(path, { method, headers: h, body }); return [x, await x.text()] })
      break
    } catch (e) {
      if (i + 1 >= tries) { probeSoon(); throw { status: 0, why: 'The host does not answer.' } }
      await sleep(400)
    }
  }
  if (net.conn !== 'online') setConn('online')
  if (r.status === 401) { forget(); throw { status: 401, why: 'Access is needed.' } }
  let j = {}
  try { j = t ? JSON.parse(t) : {} } catch (e) { j = { why: t.slice(0, 200) } }
  if (!r.ok) throw { status: r.status, why: j.why || j.reason || j.error || ('Error ' + r.status), ...j }
  return j
}
export const get = p => call('GET', p)
export const op = (item, args) => call('POST', '/v1/ui/intent', { do: 'op', item, args: args || {} })
export const answer = (q, choice) => call('POST', '/v1/ui/intent', { do: 'answer', q, choice })

const uploading = new Set()

// ONE page at a time (T360 D14, enforced by the host's WebSocket): when another browser opens the page the host says {"t":"taken"} and closes this socket. This page then stops: no
// reconnect, no probe, no request, a running upload is cancelled (the board removes its .part as for any cancel) and the view shows "The page is open on another device" with
// one button, "Use it here", which claims the page again (the other one is then told the same). A page that only lost its network is not told anything and reconnects as before.
function takenOver() {
  if (net.taken) return
  net.taken = true
  clearTimeout(probeTimer); clearTimeout(wsTimer)
  closeWs()
  uploading.forEach(x => x.abort())
  waiting.length = 0
  emit('taken')
}
export function useHere() {
  if (!net.taken) return
  net.taken = false
  wsDelay = 1000
  probe().then(() => { openWs(); emit('taken') })
}

// A file to the board, with progress (fetch has none). Rejects with {status, why}.
// The host is asked first (GET /v1/web/fs/check: the same rules as the PUT), so a refusal comes as an answer and not as a cut connection while the body is still sent.
export async function upload(path, file, progress, abort, overwrite) {
  await call('GET', '/v1/web/fs/check?path=' + encodeURIComponent(path) + '&size=' + file.size + (overwrite ? '&overwrite=1' : ''))
  return queued(() => new Promise((ok, fail) => {
    const x = new XMLHttpRequest()
    x.open('PUT', '/v1/web/fs/file?path=' + encodeURIComponent(path) + (overwrite ? '&overwrite=1' : ''))
    x.setRequestHeader('X-Trx-Token', net.token)
    x.upload.onprogress = e => progress && progress(e.loaded, e.total)
    uploading.add(x)
    x.onloadend = () => uploading.delete(x)
    x.onerror = () => fail({ status: 0, why: 'The connection was cut. The part of the file on the board is removed.' })
    x.onabort = () => fail({ status: -1, why: 'Cancelled.' })
    x.onload = () => {
      let j = {}
      try { j = JSON.parse(x.responseText) } catch (e) {}
      if (x.status >= 200 && x.status < 300) return ok(j)
      if (x.status === 401) forget()
      fail({ status: x.status, why: j.why || j.reason || ('Error ' + x.status) })
    }
    if (abort) abort.cancel = () => x.abort()
    x.send(file)
  }))
}

export const hasToken = () => !!net.token
function forget() { net.token = ''; store.del(KEY); closeWs(); emit('auth') }
export function revoke() { forget() }

// ---- hello and the grant ----------------------------------------------------------------------------------------
async function hello() {
  return queued(async () => (await fetch('/v1/ui/hello', { cache: 'no-store' })).json())
}
let probeTimer, misses = 0
export function probeSoon(ms = 1500) {
  clearTimeout(probeTimer)
  probeTimer = setTimeout(probe, ms)
}
export async function probe() {
  if (net.taken) return net.conn
  let h = null
  try { h = await hello() } catch (e) {}
  const was = net.conn
  if (!h) {
    misses++
    if (net.starting || net.conn === 'away') setConn('away')
    else if (misses >= 2) setConn('offline')
  } else {
    misses = 0
    net.hello = h
    if (h.app && h.app !== 'host') { setConn('away') }
    else if (net.conn === 'away' && net.starting === 'sent') { net.starting = 'left' ; setConn('away') }
    else { net.starting = ''; setConn('online'); if (net.token && !ws) openWs() }
    if (was !== net.conn || !net.token) emit('hello', h)
  }
  if (net.conn !== 'online') probeSoon(2500)
  return net.conn
}
export const starting = name => { net.starting = 'sent'; net.startName = name; probeSoon(2000) }

const alnum = n => Array.from(crypto.getRandomValues(new Uint8Array(n)), b => 'abcdefghjkmnpqrstuvwxyz23456789'[b % 31]).join('')

// Asks for the token. The board shows a code and waits for a yes; the secret is this browser's own. Calls on('grant') with {state: waiting|denied|granted|failed, code}.
let granting = false
export async function requestAccess() {
  if (granting) return
  granting = true
  let secret = store.get(SECRET)
  if (!secret) { secret = alnum(16); store.set(SECRET, secret) }
  const deadline = Date.now() + 75000
  try {
    for (;;) {
      let r, j = {}
      try { ;[r, j] = await queued(async () => { const x = await fetch('/v1/ui/grant', { method: 'POST', body: JSON.stringify({ secret }), headers: { 'Content-Type': 'application/json' } }); return [x, await x.json()] }) } catch (e) { net.grant = { state: 'failed', why: 'The host does not answer.' }; break }
      if (r.status === 200 && j.token) { net.token = j.token; store.set(KEY, j.token); store.del(SECRET); net.grant = { state: 'granted' }; break }
      if (r.status === 202) net.grant = { state: 'waiting', code: j.code || '' }
      else if (r.status === 403) { store.del(SECRET); net.grant = { state: 'denied' }; break }
      else { net.grant = { state: 'failed', why: j.why || j.error || ('Error ' + r.status) }; break }
      emit('grant', net.grant)
      if (Date.now() > deadline) { net.grant = { state: 'denied' }; break }
      await new Promise(f => setTimeout(f, 1500))
    }
  } finally { granting = false }
  emit('grant', net.grant)
  if (net.grant.state === 'granted') { openWs(); emit('auth') }
}

// ---- the socket of the UI service, with reconnect ---------------------------------------------------------------------
let ws, wsTimer, wsDelay = 1000
function closeWs() { clearTimeout(wsTimer); if (ws) { const w = ws; ws = null; w.onclose = null; w.close() } }
export function openWs() {
  if (ws || !net.token || net.taken) return
  const w = ws = new WebSocket('ws://' + location.host + '/v1/ui/ws?t=' + encodeURIComponent(net.token))
  w.onopen = () => { wsDelay = 1000 }
  w.onmessage = e => {
    let m
    try { m = JSON.parse(e.data) } catch (x) { return }
    if (m.t === 'snap') { net.snap = m; emit('snap', m) }
    else if (m.t === 'taken') takenOver()
    else if (m.t === 'ask' || m.t === 'closed' || m.t === 'job' || m.t === 'toast') emit(m.t, m)
    else if (m.t === 'resync') { w.close() }
  }
  w.onclose = () => {
    if (ws === w) ws = null
    probe().then(() => { clearTimeout(wsTimer); wsTimer = setTimeout(openWs, wsDelay); wsDelay = Math.min(wsDelay * 2, 8000) })
  }
}
