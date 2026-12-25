// The page's F5 (the registry), F8 (the host's rows) and the details of F1 (T360 B). What the host knows comes from /v1/web/registry, /roms and /settings; every change is an intent.
// `h` is the view helpers of app.js: esc, btn, row, size, S, act, modal, toast, get, call.
const when = t => t ? new Date(t * 1000).toISOString().slice(0, 16).replace('T', ' ') + ' UTC' : ''
const markName = { '': 'New', installed: 'Installed', update: 'Update', test: 'Test', host: 'Host update', 'no source': 'No registry' }

// ---- the registry rows ------------------------------------------------------------------------------------------------
export const regRow = (R, file) => R?.rows?.find(r => r.kind === 'core' && r.id.split('@')[0] === file.replace(/\.cor$/i, '') && r.installed)
export function regFacts(h, R, file) {
  const { esc, row } = h
  if (!R) return ''
  if (R.error || R.state === 'closed' || R.state === 'noclient') return row('Registry', `<small>${esc(R.why || 'not available')}</small>`)
  const r = regRow(R, file)
  if (!r) return R.rows ? row('Registry', '<small>Not from a registry</small>') : row('Registry', '<small>Reading…</small>')
  return row('Registry', esc(R.sources?.[r.src]?.name || r.origin || '—')) + row('Installed', esc(r.installed || '—')) + row('In the registry', esc(r.version || '—')) +
    row('State', esc(markName[r.mark] ?? r.mark)) + (r.size ? row('Package', h.size(r.size)) : '') + (R.time ? `<div class="meta">Registries read ${when(R.time)}</div>` : '')
}
export function romFacts(h, X) {
  const { esc, row } = h
  if (!X) return row('ROMs', '<small>Reading…</small>')
  if (X.error) return row('ROMs', `<small>${esc(X.why)}</small>`)
  if (!X.known) return row('ROMs', '<small>This core states no ROM needs</small>')
  if (!X.rows.length) return row('ROMs', '<small>None needed</small>')
  return `<div class="label">ROMs in ${esc(X.folder)} · ${X.have} of ${X.need} needed</div>` + X.rows.map(r => row(esc(r.role) + (r.required ? '' : ' <small>(optional)</small>'),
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
  if (R.state !== 'list') return '<section class="panel"><h2>Loading…</h2></section>'
  const q = S.search.toLowerCase(), f = S.regFilter || ''
  const list = R.rows.filter(r => (!q || r.name.toLowerCase().includes(q)) && (!f || (f === 'new' ? !r.installed && r.mark !== 'no source' : f === 'update' ? r.mark === 'update' : !!r.installed)))
  if (!list.some(r => r.id === S.regSel)) S.regSel = list[0]?.id || ''
  const n = R.rows.find(r => r.id === S.regSel)
  const busy = R.busy || (net_jobs(h).length > 0)
  const rows = list.map(r => `<tr data-reg="${esc(r.id)}" tabindex="0" class="${r.id === S.regSel ? 'selected' : ''}"><td><div class="machine">${esc(r.name)}${r.kind === 'host' ? '<span class="tag">Host</span>' : ''}</div></td>
 <td class="meta optional">${esc(r.version || '—')}</td><td class="optional">${esc(r.installed || '—')}</td><td><span class="${r.mark === 'installed' ? 'ready' : r.mark === 'update' ? 'warn' : ''}">${esc(markName[r.mark] ?? r.mark)}</span></td>
 <td>${r.src < 0 ? '' : btn('reginstall', r.mark === 'update' ? 'Update' : r.installed ? 'Reinstall' : 'Install', r.id, 'start', busy || (r.kind === 'host' && false))}</td></tr>`).join('')
  const why = n && n.failed ? `<p class="warn">${esc(n.failed)}</p>` : ''
  const aside = n ? `<aside class="${S.expanded ? 'expanded' : ''}">${btn('expand', (S.expanded ? '− ' : '+ ') + esc(n.name) + ' · Details', '', 'mobile-detail')}<section><div class="label">Selected</div><h2>${esc(n.name)}</h2>
 ${row('Registry', esc(R.sources?.[n.src]?.name || n.origin || '—'))}${row('In the registry', esc(n.version || '—'))}${row('Installed', esc(n.installed ? n.installed + (n.medium ? ' on ' + n.medium : '') : '—'))}
 ${row('State', esc(markName[n.mark] ?? n.mark))}${n.size ? row('Package', h.size(n.size)) : ''}${why}
 ${n.src >= 0 ? btn('reginstall', n.mark === 'update' ? 'Update' : n.installed ? 'Reinstall' : 'Install', n.id, 'primary', busy) : '<p class="meta">No registry lists this core. Add its registry on the board (F8, Registries).</p>'}
 <div class="tools">${n.src >= 0 && n.kind === 'core' ? btn('regdown', 'Download only', n.id, '', busy) : ''}${n.installed && n.kind === 'core' ? btn('regremove', 'Remove', n.id, 'warn', busy) : ''}</div></section></aside>` : ''
  const bad = R.sources?.filter(s => !s.ok) || []
  return `${bad.map(s => `<section class="panel"><span class="warn">${esc(s.name)} was not read: ${esc(s.why)}</span></section>`).join('')}${R.note ? `<p class="meta">${esc(R.note)}</p>` : ''}
 <div class="layout"><div class="panel"><table><thead><tr><th>Core</th><th class="optional">Registry</th><th class="optional">Installed</th><th>State</th><th>Action</th></tr></thead><tbody>${rows}</tbody></table>
 ${!list.length ? '<section>No matching cores.</section>' : ''}</div>${aside}</div>
 <p class="meta">Registries read ${esc(when(R.time) || 'never')} ${btn('regread', 'Read again', '', 'plain', busy)} ${R.updates ? btn('regall', 'Update all (' + R.updates + ')', '', 'start', busy) : ''}</p>`
}
const net_jobs = h => (h.net.snap?.jobs || []).filter(j => ['queued', 'running', 'asking'].includes(j.phase))
export const regTools = h => `<select aria-label="Filter" id="regfilter">${[['', 'All'], ['new', 'New'], ['update', 'Updates'], ['installed', 'Installed']].map(([v, t]) => `<option value="${v}" ${v === (h.S.regFilter || '') ? 'selected' : ''}>${t}</option>`).join('')}</select>`

export async function regAct(h, a, id) {
  const { act, modal, toast } = h
  const op = a === 'regremove' ? 'web.reg.remove' : a === 'regall' ? 'web.reg.all' : a === 'regdown' ? 'web.reg.download' : 'web.reg.install'
  const args = id ? { id } : {}, call = medium => act(op, medium ? { ...args, medium } : args, a === 'regremove' || a === 'regall' ? '' : 'Started')
  try {
    const r = await h.op(op, args)
    if (r.r === 'refused' && /^home:/.test(r.why || '')) {
      const media = r.why.slice(5).split(',').filter(Boolean)
      return modal('Where do cores go?', `<p>Choose the drive for new cores. It is kept for this session.</p><select aria-label="Drive">${media.map(m => `<option>${h.esc(m)}</option>`).join('')}</select>`, 'Install', v => call(v))
    }
    if (r.r === 'taken' || r.r === 'asked') { if (a !== 'regremove' && a !== 'regall') toast('Started'); return h.after() }
    toast(r.why || ('Not done: ' + r.r))
  } catch (e) { h.fail(e) }
}

// ---- F8 ------------------------------------------------------------------------------------------------------------
// The rows are the board's own, on the board's five tabs (X.tabs, and `tab` of each row from hc_set_kinds_of_tab). A toggle flips; a choice has a left and a right arrow when the board steps it
// to the left too (`prev`), else one button that steps on; a button runs the board's action (the ones with a question ask on the board and here).
const subTitle = { 'settings/wifi': 'WiFi', 'settings/eth': 'Ethernet', net: 'Network state' }
const direct = { 'settings.power_cycle': 'powercycle', 'settings.power_off': 'poweroff', 'settings.webrevoke': 'revoke', 'settings.report': 'report' }   // the page's own ops (asked on both sides) and the download
export function sysView(h) {
  const { S, esc, btn, row } = h, X = S.set
  if (!X) return '<section class="panel"><h2>Loading…</h2></section>'
  if (X.error) return `<section class="panel"><h2>${esc(X.why || 'Something went wrong.')}</h2><p>${btn('retry', 'Refresh', '', 'start')}</p></section>`
  const tab = S.sysTab || 0
  const tabs = `<div class="systabs" role="group" aria-label="System tabs">${X.tabs.map((t, i) => btn('systab', esc(t), String(i), i === tab ? 'active' : '')).join('')}</div>`
  const line = it => {
    const v = esc(it.value), t = esc(it.title)
    if (direct[it.id]) return row(t, btn(direct[it.id], it.id === 'settings.report' ? 'Download' : t, '', 'start' + (it.id === 'settings.report' ? '' : ' warn')))
    if (it.kind === 0) return row(t, `<span>${v || '—'}</span>`)
    if (it.kind === 1) return row(t, btn('setgo', it.on ? 'On' : 'Off', it.id, 'start', !it.enabled))
    if ((it.kind === 3 || it.kind === 2) && it.prev && it.id !== 'settings.hdmi') return row(t, `<span class="tools">${btn('setprev', '◂', it.prev, 'start', !it.enabled)}<span>${v || '—'}</span>${btn('setgo', '▸', it.id, 'start', !it.enabled)}</span>`)
    if (it.kind === 3) return row(t, btn('setgo', (v || '—') + ' ▸', it.id, 'start', !it.enabled))
    if (it.kind === 2 || it.kind === 4) return row(t, `<span>${v || '—'}</span>` + btn('setval', 'Change', it.id, 'start', !it.enabled))
    return row(t, it.action ? btn('setgo', 'Open on the board', it.id, 'start', !it.enabled) : '')
  }
  const mine = X.items.filter(it => it.page === 'settings' && it.tab === tab && (it.visible || it.kind === 5))
  let body = `<div class="panel"><section>${mine.map(line).join('') || '<p class="meta">Nothing on this tab.</p>'}</section></div>`
  if (tab === 1) {                                                 // the network tab also shows the state of the WiFi and the Ethernet (what the board's pages say)
    for (const [p, t] of Object.entries(subTitle)) {
      const rows = X.items.filter(it => it.page === p && it.visible && it.kind === 0)
      if (rows.length) body += `<p></p><div class="panel"><section><div class="label">${t}</div>${rows.map(line).join('')}</section></div>`
    }
  }
  if (tab === 0) body += `<p></p><div class="panel"><section><div class="label">Host</div>${row('Update the host', btn('hostupdate', 'Choose a .txu file', '', 'start') + '<input id="txu" type="file" accept=".txu" hidden>')}</section></div>`
  return tabs + body
}

export async function sysAct(h, a, id) {
  const { S, act, modal, toast, esc } = h
  const it = S.set?.items.find(x => x.id === id)
  switch (a) {
    case 'systab': S.sysTab = +id; return h.render()
    case 'powercycle': return act('web.sys.power', {}, '')
    case 'poweroff': return act('web.sys.power', { off: 'true' }, '')
    case 'revoke': return act('web.sys.revoke', {}, '')
    case 'report': return h.download('/v1/report', 'trx64-report.txt')
    case 'hostupdate': return document.querySelector('#txu').click()
    case 'setprev': { const r = await h.op(id).catch(h.fail); if (r) { toast(r.r === 'taken' ? '' : (r.why || '')); await h.after() } return }
    case 'setgo': { const r = await h.call('POST', '/v1/ui/intent', { do: 'activate', item: id }).catch(h.fail); if (r) { toast(r.why || ''); await h.after() } return }
    case 'setval': return modal(it.title, `<input aria-label="${esc(it.title)}" value="${esc(it.value)}">`, 'Save', async v => {
      const r = await h.call('POST', '/v1/ui/intent', { do: 'set', item: id, value: v }).catch(h.fail)
      if (r) { toast(r.r === 'taken' ? 'Saved' : (r.why || 'Not saved')); await h.after() }
    })
  }
}
