// The view of the host's web page (T360 C). What the board knows comes from client.js: /v1/list/<name> for lists, the operations every client calls for every change (T389 D5:
// only the cursor, the tabs and the screens are the board's intents, and the answers to what it asks). The page keeps no
// copy of the menu that it treats as the truth: after every change and every revision the board announces it reads the list again.
import { net, on, useHere, call, get, op, answer, upload, signIn, keyView, probe, starting, openWs, queued } from './client.js'
import * as P from './pages.js'

const $ = s => document.querySelector(s)
const esc = v => String(v ?? '').replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c])
const pages = { F1: 'Boot Menu', F3: 'Files', F5: 'Download', F7: 'Edit Menu', F8: 'System' }
// T324 D16: the page Apps is there while the host's `areas` have it; its title is the host's
const appsArea = () => (net.snap?.areas || []).find(a => a.id === 'apps')
const tabsNow = () => { const a = appsArea(); if (!a) return pages; const { F1, F3, F5, F7, F8 } = pages; return { F1, F3, F5, F6: a.title, F7, F8 } }
const S = { sysTab: 0, apps: null, tab: 'F1', sel: '', search: '', expanded: false, menu: null, error: null, vols: null, vol: '', path: '', list: null, more: false, busy: 0, ups: [], snap: null, reg: null, set: null, roms: {}, regSel: '', regFilter: '' }
const dialog = $('dialog')
let timer, loading = 0

const btn = (a, label, n = '', cls = '', off = false) => `<button data-a="${a}" data-n="${esc(n)}" class="${cls}" ${off ? 'disabled' : ''}>${label}</button>`
const row = (label, value) => `<div class="row"><span>${label}</span>${value}</div>`
const size = n => n >= 1048576 ? (n / 1048576).toFixed(2) + ' MB' : n >= 1024 ? (n / 1024).toFixed(1) + ' KB' : n + ' B'
const entry = id => S.menu?.entries.find(e => e.id === id)
const index = id => S.menu?.entries.findIndex(e => e.id === id)

const H = { S, net, esc, btn, row, size, op, call, get, toast, fail, act, modal: (...a) => modal(...a), sheet: (...a) => sheet(...a), ask: (...a) => ask(...a), pick: v => pickFor(v), download: saveAs, after: () => refresh(), render: () => render(), board: (...a) => board(...a) }

// ---- icons: 32x32 RGB565 from the core's bundle, read once per file --------------------------------------------------
const icons = new Map()
let iconTimer
function wantIcon(e) {
  if (icons.has(e.file)) return
  icons.set(e.file, null)
  queued(async () => { const r = await fetch('/v1/web/icon?id=' + encodeURIComponent(e.id), { headers: { 'X-Trx-Token': net.token } }); return r.ok ? r.arrayBuffer() : null }).then(b => {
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

// What the open dialog or a panel of the page says already is not said a second time below it.
const shown = text => [...document.querySelectorAll('#bd[open],main .q,main .note')].some(p => p.textContent.includes(text))
const quietToast = () => { const t = $('#toast').textContent; if (t && (net.snap?.dialog || shown(t))) $('#toast').textContent = '' }
// A note that the board shows too ("Reading cores ...", "Config made") lives as long as the board's own: it is bound to the snapshot's status text and goes, or is replaced, when the
// board's note goes or changes. A note the board never showed (a refusal, "Saved") keeps its 4 s.
let toastText = '', toastBound = false
function toast(text) {
  clearTimeout(timer); $('#toast').textContent = text && shown(text) ? '' : text
  toastText = text || ''; toastBound = !!text && net.snap?.status?.text === text
  timer = setTimeout(() => { $('#toast').textContent = ''; toastText = '' }, 4200)
}
function followNote(m) {
  if (!toastText) return
  const t = m.status?.text || ''
  if (!toastBound) { toastBound = t === toastText; return }
  if (t !== toastText) { clearTimeout(timer); $('#toast').textContent = ''; toastText = ''; toastBound = false }
}
const tone = (t, none) => t >= 5 ? 'warn' : t === 4 ? 'warn' : t === 3 ? 'ok' : t === 2 ? 'meta' : none          // HcTone of the board: 3 ok (the board's cyan), 4 warn, 5 bad
function fail(e) { toast(e.status === 0 ? 'The host does not answer.' : (e.why || 'Failed')) }       // a declaration: the helper object H at the top names it before this line runs

// What an intent answered: r is taken, asked (a question is open at the board and here), refused, blocked, gone, busy or bad.
async function act(item, args, ok) {
  try {
    const r = await op(item, args)
    if (ok) toast(ok)
    else if (r?.r === 'taken' && r.why) toast(r.why)
    follow(item)
    return r
  } catch (e) { notDone(e) }
  return null
}
// GET /v1/list/<name>, every part of it: the members beside the items and all items
async function list(name, query = '') {
  let from = 0, all = null
  do {
    const x = await get('/v1/list/' + name + '?' + query + (from ? '&from=' + from : ''))
    all = all ? { ...x, items: all.items.concat(x.items) } : x
    from = x.next
  } while (from)
  return all
}
const q = v => encodeURIComponent(v)
// one line of text, or several (`fields`: [label, value, type])
function ask(heading, fields, okLabel, done) {
  modal(heading, fields.map(([l, v, t]) => `<label>${esc(l)}<input type="${t || 'text'}" aria-label="${esc(l)}" value="${esc(v)}"></label>`).join(''), okLabel, (_, all) => done(...all))
}
// The board refused an intent, or nobody knows whether it got it: what the page showed in advance is dropped and the board's state is shown at once. A row the board does not know (gone) or a
// refusal of its content means that the page's list is old: it is read again.
function notDone(e) {
  fail(e)
  pendTab = pendSel = null
  syncBoard(); S.tabChanged = false; render()
  if (e.r === 'gone' || e.r === 'refused') refresh()
}
// An answer that never comes (or a state that never follows) does not leave the page on a row or a tab the board is not on.
let settleT
function settleLater() { clearTimeout(settleT); settleT = setTimeout(() => { if (pendTab || pendSel) { pendTab = pendSel = null; syncBoard(); render() } }, 3100) }

// The board applies a change a moment after it answered. The page does not read the list at once (it would see the old one): it waits for the new revision, which comes as an event of the
// service (snap) or is seen by looking again, and gives up after six seconds with a plain read. A change of the menu is known by the list's own revision.
let waitFor = null, followT
function follow(item) {
  clearTimeout(followT)
  waitFor = { t: Date.now(), rev: lastRev, menu: /^menu\.(move|rename|default|remove|add)$/.test(item) && S.menu ? S.menu.rev : null }
  followStep()
}
async function followStep() {
  const w = waitFor
  if (!w) return
  const age = Date.now() - w.t
  if (age > 6000 || (w.menu === null && age > 1500)) { waitFor = null; return refresh() }
  if (w.menu !== null && net.snap && net.snap.mrev !== undefined && net.snap.mrev !== w.menu) { waitFor = null; return refresh() }      // the revision comes in the WebSocket's snapshot: no request
  if (waitFor === w) followT = setTimeout(followStep, 500)
}

// ---- the board's state (T360 D13): board and page are ONE operation with two displays -----------------------------------------------------
// The tab, the sub-tab, the selected row, the folder and every dialog come from the board's own snapshot (the WebSocket of the UI service). A click is an intent of the board; the page
// shows it as pending at once and takes what the board then says. There is no second copy of the tab, the selection or the folder that the page treats as true.
const SCREEN = { apps: 'F6', menu: 'F1', browse: 'F3', download: 'F5', edit: 'F7', settings: 'F8', net: 'F8', 'settings/wifi': 'F8', 'settings/eth': 'F8', 'settings/cores': 'F8', colors: 'F8' }
const OPEN = { F1: 'menu', F3: 'browse', F5: 'download', F7: 'edit', F8: 'settings' }
const send = b => call('POST', '/v1/ui/intent', b)
let pendTab = null, pendSel = null
async function board(b, ok) {                                     // an intent of the board's own; null when the board did not take it (call() throws for every answer but taken, asked and held)
  try {
    const r = await send(b)
    if (ok) toast(ok)
    return r
  } catch (e) { notDone(e) }
  return null
}
const board_rows = () => { const b = net.snap || {}; return { rows: (b.items || []).filter(i => i.kind === 'entry' || i.kind === 'dir' || i.kind === 'file'), first: b.rows?.first || 0, total: b.rows?.total || 0 } }
const focusIndex = () => { const { rows, first } = board_rows(), k = rows.findIndex(r => r.focused); return k < 0 ? -1 : first + k }
function syncBoard() {
  const b = net.snap
  if (!b || !b.screen) return
  const was = S.tab + '|' + S.sysTab + '|' + S.sel + '|' + S.path + '|' + S.regSel
  const under = SCREEN[b.screen] || S.tab, a = appsArea()
  // Apps is no screen of the board: the page stays on it until the board changes its screen; while the board shows its own page Apps, so does this one
  const stay = S.tab === 'F6' && a && !S.appsUp && under === S.boardTab
  const tab = a?.active ? 'F6' : stay ? 'F6' : under
  S.appsUp = !!a?.active
  S.boardTab = under
  if (S.tab === 'F6' && !a) pendTab = null
  if (pendTab && (pendTab.tab === tab || Date.now() - pendTab.t > 3000)) pendTab = null
  if (!pendTab && tab !== S.tab) { leaving(tab); S.tab = tab; S.search = ''; S.error = null; S.expanded = false; S.cfgOpen = false }
  if (b.tab !== undefined) S.sysTab = b.tab
  if (pendSel && (Date.now() - pendSel.t > 2000 || pendSel.tab !== S.tab)) pendSel = null
  const k = focusIndex()
  if (S.menu && b.mrev !== undefined && b.mrev !== S.menu.rev && !S.menuStale && !waitFor && (S.tab === 'F1' || S.tab === 'F7')) { S.menuStale = true; later() }
  if ((S.tab === 'F1' || S.tab === 'F7') && S.menu && k >= 0) {
    const e = S.menu.entries[k], t = board_rows().rows.find(r => r.focused)
    if (e && t && e.name === t.title) { if (!pendSel || pendSel.id === e.id) { S.sel = e.id; pendSel = null } }
    else if (!S.menuStale && !waitFor) { S.menuStale = true; later() }                // the board's list is not the page's list: read it again
  }
  if (a && a.rev !== S.appsRev) { S.appsRev = a.rev; if (S.tab === 'F6') later() }        // the board looked at the apps folders again: the list is read again
  if (S.tab === 'F8' && S.set && b.srev !== undefined && b.srev !== S.srev) { S.srev = b.srev; later() }          // the board changed a row, a value or a registry by its own keys: the list is read again
  if (S.tab === 'F3' && b.screen === 'browse' && typeof b.path === 'string') {
    const f = board_rows().rows.find(r => r.focused)
    S.selFile = f ? f.title : ''
    const np = b.path || '/'
    if (np !== S.path) { S.path = np; S.list = null; S.ups = S.ups.filter(u => !u.done && !u.err); const v = (S.vols || []).find(x => x.path === np || np.startsWith(x.path + '/')); S.vol = v ? v.path : ''; later() }      // the drive box shows the drive of the board's folder
    if (b.marks !== undefined && b.marks !== S.marksKey) {                        // T393: the board's marks changed (by its keys or by this page): read them again
      S.marksKey = b.marks
      if (!parseInt(b.marks)) S.marked = []
      else list('marks').then(x => { if (S.marksKey === b.marks) { S.marked = x.items.map(i => i.name); render() } }).catch(fail)
      S.tabChanged = true
    }
    const sig = board_rows().rows.map(r => r.title).join('\n')                     // the board read the folder again (an upload, a new folder, a rename, a delete): so does the page
    if (sig !== S.rowSig) { const had = S.rowSig !== undefined; S.rowSig = sig; if (had && np === S.path) later() }
  }
  if (S.tab === 'F5' && b.dl) {                                       // an install, a download or a removal ended on the board: the registry rows are read again (installed, state)
    const dk = [b.dl.busy, b.dl.reading, b.dl.note].join('|'), had = S.dlKey !== undefined
    if (dk !== S.dlKey) { S.dlKey = dk; if (had && !b.dl.busy && !b.dl.reading && !b.dl.ask) later() }
    else if (S.reg && S.reg.state !== 'reading' && b.dl.reading) later()          // the board reads the registries: the page shows that
    else if (S.reg && S.reg.state === 'closed' && !b.dl.busy && !b.dl.reading && !b.dl.ask) later()      // the list was read while the board's page was between two states: once more
  }
  if (S.tab === 'F5' && b.dl?.sel && (!pendSel || pendSel.id === b.dl.sel)) { S.regSel = b.dl.sel; pendSel = null }
  if (was !== S.tab + '|' + S.sysTab + '|' + S.sel + '|' + S.path + '|' + S.regSel) { S.tabChanged = true }
}
function leaving(t) { if (t === 'F6') { S.apps = null; later() } if (t !== 'F1' && t !== 'F7') { S.menuStale = false } }
function selectRow(kind, id, extra) {                               // a click on a row: shown at once, sent to the board, taken from the board's next state
  pendSel = { id, tab: S.tab, t: Date.now() }; settleLater()
  if (kind === 'menu') S.sel = id
  if (kind === 'reg') S.regSel = id
  if (kind === 'file') S.selFile = id
  S.expanded = true; render()
  return board(extra)
}
// The dialogs of the board in the page's look: its pages (with progress), its text entry, its pick list. Either side answers; the first answer closes both (the board's state is what is drawn).
const TAKE_ROW = 'Take over settings from ...'                                                                     // T382: the one row of a config list that opens a list and starts nothing
let bd, bdSig = ''
let typing = false, sendBusy = false, ownVal
const sentTexts = new Set()                                          // what this page sent into the field since the dialog opened: the board's echo of an older one is not news
function takeBoardText(f, now) {                                      // the board's text is the truth in every browser, also in a focused field, unless this page's own text is on its way or is what the board echoes
  if (!f || f.value === now || typing || sendBusy || (sentTexts.has(now) && f.value === ownVal)) return
  f.value = now
  f.setSelectionRange(now.length, now.length)
}
const KEYHINT = { ret: ' (RETURN)', esc: ' (ESC)', y: ' (Y)', u: ' (U)' }
const answers = d => (d.choices || []).map((c, i) => btn('ans', esc(c.label) + (KEYHINT[c.key] || ''), d.q + '\n' + c.id, i ? '' : d.destructive ? 'warn' : 'primary')).join('')      // a question's own answers
function boardDialog() {
  const b = net.snap, sj = (b?.jobs || []).find(j => j.kind === 'start' && ['queued', 'running'].includes(j.phase))
  const m = b?.modal || (sj ? { kind: 'progress', title: sj.title || 'Starting', lines: [sj.step || ''], bar: sj.total ? Math.floor(100 * sj.done / sj.total) : 0, pct: sj.total ? Math.floor(100 * sj.done / sj.total) + ' %' : '', hint: 'RUN/STOP or ← stops the start' } : null)
  if (sj && !net.starting) starting((sj.title || '').replace(/^Starting\s*/i, ''))            // a core started from either side (the list's Start, a key at the board): the page expects the host to leave
  if (!bd) { bd = document.createElement('dialog'); bd.className = 'manager'; bd.id = 'bd'; document.body.append(bd); bd.addEventListener('cancel', e => { e.preventDefault(); const k = net.snap?.modal; board(!k || k.kind === 'overlay' ? { do: 'key', key: 'esc' } : { do: 'back' }) }) }        // an overlay owns the keys: its ESC, not the global back
  if (!m || b.hold || !net.token || net.conn !== 'online' || net.taken) { if (bd.open) bd.close(); bdSig = ''; sentTexts.clear(); ownVal = undefined; return }                 // b.hold: the board's page says the browser works on it (the editor, an upload): the page shows that itself
  const sig = JSON.stringify([b.dialog?.q, m.kind, m.title, m.lines, m.hint, m.msg, m.bar, m.pct, m.sub, m.yes, m.scroll, m.typed === undefined ? null : 1, m.kind === 'overlay' ? [m.ov, m.rows, m.first, m.total, m.footer, m.masked, m.tone] : m.kind === 'pick' ? [m.armed, m.tone, (b.items || []).map(i => i.title + i.focused + (i.badge || ''))] : ''])
  const typedNow = m.typed ?? ''
  if (sig === bdSig) { takeBoardText(bd.querySelector('input'), typedNow); quietToast(); return }
  bdSig = sig
  let h = `<h2>${esc(m.title || '')}</h2>`
  if (m.sub) h += `<p class="meta">${esc(m.sub)}</p>`
  for (const l of m.lines || []) h += l ? `<p>${esc(l)}</p>` : ''
  if (m.msg && m.kind !== 'overlay') h += `<p class="${tone(m.tone, 'warn')}">${esc(m.msg)}</p>`      // a message the board gave a tone takes its colour; a refusal without one is a warning
  if (m.bar >= 0 && m.kind === 'progress') h += `<progress value="${m.bar}" max="100"></progress> <span class="meta">${esc(m.pct || '')}</span>`
  if (m.typed !== undefined) h += `<input id="bdtext" ${m.secret ? 'type="password" placeholder="' + (m.masked || 0) + ' characters on the board"' : ''} aria-label="${esc(m.title || 'Text')}" autocomplete="off" value="${m.secret ? '' : esc(typedNow)}">`
  if (m.kind === 'overlay') {                                         // the rows as F8 draws its own: name at the left, the value at the right, the focused row marked as in the lists
    const tg = r => r.tag === 'default' ? ' <small>default</small>' : r.tag === 'locked' ? ' <small>locked</small>' : ''
    const val = (r, i) => r.act === 1 ? `<span class="tools">${btn('bovstep', '◂', i + '\nleft', 'stp')}<span class="ov-v">${esc(r.value || '—')}</span>${btn('bovstep', '▸', i + '\nright', 'stp')}</span>`
      : r.act === 2 && r.enabled !== false ? btn('bovgo', esc(r.value || (m.ov === 'search' || m.ov === 'wizard' ? 'Go' : 'Change')), String(i), 'ov-go') : `<span class="ov-v">${esc(r.value || '')}</span>`
    h += '<div class="ovlist">' + (m.rows || []).map((r, i) => r.heading ? `<div class="label">${esc(r.name)}</div>`
      : `<div class="row ovr ${r.focused ? 'selected' : ''} ${r.enabled === false ? 'off' : ''}" data-bov="${i}" data-act="${r.act || 0}"><span class="nm">${esc(r.name)}${tg(r)}</span>${val(r, i)}</div>`).join('') + '</div>'
    if (m.total > (m.rows || []).length) h += `<p class="meta">${m.first + 1}-${m.first + (m.rows || []).length} of ${m.total}</p>`
    if (m.msg) h += `<p class="ovmsg ${tone(m.tone, 'meta')}">${esc(m.msg)}</p>`
  }
  if (m.kind === 'pick') h += (b.items || []).map(i => {
    const tools = !m.cfg ? btn('bpick', i.focused ? 'Chosen' : 'Choose', i.id, i.focused ? 'primary' : 'start') : btn('bpick', i.title === TAKE_ROW ? 'Choose' : '▶ Start', i.id, 'start')
    return `<div class="row ovr ${i.focused ? 'selected' : ''}" data-pickrow="${esc(i.id)}" data-pickgo="${m.cfg ? '' : '1'}"><span class="nm">${esc(i.title)}${i.badge ? ` <small>${esc(i.badge)}</small>` : ''}</span><div class="tools">${tools}</div></div>`
  }).join('') + (m.cfg ? `<div class="row ovr"><span class="nm">Rename, delete, settings, new config</span><div class="tools">${btn('bmanage', 'Manage', '', 'start')}</div></div>` : '')
  if (m.hint) h += `<p class="meta">${esc(m.hint)}</p>`
  if (m.kind === 'overlay') h += `<div class="tools">${m.ov === 'settings' ? btn('bkey', 'Close (ESC)', 'esc', 'primary')
    : m.ov === 'picmodes' ? btn('bkey', 'Back (ESC)', 'esc', 'start') + btn('bkey', 'Use this mode (RETURN)', 'ret', 'primary')
    : m.ov === 'picture' ? btn('bkey', 'Go back (ESC)', 'esc', 'start') + btn('bkey', 'Keep (RETURN)', 'ret', 'primary')
    : m.ov === 'wizard' ? btn('bkey', 'Back (LEFT)', 'left', 'start') + btn('bkey', 'Close (ESC)', 'esc', 'start') + btn('bkey', 'OK (RETURN)', 'ret', 'primary')
    : m.ov === 'search' ? btn('bkey', 'Close (ESC)', 'esc', 'start') + btn('bkey', 'OK (RETURN)', 'ret', 'primary')
    : btn('bkey', 'Close (ESC)', 'esc', 'primary')}</div>`
  else h += `<div class="tools">${m.kind === 'progress' ? btn('bkey', 'Cancel (ESC)', 'esc', 'start') : (m.scroll ? btn('bkey', '▲', 'pgup', 'start') + btn('bkey', '▼', 'pgdn', 'start') : '') + (m.kind === 'page' && b.dialog?.kind === 'choice' && b.dialog.choices?.length ? answers(b.dialog) : btn('bkey', (m.typed !== undefined || m.kind === 'pick' ? 'OK' : m.yes || 'Yes') + ' (RETURN)', 'ret', 'primary') + (m.yes === 'Close' ? '' : btn('bback', m.kind === 'pick' || m.typed !== undefined || !b.dialog ? 'Cancel (ESC)' : 'No', '', 'start')))}</div>`
  const old = bd.querySelector('input')?.value
  bd.innerHTML = h
  if (!bd.open) bd.showModal()
  quietToast()
  const f = bd.querySelector('input')
  if (f) {
    if (old !== undefined && !m.secret && (typing || sendBusy || (sentTexts.has(typedNow) && old === ownVal))) f.value = old       // this page's own text is newer than the board's echo of it
    f.focus(); f.setSelectionRange(f.value.length, f.value.length)
  }
}
let textT
document.addEventListener('input', e => {                           // the board's text entry: what is typed here is typed there, the board's copy is what both show
  if (e.target.id !== 'bdtext') return
  clearTimeout(textT); const v = e.target.value
  sentTexts.add(v); ownVal = v; typing = true
  textT = setTimeout(() => { typing = false; sendBusy = true; Promise.resolve(board({ do: 'text', value: v })).finally(() => { sendBusy = false }) }, 120)
})
document.addEventListener('keydown', e => {
  if (e.target.id === 'bdtext' && e.key === 'Enter') { e.preventDefault(); clearTimeout(textT); typing = false; sentTexts.add(e.target.value); ownVal = e.target.value; board({ do: 'text', value: e.target.value, submit: true }) }
}, true)

document.addEventListener('keydown', e => {                         // the arrow keys of the person are the board's keys while one of its overlays is up
  const m = net.snap?.modal
  if (!bd?.open || !(m?.kind === 'overlay' || m?.scroll) || e.defaultPrevented) return
  const inField = e.target.closest?.('input')
  const k = e.key === 'ArrowUp' ? 'up' : e.key === 'ArrowDown' ? 'down' : m.scroll ? { PageUp: 'pgup', PageDown: 'pgdn' }[e.key] : !inField && e.key === 'ArrowLeft' ? 'left' : !inField && e.key === 'ArrowRight' ? 'right' : ''
  if (k) { e.preventDefault(); board({ do: 'key', key: k }) }
})

document.addEventListener('keydown', e => {                         // Home on the boot menu is the board's CLR/HOME
  if (e.key !== 'Home' || S.tab !== 'F1' || bd?.open || dialog.open || e.defaultPrevented || e.target.closest?.('input,select,textarea')) return
  e.preventDefault(); board({ do: 'key', key: 'home' })
})

const pause = ms => new Promise(f => setTimeout(f, ms))

// ---- loading -------------------------------------------------------------------------------------------------------
async function refresh() {
  if (net.conn !== 'online' || !net.token) return
  const mine = ++loading
  try {
    if (S.tab === 'F1' || S.tab === 'F7') {
      S.menuStale = false
      const m = await list('menu')
      S.menu = { rev: m.rev, boot: m.boot, def: m.auto, entries: m.items }
      const bi = focusIndex()
      if (bi >= 0 && S.menu.entries[bi]) S.sel = S.menu.entries[bi].id
      else if (!entry(S.sel)) S.sel = S.menu.def && entry(S.menu.def) ? S.menu.def : S.menu.entries[0]?.id || ''
    }
    if (S.tab === 'F1' || S.tab === 'F7') S.reg = await cores().catch(e => ({ error: true, why: e.why }))
    if (S.tab === 'F5') {
      const old = S.reg, r = await cores().catch(e => ({ error: true, why: e.why }))
      S.reg = r.state === 'list' && !r.rows ? { ...old, state: old?.rows ? 'list' : 'reading', busy: r.busy, note: r.note } : r      // while the board installs it sends no rows: the last ones stay
      poll()
    }
    if (S.tab === 'F6') S.apps = (await list('apps')).items.filter(a => a.apps_page)
    if (S.tab === 'F8') {
      const [items, f8] = await Promise.all([list('settings'), list('f8')])
      S.set = { ...f8, items: items.items }
    }
    if (S.tab === 'F3') {
      if (!S.vols) S.vols = (await list('media')).items
      if (S.path && S.path !== '/') S.list = await get('/v1/list/files?path=' + q(S.path))
      else [S.home, S.romdir] = (await Promise.all(['files.home', 'roms.folder'].map(s => get('/v1/state/' + s).catch(() => ({}))))).map(v => v.value || '')          // T403, T414: the list of media offers to clear them
    }
    if (mine !== loading) return
    S.error = null
  } catch (e) {
    if (e.status === 401) return
    S.error = e
  }
  render()
}
// The cores of the registries; while the board installs, the list has no rows
async function cores() {
  const x = await list('cores')
  return { ...x, rows: x.items.length || !x.busy ? x.items : undefined }
}
let pollT
function poll() {                                               // the registry reads and downloads on their own: look again while it works
  clearTimeout(pollT)
  if (S.tab === 'F5' && (S.reg?.state === 'reading' || S.reg?.busy || S.reg?.cores || (net.snap?.jobs || []).some(j => ['queued', 'running', 'asking'].includes(j.phase)))) pollT = setTimeout(refresh, 1500)
}
const later = (() => { let t; return () => { t ??= setTimeout(() => { t = undefined; refresh() }, 400) } })()        // the first call counts: a stream of states (a bar that moves) does not put it off for ever

// ---- views ---------------------------------------------------------------------------------------------------------
const cfgLabel = e => e.configs + (e.configs === 1 ? ' config' : ' configs') + ' ▾'
function menuView() {
  const edit = S.tab === 'F7', m = S.menu
  const list = m.entries.filter(c => c.name.toLowerCase().includes(S.search.toLowerCase()))
  if (!list.some(c => c.id === S.sel)) S.sel = list[0]?.id || ''
  const n = entry(S.sel)
  const rows = list.map(c => {
    const i = index(c.id), st = ['ready', 'ok', 'hash ok'].includes(c.state.toLowerCase()) ? '<span class="ready">Ready</span>' : `<span class="${c.state === 'missing' ? 'warn' : ''}">${esc(c.state[0].toUpperCase() + c.state.slice(1))}</span>`
    return `<tr data-id="${esc(c.id)}" tabindex="0" class="${c.id === S.sel ? 'selected' : ''}">
 <td class="order">${edit ? '<span class="grip" title="Drag to reorder">⠿</span>' : ''}<small class="optional">${String(i + 1).padStart(2, '0')}</small></td>
 <td><div class="machine">${icon(c)}<span class="nm">${esc(c.name)}</span>${c.id === m.def ? '<span class="tag">Default</span>' : ''}</div></td>
 <td>${c.configs ? btn('configs', esc(cfgLabel(c)), c.id, 'cfg') : '<small>No config</small>'}</td><td class="meta optional">${esc(P.regRow(S.reg, c.file)?.installed || '—')}</td>
 <td class="optional statuscell">${st}</td>
 <td>${edit ? btn('up', '↑', c.id, 'start', i === 0) + btn('down', '↓', c.id, 'start', i === m.entries.length - 1) : btn('start', '▶ Start', c.id, 'start', !c.startable)}</td></tr>`
  }).join('')
  const aside = n ? `<aside class="${S.expanded ? 'expanded' : ''}">${btn('expand', (S.expanded ? '− ' : '+ ') + esc(n.name) + ' · Details', '', 'mobile-detail')}<div class="pic">${icon(n)}</div><section>
 <div class="label">Selected machine</div><h2>${esc(n.name)}</h2><div class="meta">${esc(n.path)}</div>
 ${row('Configs', n.configs ? btn('configs', esc(cfgLabel(n)), n.id, 'cfg') : '<small>No config</small>')}
 ${edit ? editor(n) : btn('start', '▶ Start machine', n.id, 'primary', !n.startable)}</section>
 <section class="facts"><div class="label">Registry listing</div>${P.regFacts(H, S.reg, n.file)}</section>
 <section class="facts"><div class="label">ROM requirements</div>${wantRoms(n) || P.romFacts(H, S.roms[n.id])}</section>
 <section><div class="label">Power on</div>${row('Boot mode', edit ? `<select aria-label="Boot mode" id="boot">${['menu', 'auto', 'last'].map(x => `<option value="${x}" ${x === m.boot ? 'selected' : ''}>${x[0].toUpperCase() + x.slice(1)}</option>`).join('')}</select>` : esc(m.boot[0].toUpperCase() + m.boot.slice(1)))}
 <div class="meta">${m.boot === 'menu' ? 'Show the boot menu' : m.boot === 'last' ? 'Start the last machine' : m.def && entry(m.def) ? 'Start ' + esc(entry(m.def).name) : 'No default selected'}</div></section></aside>` : ''
  const open = edit ? 0 : m.entries.filter(c => !['ready', 'ok', 'hash ok', 'foreign', 'backup'].includes(c.state.toLowerCase())).length
  return `<div class="layout"><div class="panel">${open ? `<div class="tools">${btn('checkall', 'Check ' + open + ' not ready', '')}</div>` : ''}<table class="${edit ? 'sort' : ''}"><thead><tr><th>#</th><th>Machine</th><th>Config</th><th class="optional">Registry</th><th class="optional statuscell">Status</th><th>Action</th></tr></thead><tbody>${rows}</tbody></table>
 ${!m.entries.length ? '<section>The boot menu is empty. Add a core on the board with F5 or F7.</section>' : !list.length ? '<section>No matching machines.</section>' : ''}</div>${aside}</div>`
}
function wantRoms(n) {
  if (!(n.id in S.roms)) { S.roms[n.id] = null; list('roms', 'entry=' + q(n.id)).then(x => { const need = x.items.filter(r => r.required); return { ...x, rows: x.items, need: need.length, have: need.filter(r => r.present).length } }).catch(e => ({ error: true, why: e.why })).then(x => { S.roms[n.id] = x; if (!dialog.open) render() }) }
  return ''
}
function editor(n) {
  const i = index(n.id)
  return `<div class="tools">${btn('configs', 'Configs and settings', n.id)}</div>
 <div class="tools">${btn('rename', 'Rename', n.id)}${btn('up', '↑ Up', n.id, '', i <= 0)}${btn('down', '↓ Down', n.id, '', i === S.menu.entries.length - 1)}</div>
 <div class="tools">${btn('default', S.menu.def === n.id ? 'Default' : 'Set as default', n.id, '', S.menu.def === n.id)}${btn('remove', 'Remove', n.id, 'warn')}</div>`
}

function filesView() {
  const crumbs = S.path.split('/').filter(Boolean)
  const nav = `<section class="meta">${crumbs.map((c, i) => btn('cd', esc(c), '/' + crumbs.slice(0, i + 1).join('/'), 'plain')).join(' / ') || '/'}</section>`
  const L = S.list, pick = !!S.pick || ['pick', 'inspect'].includes(net.snap?.mode)          // in a pick the rows' own actions are not offered, as on the board
  const marked = S.marked || [], bar = marked.length && !pick          // T393 D8: with marks, Copy, Move and Delete are for the marked rows, as the board's keys are
    ? `<section class="meta">${marked.length} marked ${btn('mcopy', 'Copy', '', 'start')}${btn('mmove', 'Move', '', 'start')}${btn('mdelete', 'Delete', '', 'start warn')}${btn('mnone', 'Mark none', '', 'start')}</section>` : ''
  const media = S.path === '/' ? board_rows().rows.map(r => `<div class="row pad ${r.focused ? 'selected' : ''}"><span>${btn('cdmedia', '📁 ' + esc(r.title), r.title, 'plain')}</span></div>`).join('') : ''
  const items = L ? L.items.map(f => {
    const p = S.path.replace(/\/$/, '') + '/' + f.n
    return `<div class="row pad ${f.n === S.selFile ? 'selected' : ''}" data-file="${esc(f.n)}"><span>${pick ? '' : `<input type="checkbox" data-mark="${esc(f.n)}" aria-label="Mark ${esc(f.n)}" ${marked.includes(f.n) ? 'checked' : ''}> `}${f.dir ? btn('cd', '📁 ' + esc(f.n), p, 'plain') : esc(f.n) + ' <small>' + size(f.size) + '</small>'}</span>${S.pick?.verb === 'esp' && !f.dir && /\.(cfw|ue2)$/i.test(f.n) ? btn('pickfile', 'Inspect', p, 'primary') : ''}${pick ? '' : `<div class="tools">
 ${f.dir ? '' : btn('get', 'Download', p, 'start')}${/\.(cor|cfw|ue2)$/i.test(f.n) ? btn('addmenu', 'Add to boot menu', p, 'start') : ''}${/\.u2a$/i.test(f.n) ? btn('addapp', 'Add to apps', p, 'start') : ''}
 ${btn('rename', 'Rename', p, 'start')}${marked.length ? '' : btn('copy', 'Copy', p, 'start') + btn('move', 'Move', p, 'start') + btn('delete', 'Delete', p, 'start warn')}</div>`}</div>`
  }).join('') : ''
  const ups = S.ups.map((u, i) => `<div class="row pad"><span>${esc(u.name)}</span><span class="tools"><span class="meta">${u.err ? esc(u.err) : u.done ? 'Done' : Math.floor(100 * u.sent / Math.max(1, u.total)) + ' %'}</span>${u.err || u.done ? '' : btn('upcancel', 'Cancel', String(i), 'start')}</span></div>`).join('')
  const VERB = { copy: 'Copy', move: 'Move', roms: 'Import ROMs', romdir: 'ROM folder', esp: 'Inspect for the ESP32' }, P2 = S.pick
  const pp = !P2 ? '' : P2.verb === 'esp' ? `<section class="panel q"><b>Choose the .cfw or .ue2 file to inspect.</b><div class="tools">${btn('nopick', 'Cancel', '', 'start')}</div></section>`
    : `<section class="panel q"><b>${VERB[P2.verb]}${P2.from ? ' ' + esc(base(P2.from)) : ''}: open the folder, then use it.</b><div class="tools">${btn('usefolder', 'Use this folder', '', 'primary', S.path === '/')}${btn('nopick', 'Cancel', '', 'start')}</div></section>`
  const pk = net.snap?.mode === 'pick' ? `<section class="panel q"><b>Choose the folder in the list, then use it.</b><div class="tools">${btn('pickhere', 'Use this folder', '', 'primary')}${btn('pickcancel', 'Cancel', '', 'start')}</div></section>` : ''
  const ins = net.snap?.mode === 'inspect' ? `<section class="panel q"><b>${esc(net.snap?.status?.text || 'Pick a .cfw or .ue2 file and inspect it.')}</b><div class="tools">${btn('pickboard', 'Inspect the selected file', '', 'primary')}${btn('bkey', 'Back (ESC)', 'esc', 'start')}</div></section>` : ''
  return `${pp}${pk}${ins}<div class="drop">Drop files here to upload to ${esc(S.path || '/')} or <button data-a="upload">Choose files</button></div>
 ${ups ? `<div class="panel">${ups}</div><p></p>` : ''}
 <div class="panel">${nav}${bar}${media || items || (L ? '<section>No files here.</section>' : '<section>Loading…</section>')}
 ${L?.cut ? '<section class="warn">The folder could not be read to its end. This is what was read.</section>' : ''}${L && L.items.length < L.total ? `<section>${btn('more', 'Load more (' + (L.total - L.items.length) + ' left)')}</section>` : ''}</div>
 <p><button data-a="mkdir">+ New folder</button>${L && !pick && S.path !== '/' ? ' ' + btn('sethome', 'Set as home folder', '', 'start') + ' ' + btn('setrom', 'Set as ROM folder', '', 'start') : ''}${!pick && S.path === '/' && S.home ? ' ' + btn('gohome', 'Open home folder', '', 'start') + ' ' + btn('clearhome', 'Clear home folder', '', 'start') : ''}${!pick && S.path === '/' && S.romdir ? ' ' + btn('clearrom', 'Clear ROM folder', '', 'start') : ''}${L && !pick && S.path !== '/' && L.items.length ? ' ' + btn('mall', 'Mark all', '', 'start') : ''}${L && !pick && S.path !== '/' && L.items.some(f => f.dir && f.n.toLowerCase() === 'cores') ? ' ' + btn('mcuse', 'Use as MultiCore folder', '', 'start') : ''}</p>`
}

function banner() {
  const s = net.snap, d = s?.dialog, jobs = (s?.jobs || []).filter(j => j.kind !== 'start').filter(j => j.phase < 3 || j.phase === 'running' || ['queued', 'running', 'asking'].includes(j.phase))
  let h = ''
  if (d?.kind === 'choice' && !s.modal) h += `<section class="panel q" role="alert"><b>${esc(d.text)}</b><div class="tools">${answers(d)}</div></section>`      // what a dialog or F5 shows already is not said twice
  const dl = s?.dl
  if (s?.screen === 'download' && dl) {
    if (dl.note && !dl.ask && !dl.busy && !dl.reading) h += `<section class="panel q"><span>${esc(dl.note)}</span></section>`
    else if (dl.busy || dl.reading) h += `<section class="panel q"><span>${esc([dl.title || (dl.reading ? 'Reading the registries' : 'Working'), dl.step, dl.what, dl.bytes].filter(Boolean).join(' · '))}</span> <progress ${dl.pct ? `value="${parseInt(dl.pct)}" max="100"` : ''}></progress>${btn('bkey', 'Cancel', 'esc', 'start')}</section>`
  }
  for (const j of jobs) {
    h += `<section class="panel q"><span>${esc(j.title || j.kind)} · ${esc(j.step || j.phase)}</span> <progress ${j.total ? `value="${j.done}" max="${j.total}"` : ''}></progress>${j.cancelable ? btn('cancel', 'Cancel', j.id, 'start') : ''}</section>`
  }
  return h
}

function stateView() {
  if (net.taken) return `<section class="panel taken"><h2>The page is open on another device.</h2><p>The board takes one page at a time. Nothing is lost; the other page keeps working.</p><p>${btn('usehere', 'Use it here', '', 'primary')}</p></section>`
  if (net.conn === 'offline') return `<section class="panel"><h2>Host unreachable. Check power and the network, then retry.</h2><p>${btn('retry', 'Retry', '', 'start')}</p></section>`
  if (net.conn === 'away') {
    return `<section class="panel"><h2>${net.startName ? esc(net.startName) + ' runs.' : 'A core runs.'} The host is away.</h2><p>The core has its own page at this address. This page comes back by itself when the host is back (power cycle, or F8 on the board).</p><p><a href="/">Open the core's page →</a></p></section>`
  }
  if (net.conn === 'connecting') return '<section class="panel"><h2>Connecting…</h2></section>'
  if (!net.token) {
    return `<section class="panel">${keyView(esc, btn)}</section>`
  }
  return ''
}

// ---- F6: the applications that ask to be shown (T324 D16) -------------------------------------------------------------------------
function appsView() {
  const rows = S.apps.map(a => `<div class="row pad"><span>${esc(a.name)} <small>${esc(a.version)}</small></span><div class="tools">${btn('appopen', 'Open', a.name, 'start')}</div></div>`).join('')
  return `<div class="panel">${rows || '<section>No application here.</section>'}</div>${appsArea()?.open ? `<p>${btn('appclose', 'Close the application', '', 'start')}</p>` : ''}`
}

let shownState = '', shownMain = '', shownNav = ''
// The board announces a new state many times a second, also when nothing on the page changes. What is the same is left in place: a replaced element closes an open list and loses a click.
// redraw() for the moments when the page's own elements differ from what was drawn (a tick box, a list's choice, a dragged row).
const redraw = () => { shownMain = '' }
// The file choosers stand outside the drawn page: a chooser that a redraw replaced while it was open would lose what was chosen.
for (const [id, accept, many] of [['upload', '', true], ['txu', '.txu', false]]) document.body.append(Object.assign(document.createElement('input'), { type: 'file', id, accept, multiple: many, hidden: true }))
function render() {
  if (dialog.open) return
  if (S.drag) { if (S.tab === 'F7' && !bd?.open && !S.error && !stateView()) return; dragEnd() }       // the list stays as it is while a row is in the hand; the drop draws it
  $('#host').textContent = net.hello ? ['C64 Ultimate', net.hello.version].filter(Boolean).join(' · ') : ''
  $('#conn').textContent = net.taken ? 'Other device' : { online: net.token ? 'Connected' : 'No access', offline: 'Offline', away: 'Host away', connecting: 'Connecting' }[net.conn]
  const nav = net.taken ? '' : Object.entries(tabsNow()).map(([k, v]) => btn('tab', `<kbd>${k}</kbd>${v}`, k, S.tab === k ? 'active' : '')).join('')
  if (nav !== shownNav) $('nav').innerHTML = shownNav = nav
  const st = stateView()
  if (st) { if (st !== shownState) $('main').innerHTML = shownState = st; redraw(); return }       // unchanged: what the person types into the key's field stays
  shownState = ''
  let body
  if (S.error) {
    const e = S.error, media = e.status === 503 || e.status === 507
    body = `<section class="panel"><h2>${media ? esc(e.why || 'The medium is not there.') : e.status === 404 ? 'This host does not offer this yet.' : esc(e.why || 'Something went wrong.')}</h2><p>${media ? 'Reinsert it, then ' : ''}${btn('retry', 'Refresh', '', 'start')}</p></section>`
  } else if (S.tab === 'F1' || S.tab === 'F7') body = S.menu ? menuView() : '<section class="panel"><h2>Loading…</h2></section>'
  else if (S.tab === 'F3') body = S.vols ? filesView() : '<section class="panel"><h2>Loading…</h2></section>'
  else if (S.tab === 'F5') body = P.regView(H)
  else if (S.tab === 'F6') body = S.apps ? appsView() : '<section class="panel"><h2>Loading…</h2></section>'
  else if (S.tab === 'F8') body = P.sysView(H)
  const count = S.menu && (S.tab === 'F1' || S.tab === 'F7') ? S.menu.entries.length + ' / 256' : ''
  const find = S.tab === 'F1' || S.tab === 'F7' ? `<input type="search" placeholder="Search the host" aria-label="Search the host" id="search" value="">` : S.tab === 'F5' && S.reg?.state === 'list' ? `<input type="search" placeholder="Search cores" aria-label="Search cores" id="search" value="${esc(S.search)}">${P.regTools(H)}` : ''
  const extra = S.tab === 'F3' && S.vols ? `<select aria-label="Drive" id="drive">${S.vols.map(x => `<option value="${esc(x.path)}" ${x.path === S.vol ? 'selected' : ''}>${esc(x.name)}</option>`).join('')}</select>` : ''
  const main = banner() + `<div class="heading"><h1>${tabsNow()[S.tab] || ''}<small>${count}</small></h1><div class="tools">${find}${extra}</div></div>` + body
  if (main !== shownMain) $('main').innerHTML = shownMain = main
  quietToast()
}

// ---- dialogs -----------------------------------------------------------------------------------------------------
function modal(heading, body, okLabel, done) {
  dialog.innerHTML = `<form><h2>${esc(heading)}</h2>${body}<div class="tools"><button type="button" data-a="close">Cancel</button><button class="primary">${okLabel}</button></div></form>`
  dialog.className = ''
  dialog.querySelector('form').onsubmit = e => { e.preventDefault(); const all = [...dialog.querySelectorAll('input')].map(f => f.value); dialog.close(); done(all[0] ?? '', all) }
  if (!dialog.open) dialog.showModal()
  dialog.querySelector('input')?.focus()
}
dialog.addEventListener('close', () => { if (dialog.open) return; dialog.className = ''; render() })

// ---- the configs and the settings of a core (lists configs and config, operations config.*) -------------------------------
async function start(n) {                                          // its auto config, or none
  const r = await act('menu.start', { entry: n.id })
  if (r?.r === 'taken') { toast('Starting ' + n.name + '…'); starting(n.name) }
}
function sheet(heading, body) {                                     // a panel of the page with buttons of its own
  if (dialog.open) dialog.close()
  dialog.innerHTML = `<div><h2>${esc(heading)}</h2>${body}<div class="tools"><button type="button" data-a="close">Close</button></div></div>`
  dialog.className = 'manager'
  dialog.showModal()
}
async function openConfigs(id) {
  const n = entry(id)
  if (!n) return
  S.sel = S.cfgId = id
  let C
  try { C = await list('configs', 'entry=' + q(id)) } catch (e) { return fail(e) }
  S.cfg = C
  const line = (name, tools) => `<div class="row ovr"><span class="nm">${name}</span><div class="tools">${tools}</div></div>`
  const own = C.items.map((c, i) => c.patch
    ? line(esc(c.title) + ` <small>${c.auto ? 'auto patch' : 'patch'}</small>` + (c.why ? ` <small class="warn">${esc(c.why)}</small>` : ''), btn('cfg', '▶ Start', 'patch\n' + i, 'start', !c.fits) + btn('cfg', c.auto ? 'Clear auto' : 'Make auto', 'auto\n' + i, 'start'))
    : line(esc(c.name) + (c.auto ? ' <small>auto</small>' : ''), btn('cfg', '▶ Start', 'start\n' + i, 'start') + btn('cfg', c.auto ? 'Clear auto' : 'Make auto', 'auto\n' + i, 'start') +
      btn('cfg', 'Rename', 'rename\n' + i, 'start') + btn('cfg', 'Delete', 'delete\n' + i, 'start warn') + btn('cfg', 'Settings', 'settings\n' + i, 'start'))).join('')
  sheet('Configs of ' + n.name, line('No config', btn('cfg', '▶ Start', 'plain', 'start')) + own +
    (C.safe ? line('Boot safe graphics mode', btn('cfg', '▶ Start', 'safe', 'start')) : '') + (C.stock ? line('Start with default settings', btn('cfg', '▶ Start', 'defaults', 'start')) : '') +
    (C.from || []).map((s, i) => line('Take over settings from ' + esc(s.name), btn('cfg', 'Take over', 'take\n' + i, 'start'))).join('') +
    line('Saved settings of the core', btn('cfg', 'Settings', 'settings', 'start') + btn('cfg', 'New config', 'new', 'start')))
}
async function cfgAct(n) {
  const [what, i] = n.split('\n'), id = S.cfgId, e = entry(id), C = S.cfg, c = i === undefined ? null : C.items[+i]
  const again = r => r && openConfigs(id)
  const go = async args => { dialog.close(); const r = await act('menu.start', { entry: id, ...args }); if (r?.r === 'taken') { toast('Starting ' + e.name + '…'); starting(e.name) } }
  switch (what) {
    case 'plain': case 'safe': case 'defaults': return go({ mode: what })
    case 'start': return go({ config: c.name })
    case 'patch': return go({ patch: c.name })
    case 'auto': return again(await act('config.default', { entry: id, config: c.auto ? '' : c.name }))
    case 'rename': dialog.close(); return ask('Rename the config', [['Name', c.name]], 'Rename', async v => again(await act('config.rename', { entry: id, config: c.name, name: v })))
    case 'delete': dialog.close(); return act('config.delete', { entry: id, config: c.name })                      // the board asks; the question shows on both
    case 'take': dialog.close(); return act('config.take', { entry: id, from: C.from[+i].entry })
    case 'new': dialog.close(); return ask('New config', [['Name', '']], 'Make', async v => again(await act('config.create', { entry: id, name: v })))
    case 'settings': return coreSettings(id, c ? c.name : '')
  }
}
async function coreSettings(id, config) {
  let L
  try { L = await list('config', 'entry=' + q(id) + (config ? '&config=' + q(config) : '')) } catch (e) { return fail(e) }
  S.cfgId = id; S.cfgName = config
  const field = s => {
    const a = `data-cfg="${esc(s.name)}" aria-label="${esc(s.title || s.name)}"`
    return s.choices ? `<select ${a}>${(s.choices.includes(s.value) ? s.choices : [s.value, ...s.choices]).map(v => `<option ${v === s.value ? 'selected' : ''}>${esc(v)}</option>`).join('')}</select>` : `<input ${a} value="${esc(s.value)}">`
  }
  sheet((config || 'Saved settings') + ' · ' + (entry(id)?.name || ''), '<div class="ovlist">' + L.items.map(s => `<div class="row ovr"><span class="nm">${esc(s.title || s.name)}${s.note ? ` <small>${esc(s.note)}</small>` : ''}</span>${field(s)}</div>`).join('') + '</div>')
}

// ---- actions -------------------------------------------------------------------------------------------------------
const base = p => p.slice(p.lastIndexOf('/') + 1)
function pickFor(verb, from) { S.pick = { verb, from }; if (S.tab !== 'F3') go('F3'); else render() }
async function pickDone(path) {
  const { verb, from } = S.pick
  S.pick = null
  if (verb === 'copy' || verb === 'move') await act('files.' + verb, { from, to: path })
  else if (verb === 'roms') await act('roms.import', { path })
  else if (verb === 'romdir') await act('roms.folder', { path })
  else await act('esp.inspect', { path })
  render()
}
const dir = p => p.slice(0, p.lastIndexOf('/')) || '/'
async function action(a, n, el) {
  const e = entry(n)
  switch (a) {
    case 'tab': return go(n)
    case 'close': dialog.close(); return
    case 'appopen': return act('app.open', { app: n })
    case 'appclose': return act('app.close', {})
    case 'addapp': return act('app.add', { path: n })                  // the board asks before it replaces a file; the question shows on both
    case 'retry': probe().then(refresh); return
    case 'usehere': useHere(); return
    case 'expand': S.expanded = !S.expanded; return render()
    case 'ans': { const [q, choice] = n.split('\n'); return board({ do: 'answer', q, choice }) }
    case 'cancel': return board({ do: 'cancel', job: n })
    case 'start': S.sel = n; return start(e)
    case 'configs': return openConfigs(n)
    case 'cfg': return cfgAct(n)
    case 'bmanage': { const id = S.cfgId || S.sel; await board({ do: 'back' }); await until(() => !net.snap?.modal); return openConfigs(id) }
    case 'up': case 'down': return moveTo(n, index(n) + (a === 'up' ? -1 : 1))
    case 'rename': if (e) return ask('Rename ' + e.name, [['Name', e.name]], 'Rename', v => act('menu.rename', { entry: n, name: v }))
      return ask('Rename ' + base(n), [['Name', base(n)]], 'Rename', v => act('files.rename', { path: n, name: v }))
    case 'remove': return act('menu.remove', { entry: n })                  // the board asks; the question shows on both
    case 'default': return act('menu.default', { entry: n })
    case 'cd': return cdTo(n)
    case 'cdmedia': return board({ do: 'open', target: 'browse:/' + n })
    case 'pickhere': return board({ do: 'op', item: 'browse.pick_here' })
    case 'pickcancel': return board({ do: 'op', item: 'browse.pick_cancel' })
    case 'bkey': return board({ do: 'key', key: n })
    case 'upcancel': { const u = S.ups[+n]; if (u && !u.done && !u.err) u.abort.cancel?.(); return }
    case 'bovgo': return boardRow(+n, true)
    case 'bovstep': { const [i, k] = n.split('\n'); return boardRow(+i, false).then(on => on && board({ do: 'key', key: k })) }
    case 'bovrow': case 'bovsel': return boardRow(+n, a === 'bovrow')                  // a row of an overlay: the board's own cursor keys to it (it skips headings by itself), then for Go its RETURN
    case 'bback': return board({ do: 'back' })
    case 'usefolder': return pickDone(S.path)
    case 'pickboard': return board({ do: 'activate', item: '=', value: S.selFile || '' })        // the board's own pick is open: this answers it
    case 'nopick': S.pick = null; return render()
    case 'pickfile': return pickDone(n)
    case 'bpick': { const r = board({ do: 'activate', item: n }); if (net.snap?.modal?.cfg && net.snap.items?.find(i => i.id === n)?.title !== TAKE_ROW) r.then(ok => { if (ok) starting(entry(S.cfgId)?.name || '') }); return r }          // in the config list a pick is a start: the host is about to leave
    case 'more': return more()
    case 'sethome': return act('files.set_home', { path: S.path })                    // T403: the folder that is open
    case 'setrom': return act('roms.folder', { path: S.path })                        // T414 D9
    case 'gohome': return cdTo(S.home)
    case 'clearrom': return act('roms.folder', { path: '/' }).then(() => refresh())          // T414 D12
    case 'clearhome': return act('files.set_home', { path: '/' }).then(() => refresh())
    case 'mkdir': { const d = (net.snap?.path || S.path || '/').replace(/\/$/, ''); return ask('New folder in ' + (d || '/'), [['Name', '']], 'Make', v => act('files.mkdir', { name: d + '/' + v })) }
    case 'copy': case 'move': return pickFor(a, n)                       // choose the folder in the list, then Use this folder
    case 'delete': return act('files.delete', { path: n })                      // the board asks; the question shows on both
    case 'mcopy': case 'mmove': case 'mdelete': return board({ do: 'op', item: 'browse.' + a.slice(1), args: { ident: S.marked[0] } })      // T393: the board's own keys on its marks
    case 'mall': return board({ do: 'op', item: 'browse.mark_all' })
    case 'mnone': return board({ do: 'op', item: 'browse.mark_none' })
    case 'mcuse': return act('folder.use', { path: S.path })                      // T358 D16: the folder that is open holds cores: the board asks
    case 'get': return download(n)
    case 'upload': return $('#upload').click()
    case 'addmenu': return act('menu.add', { path: n })
    case 'checkall': return act('menu.check_all', {})
    case 'regread': return act('cores.read', {})
    case 'reginstall': case 'regdown': case 'regremove': case 'regprevious': case 'regall': return P.regAct(H, a, n)
    case 'report': case 'powercycle': case 'poweroff': case 'setgo': case 'setval': case 'hostupdate': case 'systab': case 'bop': case 'regrm': case 'joinap': return P.sysAct(H, a, n)
  }
}
function go(t) {
  if (t === S.tab && !S.cfgOpen) return
  pendTab = t === 'F6' ? null : { tab: t, t: Date.now() }; settleLater()
  S.tab = t; S.search = ''; S.error = null; if (!(t === 'F1' || t === 'F7')) S.expanded = false
  render(); window.scrollTo(0, 0)
  if (t === 'F6') return refresh()                                  // T324 D16: the board has no screen for it: the page reads the list itself
  board({ do: 'open', target: OPEN[t] }).then(() => refresh())
}
const until = async (f, ms = 2500) => { for (const t0 = Date.now(); Date.now() - t0 < ms; await pause(80)) if (f()) return true; return false }
async function boardRow(t, go) {
  const name = net.snap?.modal?.rows?.[t]?.name
  for (let g = 0; g < 40; g++) {
    const rows = net.snap?.modal?.rows || [], f = rows.findIndex(r => r.focused)
    let at = -1
    rows.forEach((r, i) => { if (r.name === name && !r.heading && (at < 0 || Math.abs(i - t) < Math.abs(at - t))) at = i })
    if (at < 0 || f < 0) return false
    if (at === f) return go ? board({ do: 'key', key: 'ret' }) : true
    const sig = JSON.stringify(rows)
    if (!await board({ do: 'key', key: at > f ? 'down' : 'up' })) return false
    if (!await until(() => JSON.stringify(net.snap?.modal?.rows || []) !== sig, 4000)) return false
  }
  return false
}
async function moveTo(id, to) {                                    // T360 D19: one drop (or Up, Down) is one move: shown here at once, sent once, then the board's list is read
  const m = S.menu, i = index(id), e = entry(id)
  if (i < 0 || to < 0 || to >= m.entries.length) return
  S.sel = id
  if (to === i) return render()
  m.entries.splice(to, 0, m.entries.splice(i, 1)[0])
  pendSel = { id, tab: S.tab, t: Date.now() }; settleLater()
  follow('menu.move'); render()
  try { await op('menu.move', { entry: e.id, to }) } catch (x) { waitFor = null; notDone(x); refresh() }
}
async function cdTo(p) {                                          // a folder of F3: the board's screen goes there and the page follows its path
  if (net.snap?.mode !== 'pick') return board({ do: 'open', target: 'browse:' + p })
  // T393 D3: `open` is the board's F3 key and ends a pick that holds marks. While the board picks, the page walks as its keys do: up, then into each folder
  const at = () => net.snap?.path || '/', holds = d => d === '/' || p === d || p.startsWith(d + '/')
  const step = async b => { const was = at(); return !!await board(b) && until(() => at() !== was, 5000) }
  while (!holds(at())) if (!await step({ do: 'op', item: 'browse.up' })) return
  while (at() !== p) if (!await step({ do: 'op', item: 'browse.open', args: { ident: p.slice(at() === '/' ? 1 : at().length + 1).split('/')[0] } })) return
}
async function more() {
  const L = S.list
  try {
    const x = await get('/v1/list/files?path=' + q(S.path) + '&from=' + L.next)
    L.items = L.items.concat(x.items); L.total = x.total; L.cut = x.cut; L.next = x.next; render()
  } catch (e) { fail(e) }
}
async function saveAs(url, name) {
  try {
    const [r, b] = await queued(async () => { const x = await fetch(url, { headers: { 'X-Trx-Token': net.token } }); return [x, x.ok ? await x.blob() : null] })
    if (!r.ok) throw { status: r.status, why: 'The host refused the download (' + r.status + ').' }
    const a = document.createElement('a')
    a.href = URL.createObjectURL(b); a.download = name; a.click()
    setTimeout(() => URL.revokeObjectURL(a.href), 30000)
  } catch (e) { fail(e) }
}
const download = p => saveAs('/v1/web/fs/file?path=' + encodeURIComponent(p), base(p))
async function hostUpdate(f) {                                    // the .txu goes to a drive of the board, then the host's own update flow runs and asks at the board
  const vol = S.vols?.find(v => !/flash/i.test(v.name))?.path
  if (!vol) return toast('No drive for the update file.')
  const target = vol + '/' + f.name                                    // the drive's root: the board's text entry is not opened for a folder nobody asked for
  const u = { name: f.name, sent: 0, total: f.size, abort: {} }; S.ups.push(u); render()
  try { await upload(target, f, (a, b) => { u.sent = a; u.total = b; render() }, null, true); u.done = true; render() } catch (e) { u.err = e.why; render(); return }
  act('firmware.update', { path: target }, 'The board asks before it writes')
}
async function romDrop(files) {                                     // ROM files go into a folder of their own on a drive, then the board's import shows what each core gets
  const vol = S.vols?.find(v => !/flash/i.test(v.name))?.path || (S.vols = (await list('media').catch(() => ({}))).items)?.find(v => !/flash/i.test(v.name))?.path
  if (!vol) return toast('Put a card or stick into the board first.')
  const wait = async (item, path) => {                                     // the page Cores and ROMs may still be reading (again, after an import): wait for it, before the files and after them
    for (let t = 0; ; t++) {
      try { return await op(item, { path }) } catch (e) { if (t > 40 || !/busy/.test(e.why)) throw e }
      await new Promise(ok => setTimeout(ok, 1000))
    }
  }
  try {
    await wait('roms.drop', vol)
    let i = 0
    for (const f of files) { toast('Sending ' + ++i + ' of ' + files.length + ': ' + f.name); await upload(vol + '/trx64-rom-drop/' + f.name, f, null, {}, true) }
    await wait('roms.import', vol + '/trx64-rom-drop'); follow('roms.import')
  } catch (e) { notDone(e) }
}
async function uploads(files) {
  if (S.tab === 'F8') return romDrop(files)
  for (const f of files) {
    const u = { name: f.name, sent: 0, total: f.size, abort: {} }, target = S.path.replace(/\/$/, '') + '/' + f.name
    S.ups.push(u); render()
    let over = false
    for (;;) {
      try { await upload(target, f, (a, b) => { u.sent = a; u.total = b; render() }, u.abort, over); u.done = true; break } catch (e) {
        if (e.status === 409 && !over && await new Promise(ok => { modal('Replace ' + f.name + '?', '<p>A file of this name is on the drive.</p>', 'Replace', () => ok(true)); dialog.addEventListener('close', () => ok(false), { once: true }) })) { over = true; continue }
        u.err = e.status === -1 ? 'Cancelled.' : e.status === 423 && /refused/.test(e.why) ? 'Cancelled on the board.' : e.status === 409 ? 'Kept the file on the board.' : e.status === 507 ? 'The medium is full.' : e.status === 413 ? 'Too large for this folder.' : e.why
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
  const pr = e.target.closest('.ovr[data-pickrow]')
  if (pr) return board(pr.classList.contains('selected') && pr.dataset.pickgo ? { do: 'activate', item: pr.dataset.pickrow } : { do: 'select', item: pr.dataset.pickrow })      // a click moves the board's cursor; a second click on a plain choice chooses it
  const ov = e.target.closest('.ovr[data-bov]')
  if (ov) return boardRow(+ov.dataset.bov, ov.classList.contains('selected') && (ov.dataset.act === '2' || ov.classList.contains('off')))       // a click moves the board's cursor; a second click on a row that acts does it (a locked one answers why)
  const sr = e.target.closest('[data-sysrow]')
  if (sr) return board({ do: 'select', item: sr.dataset.sysrow })                                   // a click on a row of F8 moves the board's cursor there
  const mk = e.target.closest('input[data-mark]')
  if (mk) return board({ do: 'op', item: 'browse.mark', args: { ident: mk.dataset.mark } }).then(r => { if (!r) { redraw(); render() } })        // T393: the tick box shows the board's mark
  const fr = e.target.closest('[data-file]')
  const view = () => { if (innerWidth <= 980) $('aside')?.scrollIntoView({ block: 'nearest' }) }
  if (g) { selectRow('reg', g.dataset.reg, { do: 'select', item: 'reg:' + g.dataset.reg }); view(); return }
  if (r) { const i = index(r.dataset.id); selectRow('menu', r.dataset.id, { do: 'select', item: '#' + i, value: entry(r.dataset.id)?.name || '' }); view(); return }
  if (fr) selectRow('file', fr.dataset.file, { do: 'select', item: '=', value: fr.dataset.file })
}
async function openSearch(text) {                                   // the page's search field IS the board's search overlay: typing here opens it there and fills it, the dialog shows its result list
  if (net.snap?.modal?.ov !== 'search') {
    if (!await board({ do: 'key', key: 'find' })) return
    for (let i = 0; i < 40 && net.snap?.modal?.ov !== 'search'; i++) await pause(100)
  }
  if (net.snap?.modal?.ov === 'search' && text) { sentTexts.add(text); await board({ do: 'text', value: text }) }
}
document.oninput = e => {
  if (e.target.id === 'search' && (S.tab === 'F1' || S.tab === 'F7')) { const v = e.target.value; e.target.value = ''; openSearch(v); return }
  if (e.target.id !== 'search') return
  S.search = e.target.value; const pos = e.target.selectionStart; render(); $('#search').focus(); $('#search').setSelectionRange(pos, pos)
}
document.onchange = e => {
  const { id, value } = e.target
  if (id === 'upload' || id === 'txu') { const files = [...e.target.files]; e.target.value = ''; return id === 'upload' ? uploads(files) : files[0] && hostUpdate(files[0]) }
  redraw()
  if (id === 'regfilter') { S.regFilter = value; return render() }
  if (id === 'drive') return cdTo(value)
  if (id === 'boot') return act('settings.set', { name: 'settings.boot', value }, 'Power on: ' + value)
  if (e.target.dataset.set) return act('settings.set', { name: e.target.dataset.set, value }).then(() => refresh())
  if (e.target.dataset.cfg) return act('config.set', { entry: S.cfgId, key: e.target.dataset.cfg, value, config: S.cfgName }).then(() => coreSettings(S.cfgId, S.cfgName))
}
document.onkeydown = e => {
  if (dialog.open) return
  if (e.key in tabsNow()) { e.preventDefault(); return go(e.key) }
  if (e.target.closest('input,select,button,textarea')) return
  const rows = [...document.querySelectorAll('tr[data-id]')]
  if (!rows.length) return
  const i = rows.findIndex(r => r.dataset.id === S.sel)
  if (e.key === 'Enter' && e.target.closest('tr')) { action(S.tab === 'F7' ? 'configs' : 'start', e.target.closest('tr').dataset.id); return }
  if (e.key === ' ' && e.target.closest('tr')) { e.preventDefault(); e.target.closest('tr').click(); return }
  if (e.key === 'ArrowDown' || e.key === 'ArrowUp') {
    e.preventDefault(); const r = rows[i + (e.key === 'ArrowDown' ? 1 : -1)]
    if (r) { const i = index(r.dataset.id); selectRow('menu', r.dataset.id, { do: 'select', item: '#' + i, value: entry(r.dataset.id)?.name || '' }); $('tr.selected')?.focus() }
  }
}
for (const type of ['dragover', 'dragleave', 'drop']) document.addEventListener(type, e => {
  const zone = e.target.closest?.('.drop')
  if (!zone) return
  e.preventDefault(); zone.classList.toggle('over', type === 'dragover')
  if (type === 'drop') uploads([...e.dataTransfer.files])
})

// F7: a row is taken by its handle, with a mouse anywhere on the row. It comes loose and follows the pointer, the others make room, and the drop is one move (moveTo).
let drag = null
function dragEnd() {
  if (!drag) return
  cancelAnimationFrame(drag.raf); drag.ghost?.remove(); drag = null; S.drag = false; redraw()
  document.body.classList.remove('dragging')
}
function dragLoose() {
  const r = drag.row, b = r.getBoundingClientRect(), t = document.createElement('table'), c = r.cloneNode(true)
  drag.off = drag.y0 - b.top; drag.h = b.height; S.drag = true; drag.rev = S.menu.rev
  ;[...r.cells].forEach((x, i) => { c.cells[i].style.width = x.getBoundingClientRect().width + 'px' })
  t.className = 'ghost'; t.append(c); t.style.left = b.left + 'px'; t.style.width = b.width + 'px'
  drag.ghost = t; document.body.append(t); document.body.classList.add('dragging'); r.classList.add('moving')
  getSelection()?.removeAllRanges()
  dragStep()
}
function dragStep() {                                               // every frame: the row in the hand, the gap, and the page when the pointer is at its edge
  if (!drag?.ghost) return
  const y = drag.y, edge = 60
  if (y < edge) scrollBy(0, -Math.ceil((edge - y) / 4)); else if (y > innerHeight - edge) scrollBy(0, Math.ceil((y - innerHeight + edge) / 4))
  drag.ghost.style.top = y - drag.off + 'px'
  const mid = y - drag.off + drag.h / 2, r = drag.row, at = x => { const b = x.getBoundingClientRect(); return b.top + b.height / 2 }
  while (r.previousElementSibling && mid < at(r.previousElementSibling)) r.previousElementSibling.before(r)
  while (r.nextElementSibling && mid > at(r.nextElementSibling)) r.nextElementSibling.after(r)
  drag.raf = requestAnimationFrame(dragStep)
}
document.addEventListener('pointerdown', e => {
  const r = S.tab === 'F7' && !drag && e.button === 0 && e.target.closest('tr[data-id]')
  if (!r || !(e.target.closest('.grip') || (e.pointerType === 'mouse' && !e.target.closest('button,a,input,select')))) return
  drag = { id: e.pointerId, row: r, y0: e.clientY, y: e.clientY }
})
document.addEventListener('pointermove', e => {
  if (!drag || drag.id !== e.pointerId) return
  drag.y = e.clientY
  if (drag.ghost || Math.abs(drag.y - drag.y0) < 5) return
  if (!drag.row.isConnected) drag.row = document.querySelector(`tr[data-id="${CSS.escape(drag.row.dataset.id)}"]`)       // drawn anew between the press and the first move
  if (!drag.row) return dragEnd()
  document.documentElement.setPointerCapture(e.pointerId)            // not the row: it changes its place in the document
  dragLoose()
})
document.addEventListener('pointerup', e => {
  if (!drag || e.pointerId !== drag.id) return
  const { ghost, row: r, rev } = drag, id = r.dataset.id, to = ghost ? [...r.parentNode.children].indexOf(r) : -1
  dragEnd()
  if (!ghost) return
  if (rev !== S.menu.rev) { toast('The list has changed on the board.'); return render() }
  moveTo(id, to)
})
document.addEventListener('pointercancel', () => { if (drag) { dragEnd(); render() } })
document.addEventListener('keydown', e => { if (e.key === 'Escape' && drag) { dragEnd(); render() } })
document.addEventListener('dragstart', e => { if (e.target.closest?.('tr[data-id]')) e.preventDefault() })                  // the browser's own drag of an icon or of selected text

// ---- the client's events -------------------------------------------------------------------------------------------
let lastRev = 0
on('conn', ({ was, now }) => { if (now === 'online') { if (was === 'away') toast('The host is back.'); refresh() } else boardDialog(); render() })
on('hello', () => render())
on('taken', () => { if (dialog.open) dialog.close(); boardDialog(); render(); if (!net.taken) refresh() })        // T360 D14: another device took the page (the view says so) or this one took it back
on('auth', () => { S.menu = S.vols = S.list = null; if (net.token) refresh(); boardDialog(); render() })      // a new access key: a question that was open here goes with it
on('key', () => render())
document.addEventListener('submit', e => { if (e.target.id === 'keyform') { e.preventDefault(); signIn(e.target) } })
on('snap', m => { followNote(m); syncBoard(); if (m.rev !== lastRev) { lastRev = m.rev; if (waitFor && waitFor.menu === null) { waitFor = null; refresh() } else if (!dialog.open && (S.tabChanged || !S.menu)) later(); S.tabChanged = false }; boardDialog(); render(); poll() })
on('toast', m => setTimeout(() => net.snap?.dialog || toast(m.text), 300))               // the state that belongs to the note follows it by a moment: a note that a dialog or a panel then shows is not repeated, nor the board's words for its own keys ("DEL again deletes ...") while the question is up
on('closed', () => later())
on('job', () => { if (S.tab === 'F5' || S.tab === 'F6' || S.tab === 'F3' || S.tab === 'F1' || S.tab === 'F7') later() })
document.addEventListener('visibilitychange', () => { if (!document.hidden) probe() })

await probe()
if (net.token) { openWs(); if (net.snap) syncBoard(); refresh() } else render()
