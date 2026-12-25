// The view of the host's web page (T360 C). What the board knows comes from client.js: /v1/web/* for lists, intents of the UI service for every change. The page keeps no
// copy of the menu that it treats as the truth: after every change and every revision the board announces it reads the list again.
import { net, on, call, get, op, answer, upload, requestAccess, revoke, probe, starting, openWs } from './client.js'
import * as P from './pages.js'

const $ = s => document.querySelector(s)
const esc = v => String(v ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c])
const pages = { F1: 'Boot Menu', F3: 'Files', F5: 'Download', F7: 'Edit Menu', F8: 'System' }
const S = { tab: 'F1', sel: '', search: '', expanded: false, menu: null, error: null, vols: null, vol: '', path: '', list: null, more: false, busy: 0, ups: [], snap: null, reg: null, set: null, roms: {}, regSel: '', regFilter: '', regRead: true, regOpen: false }
const dialog = $('dialog')
let timer, loading = 0

const btn = (a, label, n = '', cls = '', off = false) => `<button data-a="${a}" data-n="${esc(n)}" class="${cls}" ${off ? 'disabled' : ''}>${label}</button>`
const row = (label, value) => `<div class="row"><span>${label}</span>${value}</div>`
const size = n => n >= 1048576 ? (n / 1048576).toFixed(2) + ' MB' : n >= 1024 ? (n / 1024).toFixed(1) + ' KB' : n + ' B'
const entry = id => S.menu?.entries.find(e => e.id === id)
const index = id => S.menu?.entries.findIndex(e => e.id === id)

const H = { S, net, esc, btn, row, size, op, call, get, toast, fail, act, modal: (...a) => modal(...a), download: saveAs, after: () => refresh() }

// ---- icons: 32x32 RGB565 from the core's bundle, read once per file --------------------------------------------------
const icons = new Map()
let iconTimer
function wantIcon(e) {
  if (icons.has(e.file)) return
  icons.set(e.file, null)
  fetch('/v1/web/icon?id=' + encodeURIComponent(e.id), { headers: { 'X-Trx-Token': net.token } }).then(r => r.ok ? r.arrayBuffer() : null).then(b => {
    if (!b || b.byteLength !== 2048) return
    const v = new DataView(b), c = document.createElement('canvas')
    c.width = c.height = 32
    const x = c.getContext('2d'), img = x.createImageData(32, 32)
    for (let i = 0; i < 1024; i++) {
      const p = v.getUint16(2 * i, true)
      img.data.set([(p >> 11) * 255 / 31, ((p >> 5) & 63) * 255 / 63, (p & 31) * 255 / 31, 255], 4 * i)
    }
    x.putImageData(img, 0, 0)
    icons.set(e.file, c.toDataURL())
    clearTimeout(iconTimer); iconTimer = setTimeout(() => { if (!dialog.open && !S.drag) render() }, 200)
  }).catch(() => {})
}
const icon = e => { wantIcon(e); const u = icons.get(e.file); return u ? `<img alt="" src="${u}">` : '<span class="tag">COR</span>' }

function toast(text) {
  clearTimeout(timer); $('#toast').textContent = text
  timer = setTimeout(() => $('#toast').textContent = '', 4200)
}
const fail = e => toast(e.status === 0 ? 'The host does not answer.' : (e.why || 'Failed'))

// What an intent answered: r is taken, asked (a question is open at the board and here), refused, blocked, gone, busy or bad.
async function act(item, args, ok) {
  try {
    const r = await op(item, args)
    if (r.r === 'taken' || r.r === 'asked') { if (ok) toast(ok); await refresh(); return r }
    toast(r.why || ('Not done: ' + r.r))
    if (r.r === 'gone' || r.r === 'refused') await refresh()
  } catch (e) { fail(e) }
  return null
}

// ---- loading -------------------------------------------------------------------------------------------------------
async function refresh() {
  if (net.conn !== 'online' || !net.token) return
  const mine = ++loading
  try {
    if (S.tab === 'F1' || S.tab === 'F7') {
      S.menu = await get('/v1/web/menu')
      if (!entry(S.sel)) S.sel = S.menu.def && entry(S.menu.def) ? S.menu.def : S.menu.entries[0]?.id || ''
    }
    if (S.tab === 'F1') S.reg = await get('/v1/web/registry').catch(e => ({ error: true, why: e.why })), S.regOpen = true
    if (S.tab === 'F5') { S.reg = await get('/v1/web/registry' + (S.regRead ? '?read=1' : '')).catch(e => ({ error: true, why: e.why })); S.regRead = false; S.regOpen = true; poll() }
    if (S.tab === 'F8') {
      if (!S.vols) { S.vols = (await get('/v1/web/fs/volumes')).volumes; S.vol ||= S.vols[0]?.path || ''; S.path ||= S.vol }
      S.set = await get('/v1/web/settings')
    }
    if (S.tab === 'F3') {
      if (!S.vols) { S.vols = (await get('/v1/web/fs/volumes')).volumes; S.vol ||= S.vols[0]?.path || '' ; S.path ||= S.vol }
      if (S.path) S.list = await get('/v1/web/fs/list?path=' + encodeURIComponent(S.path) + '&n=100')
    }
    if (mine !== loading) return
    S.error = null
  } catch (e) {
    if (e.status === 401) return
    S.error = e
  }
  render()
}
let pollT
function poll() {                                               // the registry reads and downloads on their own: look again while it works
  clearTimeout(pollT)
  if (S.tab === 'F5' && (S.reg?.state === 'reading' || S.reg?.busy || (net.snap?.jobs || []).some(j => ['queued', 'running', 'asking'].includes(j.phase)))) pollT = setTimeout(refresh, 1500)
}
const later = (() => { let t; return () => { clearTimeout(t); t = setTimeout(refresh, 400) } })()

// ---- views ---------------------------------------------------------------------------------------------------------
const cfgLabel = e => e.configs + (e.configs === 1 ? ' config' : ' configs') + ' ▾'
function menuView() {
  const edit = S.tab === 'F7', m = S.menu
  const list = m.entries.filter(c => c.name.toLowerCase().includes(S.search.toLowerCase()))
  if (!list.some(c => c.id === S.sel)) S.sel = list[0]?.id || ''
  const n = entry(S.sel)
  const rows = list.map(c => {
    const i = index(c.id), st = c.state === 'ok' ? '<span class="ready">Ready</span>' : `<span class="${c.state === 'missing' ? 'warn' : ''}">${esc(c.state[0].toUpperCase() + c.state.slice(1))}</span>`
    return `<tr data-id="${esc(c.id)}" tabindex="0" class="${c.id === S.sel ? 'selected' : ''}">
 <td class="order">${edit ? '<span class="grip" title="Drag to reorder">⠿</span>' : ''}<small class="optional">${String(i + 1).padStart(2, '0')}</small></td>
 <td><div class="machine">${icon(c)}${esc(c.name)}${c.id === m.def ? '<span class="tag">Default</span>' : ''}</div></td>
 <td>${c.configs ? btn('configs', esc(cfgLabel(c)), c.id, 'cfg') : '<small>No config</small>'}</td><td class="meta optional">${esc(c.version || '—')}</td>
 <td class="optional statuscell">${st}</td>
 <td>${edit ? btn('up', '↑', c.id, 'start', i === 0) + btn('down', '↓', c.id, 'start', i === m.entries.length - 1) : btn('start', '▶ Start', c.id, 'start', !c.startable)}</td></tr>`
  }).join('')
  const aside = n ? `<aside class="${S.expanded ? 'expanded' : ''}">${btn('expand', (S.expanded ? '− ' : '+ ') + esc(n.name) + ' · Details', '', 'mobile-detail')}<div class="pic">${icon(n)}</div><section>
 <div class="label">Selected machine</div><h2>${esc(n.name)}</h2><div class="meta">${esc(n.path)}</div>
 ${row('Configs', n.configs ? btn('configs', esc(cfgLabel(n)), n.id, 'cfg') : '<small>No config</small>')}
 ${edit ? editor(n) : btn('start', '▶ Start machine', n.id, 'primary', !n.startable)}</section>
 <section>${P.regFacts(H, S.reg, n.file)}${wantRoms(n) || P.romFacts(H, S.roms[n.id])}</section>
 <section><div class="label">Power on</div>${row('Boot mode', edit ? `<select aria-label="Boot mode" id="boot">${['menu', 'auto', 'last'].map(x => `<option value="${x}" ${x === m.boot ? 'selected' : ''}>${x[0].toUpperCase() + x.slice(1)}</option>`).join('')}</select>` : esc(m.boot[0].toUpperCase() + m.boot.slice(1)))}
 <div class="meta">${m.boot === 'menu' ? 'Show the boot menu' : m.boot === 'last' ? 'Start the last machine' : m.def && entry(m.def) ? 'Start ' + esc(entry(m.def).name) : 'No default selected'}</div></section></aside>` : ''
  return `<div class="layout"><div class="panel"><table><thead><tr><th>#</th><th>Machine</th><th>Config</th><th class="optional">Registry</th><th class="optional">Status</th><th>Action</th></tr></thead><tbody>${rows}</tbody></table>
 ${!m.entries.length ? '<section>The boot menu is empty. Add a core on the board with F5 or F7.</section>' : !list.length ? '<section>No matching machines.</section>' : ''}</div>${aside}</div>`
}
function wantRoms(n) {
  if (!(n.id in S.roms)) { S.roms[n.id] = null; get('/v1/web/roms?id=' + encodeURIComponent(n.id)).catch(e => ({ error: true, why: e.why })).then(x => { S.roms[n.id] = x; if (!dialog.open) render() }) }
  return ''
}
function editor(n) {
  const i = index(n.id)
  return `<div class="tools">${btn('rename', 'Rename', n.id)}${btn('up', '↑ Up', n.id, '', i <= 0)}${btn('down', '↓ Down', n.id, '', i === S.menu.entries.length - 1)}</div>
 <div class="tools">${btn('default', S.menu.def === n.id ? 'Clear default' : 'Set as default', n.id)}${btn('remove', 'Remove', n.id, 'warn')}</div>`
}

function filesView() {
  const crumbs = S.path.split('/').filter(Boolean)
  const nav = `<section class="meta">${crumbs.map((c, i) => btn('cd', esc(c), '/' + crumbs.slice(0, i + 1).join('/'), 'plain')).join(' / ') || '/'}</section>`
  const L = S.list
  const items = L ? L.items.map(f => {
    const p = S.path.replace(/\/$/, '') + '/' + f.n
    return `<div class="row pad"><span>${f.dir ? btn('cd', '📁 ' + esc(f.n), p, 'plain') : esc(f.n) + ' <small>' + size(f.size) + '</small>'}</span><div class="tools">
 ${f.dir ? '' : btn('get', 'Download', p, 'start')}${/\.(cor|cfw|ue2)$/i.test(f.n) ? btn('addmenu', 'Add to boot menu', p, 'start') : ''}
 ${btn('rename', 'Rename', p, 'start')}${btn('copy', 'Copy', p, 'start')}${btn('move', 'Move', p, 'start')}${btn('delete', 'Delete', p, 'start warn')}</div></div>`
  }).join('') : ''
  const ups = S.ups.map(u => `<div class="row pad"><span>${esc(u.name)}</span><span class="meta">${u.err ? esc(u.err) : u.done ? 'Done' : Math.floor(100 * u.sent / Math.max(1, u.total)) + ' %'}</span></div>`).join('')
  return `<div class="drop">Drop files here to upload to ${esc(S.path || '/')} or <button data-a="upload">Choose files</button><input id="upload" type="file" multiple hidden></div>
 ${ups ? `<div class="panel">${ups}</div><p></p>` : ''}
 <div class="panel">${nav}${items || (L ? '<section>No files here.</section>' : '')}
 ${L && L.items.length < L.total ? `<section>${btn('more', 'Load more (' + (L.total - L.items.length) + ' left)')}</section>` : ''}</div>
 <p><button data-a="mkdir">+ New folder</button></p>`
}

function banner() {
  const s = net.snap, d = s?.dialog, jobs = (s?.jobs || []).filter(j => j.phase < 3 || j.phase === 'running' || ['queued', 'running', 'asking'].includes(j.phase))
  let h = ''
  if (d) h += `<section class="panel q" role="alert"><b>${esc(d.text)}</b><div class="tools">${btn('yes', 'Yes', d.q, d.destructive ? 'warn' : 'primary')}${btn('no', 'No', d.q)}</div></section>`
  for (const j of jobs) {
    h += `<section class="panel q"><span>${esc(j.title || j.kind)} · ${esc(j.step || j.phase)}</span> <progress ${j.total ? `value="${j.done}" max="${j.total}"` : ''}></progress>${j.cancelable ? btn('cancel', 'Cancel', j.id, 'start') : ''}</section>`
  }
  return h
}

function stateView() {
  const g = net.grant
  if (net.conn === 'offline') return `<section class="panel"><h2>Host unreachable. Check power and the network, then retry.</h2><p>${btn('retry', 'Retry', '', 'start')}</p></section>`
  if (net.conn === 'away') {
    return `<section class="panel"><h2>${net.startName ? esc(net.startName) + ' runs.' : 'A core runs.'} The host is away.</h2><p>The core has its own page at this address. This page comes back by itself when the host is back (power cycle, or F8 on the board).</p><p><a href="/">Open the core's page →</a></p></section>`
  }
  if (net.conn === 'connecting') return '<section class="panel"><h2>Connecting…</h2></section>'
  if (!net.token) {
    const h = net.hello
    if (h && !h.grant && !h.asks && h.grant === false) return '<section class="panel"><h2>Access is not possible: the host keeps its token elsewhere.</h2></section>'
    if (g?.state === 'waiting') return `<section class="panel"><h2>Waiting for the board.</h2><p>Confirm code <b>${esc(g.code)}</b> at the board: RETURN allows, any other key refuses.</p></section>`
    return `<section class="panel"><h2>Access required. Request access and confirm on the board.</h2>${g?.state === 'denied' ? '<p class="warn">The board said no, or nobody answered in time.</p>' : g?.state === 'failed' ? `<p class="warn">${esc(g.why)}</p>` : ''}<p>${btn('grant', 'Request access', '', 'primary')}</p></section>`
  }
  return ''
}

function render() {
  if (dialog.open) return
  $('#host').textContent = net.hello ? ['C64 Ultimate', net.hello.version].filter(Boolean).join(' · ') : ''
  $('#conn').textContent = { online: net.token ? 'Connected' : 'No access', offline: 'Offline', away: 'Host away', connecting: 'Connecting' }[net.conn]
  $('nav').innerHTML = Object.entries(pages).map(([k, v]) => btn('tab', `<kbd>${k}</kbd>${v}`, k, S.tab === k ? 'active' : '')).join('')
  const st = stateView()
  if (st) { $('main').innerHTML = st; return }
  let body
  if (S.error) {
    const e = S.error, media = e.status === 503 || e.status === 507
    body = `<section class="panel"><h2>${media ? esc(e.why || 'The medium is not there.') : e.status === 404 ? 'This host does not offer this yet.' : esc(e.why || 'Something went wrong.')}</h2><p>${media ? 'Reinsert it, then ' : ''}${btn('retry', 'Refresh', '', 'start')}</p></section>`
  } else if (S.tab === 'F1' || S.tab === 'F7') body = S.menu ? menuView() : '<section class="panel"><h2>Loading…</h2></section>'
  else if (S.tab === 'F3') body = S.vols ? filesView() : '<section class="panel"><h2>Loading…</h2></section>'
  else if (S.tab === 'F5') body = P.regView(H)
  else if (S.tab === 'F8') body = P.sysView(H)
  const count = S.menu && (S.tab === 'F1' || S.tab === 'F7') ? S.menu.entries.length + ' / 256' : ''
  const find = S.tab === 'F1' || S.tab === 'F7' ? `<input type="search" placeholder="Search machines" aria-label="Search machines" id="search" value="${esc(S.search)}">` : S.tab === 'F5' && S.reg?.state === 'list' ? `<input type="search" placeholder="Search cores" aria-label="Search cores" id="search" value="${esc(S.search)}">${P.regTools(H)}` : ''
  const extra = S.tab === 'F3' && S.vols ? `<select aria-label="Drive" id="drive">${S.vols.map(x => `<option value="${esc(x.path)}" ${x.path === S.vol ? 'selected' : ''}>${esc(x.name)}</option>`).join('')}</select>` : ''
  $('main').innerHTML = banner() + `<div class="heading"><h1>${pages[S.tab]}<small>${count}</small></h1><div class="tools">${find}${extra}</div></div>` + body
}

// ---- dialogs -----------------------------------------------------------------------------------------------------
function modal(heading, body, okLabel, done) {
  dialog.innerHTML = `<form><h2>${esc(heading)}</h2>${body}<div class="tools"><button type="button" data-a="close">Cancel</button><button class="primary">${okLabel}</button></div></form>`
  dialog.querySelector('form').onsubmit = e => { e.preventDefault(); const f = dialog.querySelector('input'); const v = f ? f.value : ''; dialog.close(); done(v) }
  dialog.showModal()
  dialog.querySelector('input')?.focus()
}
dialog.addEventListener('close', () => { dialog.className = ''; render() })

function startWith(n) {
  dialog.className = 'manager'
  dialog.innerHTML = `<h2>Start ${esc(n.name)} with</h2>${row('Its auto config, or none if it has none', btn('once', '▶ Start', n.id + '\nauto', 'start'))}
 ${row('No config, for this start only', btn('once', '▶ Start', n.id + '\nnone', 'start'))}
 <p class="meta">The auto config is not changed. Named configs are listed on the board (F7).</p><div class="tools">${btn('close', 'Cancel')}</div>`
  dialog.showModal()
}

async function start(n, cfg) {
  const args = { id: n.id, rev: S.menu.rev }
  if (cfg !== undefined) args.config = cfg || null           // null: no config at all, once; the auto config is never touched
  const r = await act('web.menu.start', args)
  if (r) { toast('Starting ' + n.name + '…'); starting(n.name) }
}

async function move(id, target, after) {
  const r = await act('web.menu.move', { id, [after ? 'after' : 'before']: target, rev: S.menu.rev })
  if (r) toast('Moved')
}

// ---- actions -------------------------------------------------------------------------------------------------------
const base = p => p.slice(p.lastIndexOf('/') + 1)
const dir = p => p.slice(0, p.lastIndexOf('/')) || '/'
function action(a, n, el) {
  const e = entry(n)
  switch (a) {
    case 'tab': return go(n)
    case 'close': dialog.close(); return
    case 'retry': probe().then(refresh); return
    case 'grant': return requestAccess()
    case 'expand': S.expanded = !S.expanded; return render()
    case 'yes': case 'no': return answer(n, a).catch(fail)
    case 'cancel': return call('POST', '/v1/ui/intent', { do: 'cancel', job: n }).catch(fail)
    case 'start': S.sel = n; return start(e)
    case 'configs': S.sel = n; return startWith(e)
    case 'once': { dialog.close(); const [id, c] = n.split('\n'); return start(entry(id), c === 'auto' ? undefined : '') }
    case 'up': case 'down': { const i = index(n), t = S.menu.entries[i + (a === 'up' ? -1 : 1)]; if (t) { S.sel = n; return move(n, t.id, a === 'down') } return }
    case 'rename': if (e) return modal('Rename machine', `<input aria-label="Machine name" required maxlength="47" pattern="[^|]+" value="${esc(e.name)}">`, 'Save', v => v.trim() && act('web.menu.rename', { id: n, name: v.trim(), rev: S.menu.rev }, 'Name saved'))
      return modal('Rename ' + base(n), `<input aria-label="New name" required maxlength="255" value="${esc(base(n))}">`, 'Rename', v => v.trim() && act('web.fs.rename', { path: n, name: v.trim() }, 'Renamed'))
    case 'remove': return modal('Remove from menu?', `<p>${esc(e.name)}</p><p>The file stays on the drive.</p>`, 'Remove', () => act('web.menu.remove', { id: n, rev: S.menu.rev }))
    case 'default': return act('web.menu.default', { id: S.menu.def === n ? '' : n, rev: S.menu.rev }, S.menu.def === n ? 'Default cleared' : 'Default set')
    case 'cd': S.path = n; S.list = null; return refresh()
    case 'more': return more()
    case 'mkdir': return modal('New folder', '<input aria-label="Folder name" required maxlength="255">', 'Create', v => v.trim() && act('web.fs.mkdir', { path: S.path.replace(/\/$/, '') + '/' + v.trim() }, 'Folder created'))
    case 'copy': case 'move': return modal((a === 'copy' ? 'Copy ' : 'Move ') + base(n), '<input aria-label="Target folder" required value="' + esc(S.path) + '"><p class="meta">The folder to put it in: a drive and folders as in the list.</p>', a === 'copy' ? 'Copy' : 'Move', v => v.trim() && transfer(a, n, v.trim()))
    case 'delete': return modal('Delete ' + base(n) + '?', '<p>The question also shows on the board; either answer closes it.</p>', 'Delete', () => act('web.fs.delete', { path: n }, 'Waiting for your answer'))
    case 'get': return download(n)
    case 'upload': return $('#upload').click()
    case 'addmenu': return act('web.menu.add', { path: n }, 'Adding to the boot menu…')
    case 'regread': S.regRead = true; S.reg = null; render(); return refresh()
    case 'reginstall': case 'regdown': case 'regremove': case 'regall': return P.regAct(H, a, n)
    case 'report': case 'powercycle': case 'poweroff': case 'revoke': case 'setgo': case 'setval': case 'hostupdate': return P.sysAct(H, a, n)
  }
}
function go(t, n) {
  if (t === 'F7' && S.tab === 'F1') { /* keep the selection */ }
  if (S.regOpen && t !== 'F1' && t !== 'F5') { op('web.reg.close', {}).catch(() => {}); S.regOpen = false; S.reg = null }
  S.tab = t; S.search = ''; S.error = null; if (!(t === 'F1' || t === 'F7')) S.expanded = false
  render(); refresh(); window.scrollTo(0, 0)
}
async function transfer(a, path, to, replace) {
  const r = await op('web.fs.' + a, replace ? { path, to, replace: true } : { path, to }).catch(fail)
  if (!r) return
  if (r.r === 'taken') { toast(a === 'copy' ? 'Copying…' : 'Moving…'); return refresh() }
  if (r.r === 'refused' && /^exists/.test(r.why || '')) return modal('Replace ' + base(path) + '?', '<p>A file of this name is in the target folder. It is replaced only after the new one is complete.</p>', 'Replace', () => transfer(a, path, to, true))
  toast(r.why || ('Not done: ' + r.r))
}
async function more() {
  const L = S.list
  try {
    const x = await get('/v1/web/fs/list?path=' + encodeURIComponent(S.path) + '&after=' + encodeURIComponent(L.items[L.items.length - 1].n) + (L.items[L.items.length - 1].dir ? '&adir=1' : '') + '&n=100')
    L.items = L.items.concat(x.items); L.total = x.total; render()
  } catch (e) { fail(e) }
}
async function saveAs(url, name) {
  try {
    const r = await fetch(url, { headers: { 'X-Trx-Token': net.token } })
    if (!r.ok) throw { status: r.status, why: 'The host refused the download (' + r.status + ').' }
    const b = await r.blob(), a = document.createElement('a')
    a.href = URL.createObjectURL(b); a.download = name; a.click()
    setTimeout(() => URL.revokeObjectURL(a.href), 30000)
  } catch (e) { fail(e) }
}
const download = p => saveAs('/v1/web/fs/file?path=' + encodeURIComponent(p), base(p))
async function hostUpdate(f) {                                    // the .txu goes to a drive of the board, then the host's own update flow runs and asks at the board
  const vol = S.vols?.find(v => !/flash/i.test(v.name))?.path
  if (!vol) return toast('No drive for the update file.')
  const dir = vol + '/txu', target = dir + '/' + f.name
  await op('web.fs.mkdir', { path: dir }).catch(() => {})
  const u = { name: f.name, sent: 0, total: f.size }; S.ups.push(u); render()
  try { await upload(target, f, (a, b) => { u.sent = a; u.total = b; render() }, null, true); u.done = true; render() } catch (e) { u.err = e.why; render(); return }
  act('web.sys.update', { path: target }, 'The board asks before it writes')
}
async function uploads(files) {
  for (const f of files) {
    const u = { name: f.name, sent: 0, total: f.size }, target = S.path.replace(/\/$/, '') + '/' + f.name
    S.ups.push(u); render()
    let over = false
    for (;;) {
      try { await upload(target, f, (a, b) => { u.sent = a; u.total = b; render() }, null, over); u.done = true; break } catch (e) {
        if (e.status === 409 && !over && await new Promise(ok => { modal('Replace ' + f.name + '?', '<p>A file of this name is on the drive.</p>', 'Replace', () => ok(true)); dialog.addEventListener('close', () => ok(false), { once: true }) })) { over = true; continue }
        u.err = e.status === 409 ? 'Kept the file on the board.' : e.status === 507 ? 'The medium is full.' : e.status === 413 ? 'Too large for this folder.' : e.why
        break
      }
    }
    render()
  }
  refresh()
}

// ---- events ----------------------------------------------------------------------------------------------------
document.onclick = e => {
  const b = e.target.closest('button[data-a]'), r = e.target.closest('tr[data-id]'), g = e.target.closest('tr[data-reg]')
  if (b) return action(b.dataset.a, b.dataset.n, b)
  if (g) { S.regSel = g.dataset.reg; S.expanded = true; render(); if (innerWidth <= 980) $('aside')?.scrollIntoView({ block: 'nearest' }); return }
  if (r) { S.sel = r.dataset.id; S.expanded = true; render(); if (innerWidth <= 980) $('aside')?.scrollIntoView({ block: 'nearest' }) }
}
document.oninput = e => {
  if (e.target.id !== 'search') return
  S.search = e.target.value; const pos = e.target.selectionStart; render(); $('#search').focus(); $('#search').setSelectionRange(pos, pos)
}
document.onchange = e => {
  const { id, value } = e.target
  if (id === 'upload') return uploads([...e.target.files])
  if (id === 'txu') return e.target.files[0] && hostUpdate(e.target.files[0])
  if (id === 'regfilter') { S.regFilter = value; return render() }
  if (id === 'drive') { S.vol = S.path = value; S.list = null; return refresh() }
  if (id === 'boot') act('web.menu.boot', { mode: value, rev: S.menu.rev }, 'Power on: ' + value)
}
document.onkeydown = e => {
  if (dialog.open) return
  if (e.key in pages) { e.preventDefault(); return go(e.key) }
  if (e.target.closest('input,select,button,textarea')) return
  const rows = [...document.querySelectorAll('tr[data-id]')]
  if (!rows.length) return
  const i = rows.findIndex(r => r.dataset.id === S.sel)
  if (e.key === 'Enter' && e.target.closest('tr')) { action(S.tab === 'F7' ? 'configs' : 'start', e.target.closest('tr').dataset.id); return }
  if (e.key === ' ' && e.target.closest('tr')) { e.preventDefault(); e.target.closest('tr').click(); return }
  if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
    e.preventDefault(); const r = rows[i + (e.key === 'ArrowDown' ? 1 : -1)]
    if (r) { S.sel = r.dataset.id; render(); $('tr.selected')?.focus() }
  }
}
for (const type of ['dragover', 'dragleave', 'drop']) document.addEventListener(type, e => {
  const zone = e.target.closest?.('.drop')
  if (!zone) return
  e.preventDefault(); zone.classList.toggle('over', type === 'dragover')
  if (type === 'drop') uploads([...e.dataTransfer.files])
})

// One move per drop: the handle is captured by the pointer (also on touch); the insertion edge is local, the host gets the move once, on release, with the list's revision.
{
  let drag
  const clear = () => { document.querySelectorAll('.moving,.before,.after').forEach(r => r.classList.remove('moving', 'before', 'after')); drag = null; S.drag = false }
  document.addEventListener('pointerdown', e => {
    const h = e.target.closest('.grip')
    if (!h || e.button !== 0 || drag) return
    h.setPointerCapture(e.pointerId); drag = { id: e.pointerId, source: h.closest('tr') }; S.drag = true; drag.source.classList.add('moving')
  })
  document.addEventListener('pointermove', e => {
    if (!drag || drag.id !== e.pointerId) return
    const t = document.elementFromPoint(e.clientX, e.clientY)?.closest('tr[data-id]')
    drag.target?.classList.remove('before', 'after'); drag.target = null
    if (e.clientY < 45 || e.clientY > innerHeight - 45) window.scrollBy(0, e.clientY < 45 ? -24 : 24)
    if (!t || t === drag.source) return
    drag.target = t
    const b = t.getBoundingClientRect(); drag.after = e.clientY >= b.top + b.height / 2
    t.classList.add(drag.after ? 'after' : 'before')
  })
  document.addEventListener('pointerup', e => {
    if (!drag || e.pointerId !== drag.id) return
    const { source, target, after } = drag
    clear()
    if (target) { S.sel = source.dataset.id; move(source.dataset.id, target.dataset.id, after) }
  })
  document.addEventListener('pointercancel', clear)
  document.addEventListener('keydown', e => { if (e.key === 'Escape') clear() })
}

// ---- the client's events -------------------------------------------------------------------------------------------
let lastRev = 0
on('conn', ({ was, now }) => { if (now === 'online') { if (was === 'away') toast('The host is back.'); refresh() } render() })
on('hello', () => render())
on('auth', () => { S.menu = S.vols = S.list = null; if (net.token) refresh(); render() })
on('grant', () => render())
on('snap', m => { if (!dialog.open && m.rev !== lastRev) { lastRev = m.rev; later() } render(); poll() })
on('toast', m => toast(m.text))
on('closed', () => later())
document.addEventListener('visibilitychange', () => { if (!document.hidden) probe() })

await probe()
if (net.token) { openWs(); refresh() } else render()
