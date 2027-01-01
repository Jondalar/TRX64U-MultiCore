// The page's F5 (the registry), F8 (the host's rows) and the details of F1 (T360 B). What the host knows comes from the lists cores, roms, settings and f8; every change is an operation (T389).
// `h` is the view helpers of app.js: esc, btn, row, size, S, act, modal, toast, get, call.
const when = t => t ? new Date(t * 1000).toISOString().slice(0, 16).replace('T', ' ') + ' UTC' : ''
const markName = { '': 'New', installed: 'Installed', update: 'Update', test: 'Test', 'host update': 'Host update', 'not newer': 'Not newer', 'no source': 'No source', 'needs fw': 'Needs firmware', 'no fit': 'Does not fit', skipped: 'Skipped' }

// What RETURN does on a row is the board's answer (`act`: install, update, bind; '' = it refuses the row), never the page's guess. Where it refuses, the reason stands in the button's place:
// flags 8 = installed from another registry, 32 = the list's patch is newer than the installed one, 64 = the installed patch fits and stays (regclient.h).
const regState = r => r.flags & 8 && !r.mark ? '—' : markName[r.mark] ?? r.mark                // the id is installed from another registry: this row is neither new nor installed
const regLabel = r => r.mark === 'skipped' ? 'Install' : r.act === 'update' ? 'Update' : r.installed ? 'Reinstall' : 'Install'
const regKept = r => r.needs && r.flags & 64 && !r.act
const regShort = r => r.flags & 128 || r.src < 0 ? '' : r.flags & 8 ? 'Other registry' : r.mark === 'not newer' ? 'Not newer' : regKept(r) && (r.flags & 32 || r.mark === 'no source') ? 'New one does not fit' : 'Up to date'
const regWhy = r => r.flags & 128 ? 'The file is being read: its version and mark follow.' : r.src < 0 ? 'No registry lists this core. Add its registry on the board (F8, Registries).' : r.flags & 8 ? 'Installed from another registry; this one does not replace it.' :
  r.mark === 'not newer' ? 'Not newer than the host that runs. Download only puts it on the medium.' : regKept(r) ? 'The installed version fits and stays.' : 'The registry has nothing newer.'

// ---- the registry rows ------------------------------------------------------------------------------------------------
export const regRow = (R, file) => R?.rows?.find(r => r.kind === 'core' && r.id.split('@')[0] === file.replace(/\.cor$/i, '') && r.installed)
export function regFacts(h, R, file) {
  const { esc, row } = h
  if (!R) return ''
  if (R.error || R.state === 'closed' || R.state === 'noclient') return row('Registry', `<small>${esc(R.why || 'not available')}</small>`)
  const r = regRow(R, file)
  if (R.state === 'noindex' || R.state === 'gate') return row('Registry', '<small>Not read yet (F5 reads it)</small>')
  if (!r) return R.rows ? row('Registry', '<small>Not from a registry</small>') : row('Registry', '<small>Reading…</small>')
  return row('Registry', esc(r.site || R.sources?.[r.src]?.name || r.origin || '—')) + row('Installed', esc(r.installed || '—')) + row('In the registry', esc(r.version || '—')) +
    row('State', esc(regState(r))) + (r.size ? row('Package', h.size(r.size)) : '') + (R.time ? `<div class="meta">Registries read ${when(R.time)}</div>` : '')
}
export function romFacts(h, X) {
  const { esc, row } = h
  if (!X) return row('ROMs', '<small>Reading…</small>')
  if (X.error) return row('ROMs', `<small>${esc(X.why)}</small>`)
  if (!X.known) return row('ROMs', '<small>This core states no ROM needs</small>')
  if (!X.rows.length) return row('ROMs', '<small>None needed</small>')
  return `<div class="meta">${esc(X.folder)} · ${X.have} of ${X.need} needed</div>` + X.rows.map(r => row(esc(r.role) + (r.required ? '' : ' <small>(optional)</small>'),
    `<span class="${r.present ? 'ready' : 'warn'}">${r.present ? 'Present' : 'Missing'}</span><small>${esc(r.names.join(' or '))}</small>`)).join('')
}

// ---- F5 ------------------------------------------------------------------------------------------------------------
export function regView(h) {
  const { S, esc, btn, row } = h, R = S.reg
  if (!R) return '<section class="panel"><h2>Loading…</h2></section>'
  if (R.error) return `<section class="panel"><h2>${esc(R.why || 'The registry is not available.')}</h2><p>${btn('retry', 'Try again', '', 'start')}</p></section>`
  if (R.state === 'reading') {
    const rd = R.read || {}
    return `<section class="panel"><h2>Reading the registries…</h2><p class="meta">${esc(rd.name ? 'Source ' + (rd.src + 1) + ' of ' + rd.nsrc + ': ' + rd.name : 'Checking the connection')}</p><progress ${rd.total ? `value="${rd.done}" max="${rd.total}"` : ''}></progress></section>`
  }
  if (R.state === 'noclient') return `<section class="panel"><h2>The registry client could not be loaded.</h2><p>${esc(R.why)}</p><p>${btn('retry', 'Try again', '', 'start')}</p></section>`
  if (R.state === 'gate') {
    const g = R.gate || {}, c = (ok, t) => row(t, `<span class="${ok ? 'ready' : 'warn'}">${ok ? 'Ready' : 'Missing'}</span>`)
    return `<section class="panel"><h2>Nothing can be downloaded yet.</h2><div>${c(g.network, 'Network')}${c(g.clock, 'Clock')}${c(g.tls, 'TLS')}${c(g.random, 'Random generator')}</div><p>${esc(g.why || '')}</p><p>${btn('regread', 'Check again', '', 'start')}</p></section>`
  }
  if (R.state === 'noindex') return `<section class="panel"><h2>No registry answered.</h2><p>${esc(R.why || 'Check the network.')}</p><p>${btn('regread', 'Read again', '', 'start')}</p></section>`
  const again = R.state === 'reading' && R.rows?.length > 0      // the kept list stays while the board reads
  if (R.state !== 'list' && !again) return '<section class="panel"><h2>Loading…</h2></section>'
  const q = S.search.toLowerCase(), f = S.regFilter || ''
  const list = R.rows.filter(r => (!q || r.name.toLowerCase().includes(q)) && (!f || (f === 'new' ? !r.installed && r.mark !== 'no source' : f === 'update' ? r.mark === 'update' : !!r.installed)))
  if (!R.rows.some(r => r.id === S.regSel)) S.regSel = list[0]?.id || ''       // the board's row stays the selected one, also when the filter hides it
  const n = R.rows.find(r => r.id === S.regSel)
  const busy = R.busy || again || (net_jobs(h).length > 0)
  const rows = list.map(r => `<tr data-reg="${esc(r.id)}" tabindex="0" class="${r.id === S.regSel ? 'selected' : ''}"><td><div class="machine noicon"><span class="nm">${esc(r.name)}</span>${r.kind === 'host' ? '<span class="tag">Host</span>' : r.kind === 'patch' ? '<span class="tag">Patch</span>' : ''}</div></td>
 <td class="meta optional">${esc(r.version || '—')}</td><td class="optional">${esc(r.installed || '—')}</td><td><span class="${r.mark === 'installed' ? 'ready' : ['update', 'needs fw', 'no fit'].includes(r.mark) ? 'warn' : ''}">${esc(regState(r))}</span></td>
 <td class="regact">${r.act ? btn('reginstall', regLabel(r), r.id, 'start', busy) : r.mark === 'not newer' ? btn('regdown', 'Download only', r.id, 'start', busy) : `<small>${regShort(r)}</small>`}</td></tr>`).join('')
  const why = n && (n.failed || n.needs) ? `<p class="warn">${esc(n.failed || n.needs)}</p>` : ''
  const aside = n ? `<aside class="${S.expanded ? 'expanded' : ''}">${btn('expand', (S.expanded ? '− ' : '+ ') + esc(n.name) + ' · Details', '', 'mobile-detail')}<section><div class="label">Selected</div><h2>${esc(n.name)}</h2>
 ${row('Registry', esc(n.site || R.sources?.[n.src]?.name || n.origin || '—'))}${row('In the registry', esc(n.version || '—'))}${row('Installed', esc(n.installed ? n.installed + (n.medium ? ' on ' + n.medium : '') : '—'))}
 ${n.before ? row('Version before', esc(n.before)) : ''}${n.skipped ? row('Left out by Update all', esc(n.skipped)) : ''}${row('State', esc(regState(n)))}${n.size ? row('Package', h.size(n.size)) : ''}${why}
 ${n.act ? btn('reginstall', regLabel(n), n.id, 'primary', busy) : `<p class="meta">${regWhy(n)}</p>`}
 <div class="tools">${(n.act && n.kind === 'core') || n.mark === 'not newer' ? btn('regdown', 'Download only', n.id, '', busy) : ''}${n.before && !(n.flags & 136) ? btn('regprevious', 'Change to ' + esc(n.before), n.id, '', busy) : ''}${n.flags & 1 && !(n.flags & 136) && n.kind !== 'host' ? btn('regremove', 'Remove', n.id, 'warn', busy) : ''}</div></section></aside>` : ''
  const bad = R.sources?.filter(s => !s.ok) || []
  const doing = R.cores ? `<p class="meta">Reading core ${esc(R.cores.k)} of ${esc(R.cores.n)} <progress value="${parseInt(R.cores.k) - 1}" max="${parseInt(R.cores.n)}"></progress></p>` : again ? '<p class="meta">Reading the registries <progress></progress></p>' : ''
  return `${doing}${bad.map(s => `<section class="panel"><span class="warn">${esc(s.name)} was not read: ${esc(s.why)}</span></section>`).join('')}${R.note && R.note !== h.net.snap?.dl?.note ? `<p class="meta note">${esc(R.note)}</p>` : ''}
 <div class="layout"><div class="panel"><table><thead><tr><th>Core</th><th class="optional">Registry</th><th class="optional">Installed</th><th>State</th><th>Action</th></tr></thead><tbody>${rows}</tbody></table>
 ${!list.length ? '<section>No matching cores.</section>' : ''}</div>${aside}</div>
 <p class="meta">Registries read ${esc(when(R.time) || 'never')} ${btn('regread', 'Read again', '', 'plain', busy)} ${R.updates ? btn('regall', 'Update all (' + R.updates + ')', '', 'start', busy) : ''}</p>`
}
const net_jobs = h => (h.net.snap?.jobs || []).filter(j => ['queued', 'running', 'asking'].includes(j.phase))
export const regTools = h => `<select aria-label="Filter" id="regfilter">${[['', 'All'], ['new', 'New'], ['update', 'Updates'], ['installed', 'Installed']].map(([v, t]) => `<option value="${v}" ${v === (h.S.regFilter || '') ? 'selected' : ''}>${t}</option>`).join('')}</select>`

// F5: the operations on a row of the list cores. Their questions and progress come back in the board's state and show on both sides.
export function regAct(h, a, id) {
  if (a === 'regall') return h.act('cores.update_all', {})
  return h.act({ reginstall: 'cores.install', regdown: 'cores.download', regremove: 'cores.remove', regprevious: 'cores.previous' }[a], { id })
}

// ---- F8 ------------------------------------------------------------------------------------------------------------
// The rows are the board's own, on the board's five tabs (X.tabs, and `tab` of each row from hc_set_kinds_of_tab). A toggle flips; a choice is picked from its values (`choices` of
// the list settings); a button calls its operation (the ones with a question ask on the board and here).
const OPS = { 'settings.mcfolder': ['folder.move', { path: '' }], 'settings.setup': ['setup.start'], 'settings.format': ['flash.format'], 'settings.freelost': ['flash.free'], 'settings.compact': ['flash.compact'],
  'settings.delcopy': ['flash.delete_copy'], 'settings.power_cycle': ['board.power_cycle'], 'settings.power_off': ['board.power_off'], 'settings.webkey': ['access.key_new'] }
const direct = { 'settings.report': 'report' }                       // the page's own download of the board's report; every other row is the board's own action
// The board's own sub pages of F8 (WiFi, Ethernet, Cores and ROMs): drawn from the board's snapshot (the rows it shows, the actions it offers there), every control is the board's own.
const SUB = { 'settings/wifi': ['WiFi', 'wifi.'], 'settings/eth': ['Ethernet', 'eth.'], 'settings/cores': ['Cores and ROMs', 'cores.'] }
export const subScreen = h => SUB[h.net.snap?.screen]
function subView(h) {
  const { esc, btn, row } = h, s = h.net.snap, [t, pre] = SUB[s.screen]
  const line = it => {
    const v = esc(it.value || ''), ti = esc(it.title)
    if (it.kind === 'toggle') return row(ti, btn('setgo', it.on ? 'On' : 'Off', it.id, 'start', !it.enabled))
    if (it.kind === 'text' || it.kind === 'value') return row(ti, `<span class="tools"><span>${v || '—'}</span>${btn('setval', 'Change', it.id, 'start', !it.enabled)}</span>`)
    if (it.kind === 'choice') return row(ti, btn('setgo', (v || '—') + ' ▸', it.id, 'start', !it.enabled))        // a list of the board opens (WiFi, its pick)
    return row(ti, `<span>${v || '—'}</span>`)
  }
  const ops = (s.ops || []).filter(o => o.id.startsWith(pre) && !s.items?.some(i => i.act === o.id && ['toggle', 'choice', 'text', 'value'].includes(i.kind)))      // a row that has the action itself is its button
    .map(o => btn('bop', esc(o.title), o.id, 'start' + (o.destructive ? ' warn' : ''), s.items?.find(i => i.act === o.id)?.enabled === false)).join('')
  const lines = (s.lines || []).map(l => `<div class="meta">${esc(l)}</div>`).join('')
  return `<div class="systabs">${btn('bback', '◂ System', '', 'start')}<h2>${t}</h2></div>
 <div class="panel"><section>${(s.items || []).map(line).join('') || '<p class="meta">Nothing here.</p>'}${lines ? `<p></p>${lines}` : ''}</section>${ops ? `<section><div class="tools">${ops}</div></section>` : ''}</div>${pre === 'cores.' ? '<div class="drop">Drop ROM files here: each goes to the cores that need it. <button data-a="upload">Choose files</button></div>' : ''}`
}
export function sysView(h) {
  if (subScreen(h)) return subView(h)
  const { S, esc, btn, row } = h, X = S.set
  if (!X) return '<section class="panel"><h2>Loading…</h2></section>'
  if (X.error) return `<section class="panel"><h2>${esc(X.why || 'Something went wrong.')}</h2><p>${btn('retry', 'Refresh', '', 'start')}</p></section>`
  const tab = S.sysTab || 0
  const tabs = `<div class="systabs" role="group" aria-label="System tabs">${X.tabs.map((t, i) => btn('systab', esc(t), String(i), i === tab ? 'active' : '')).join('')}</div>`
  const line = it => {
    const v = esc(it.value), t = esc(it.title)
    if (direct[it.id]) return row(t, btn(direct[it.id], it.id === 'settings.report' ? 'Download' : t, '', 'start' + (it.id === 'settings.report' ? '' : ' warn')))
    if (it.id === 'settings.webpin') return row(t, `<span class="tools"><span class="akey">${v || '—'}</span>${btn('setgo', 'Change', it.id, 'start', !it.enabled)}</span>`)      // T360 D21: typed in the board's entry field, here or there
    if (it.id === 'settings.webkey') return row(t, `<span class="tools"><span class="akey">${v || '—'}</span>${btn('setgo', 'New key', it.id, 'start', !it.enabled)}</span>`)      // T360 D17: the board asks, here and there
    if (it.kind === 0) return row(t, `<span>${v || '—'}</span>`)
    if (it.kind === 1) return row(t, btn('setgo', it.on ? 'On' : 'Off', it.id, 'start', !it.enabled))
    if (it.choices) {
      const now = it.choices.find(c => c.toLowerCase() === it.value.toLowerCase()) ?? it.choices.find(c => it.value.toLowerCase().startsWith(c.toLowerCase()))
      return row(t, `<select data-set="${esc(it.id)}" aria-label="${t}" ${it.enabled ? '' : 'disabled'}>${now === undefined ? `<option selected disabled>${v}</option>` : ''}${it.choices.map(c => `<option ${c === now ? 'selected' : ''}>${esc(c)}</option>`).join('')}</select>`)
    }
    if (it.kind === 3) return row(t, btn('setgo', (v || '—') + ' ▸', it.id, 'start', !it.enabled))
    if (it.kind === 2 || it.kind === 4) return row(t, `<span class="tools"><span>${v || '—'}</span>${btn('setval', 'Change', it.id, 'start', !it.enabled)}</span>`)
    return row(t, it.action ? btn('setgo', 'Run', it.id, 'start', !it.enabled) : '')
  }
  // The rows are the board's own list for the tab, in its order (X.order, hc_set_kinds_of_tab) with its divider; the page keeps no list. A row is drawn from the declaration's item of the
  // same id; a registry or a network drive is a row of its own (the board's words for it). The board's selected row is `snap.sel`.
  const sel = h.net.snap?.sel, ord = X.order?.[tab] || { rows: [], div: -1 }
  const byId = new Map(X.items.filter(it => it.page === 'settings').map(it => [it.id, it]))
  const srow = (id, inner, k) => `<div class="row sysrow ${sel === id ? 'selected' : ''}" data-sysrow="${esc(id)}">${k ? inner.replace('<span>', `<span><kbd>${k}</kbd>`) : inner}</div>`
  const regs = ord.rows.filter(r => r.official !== undefined)
  const one = r => {
    if (r.official !== undefined) {
      const no = regs.indexOf(r) + 1, st = r.read ? 'Index read' : r.why ? `<span class="warn">${esc(r.why)}</span>` : 'Not read in this start'
      return srow(r.id, `<span class="reg"><small>${no}</small> <b>${esc(r.name)}</b> <span class="tag">${r.official ? 'Official' : 'Added'}</span><span class="meta">${esc(r.url)}</span><span class="meta">${st}</span></span>${r.official ? '<span class="meta">Stays: it has no DEL</span>' : btn('regrm', 'Remove', r.id, 'start warn')}`)
    }
    if (r.id.startsWith('settings.drive#')) return srow(r.id, `<span>${esc(r.name)}</span><span>${esc(r.value || '')}</span>`)
    const it = byId.get(r.id)
    return it ? srow(r.id, line(it).replace(/^<div class="row">/, '').replace(/<\/div>$/, ''), r.k) : ''
  }
  const parts = ord.rows.map((r, i) => (ord.div > 0 && i === ord.div ? '<div class="sysdiv"></div>' : '') + one(r))
  const D = X.data?.tab === tab ? X.data : 0, M = D?.map                // the data boxes of the board's tab, made by the functions that fill the board's own
  const dat = D ? D.boxes.map(b => `<div class="panel"><section>${M !== undefined ? row('Drive', `<span class="dmap">${[...M].map(c => `<i class="c${c}"></i>`).join('') || 'no map'}</span>`) + `<div class="row"><span class="meta">${D.leg.map((w, k) => `<i class="c${k}"></i>${esc(w)}`).join(' ')}</span></div>` : ''}${b.map(([l, v, t]) => row(esc(l), `<span class="t${t}">${esc(v)}</span>`)).join('')}</section></div><p></p>`).join('') : ''
  let body = dat + `<div class="panel"><section>${parts.join('') || '<p class="meta">Nothing on this tab.</p>'}</section></div>`
  if (tab === 0) body += `<p></p><div class="panel"><section><div class="label">Host</div>${row('Update the host', btn('hostupdate', 'Choose a .txu file', '', 'start'))}</section></div>`
  const hp = h.net.snap?.shelp
  return tabs + body + (hp ? `<p class="meta">${esc(hp)}</p>` : '')
}

// Network drive: the fields of netdrive.add, one name=value a line
const DRIVE = [['name', 'Name'], ['type', 'Type (smb or nfs)', 'smb'], ['server', 'Server'], ['path', 'Path'], ['user', 'User'], ['password', 'Password', '', 'password']]
function addDrive(h) {
  h.ask('Add a network drive', DRIVE.map(([, l, v, t]) => [l, v || '', t]), 'Add', (name, ...rest) =>
    h.act('netdrive.add', { name, fields: rest.map((v, i) => [DRIVE[i + 1][0], v]).filter(([, v]) => v).map(([k, v]) => k + '=' + v).join('\n') }))
}
// the access points the radio found: a click joins (the board asks for the key)
async function scan(h) {
  if (!await h.act('wifi.scan', {})) return
  await new Promise(f => setTimeout(f, 5000))
  try {
    const L = await h.get('/v1/list/wifi')
    h.S.aps = L.items
    h.sheet('Access points', L.items.map((x, i) => `<div class="row ovr"><span class="nm">${h.esc(x.name)} <small>${h.esc(x.auth)}</small></span><div class="tools">${h.btn('joinap', 'Join', String(i), 'start')}</div></div>`).join('') || '<p class="meta">None found.</p>')
  } catch (e) { h.fail(e) }
}

export async function sysAct(h, a, id) {
  const { S, modal, esc } = h
  const it = S.set?.items.find(x => x.id === id) || h.net.snap?.items?.find(x => x.id === id)
  const set = async value => { if (await h.act('settings.set', { name: id, value }, 'Saved')) await h.after() }
  switch (a) {
    case 'systab': return h.board({ do: 'key', key: String(+id + 1) })
    case 'regrm': {
      const name = S.set.order.flatMap(t => t.rows).find(r => r.id === id)?.name
      return h.act('registry.remove', { name })                    // the board asks; the question shows on both
    }
    case 'report': return h.download('/v1/report', 'trx64-report.txt')
    case 'hostupdate': return document.querySelector('#txu').click()
    case 'joinap': document.querySelector('dialog').close(); return h.act('wifi.join', { ssid: S.aps[+id].name })
    case 'setgo': {
      if (OPS[id]) return h.act(...OPS[id].length > 1 ? OPS[id] : [OPS[id][0], {}])
      if (it?.kind === 'toggle' || it?.kind === 1) return set(it.on ? 'off' : 'on')
      const open = { 'settings.wifi': 'settings/wifi', 'settings.eth': 'settings/eth', 'settings.cores': 'settings/cores' }[id]
      if (open) return h.board({ do: 'open', target: open })
      if (id === 'settings.esp') return h.pick('esp')
      if (id === 'settings.webpin') return h.ask('Web PIN', [['Four digits', '']], 'Save', v => h.act('access.pin', { pin: v }))
      if (id === 'settings.regadd') return h.ask('Add a registry', [['URL of its repository', '']], 'Add', v => h.act('registry.add', { url: v }))
      if (id === 'settings.ndadd') return addDrive(h)
      if (await h.board({ do: 'activate', item: id })) await h.after()          // a list of the board (its pick is an answer)
      return
    }
    case 'bop': {
      if (id === 'wifi.scan') return scan(h)
      if (id === 'wifi.manual') return h.ask('Enter an access point', [['Name', ''], ['Key', '', 'password']], 'Join', (ssid, key) => h.act('wifi.join', { ssid, key }))
      if (id === 'cores.folder') return h.pick('romdir')
      if (id === 'cores.import') return (await h.get('/v1/state/roms.folder').catch(() => ({}))).value ? h.act('roms.import', {}) : h.pick('roms')      // T414 D8, D9: the set folder, else one of yours
      return h.act(id === 'cores.delete' ? 'roms.clean' : id, {})
    }
    case 'setval': return modal(it.title, `<input aria-label="${esc(it.title)}" value="${esc(it.value)}">`, 'Save', set)
  }
}
