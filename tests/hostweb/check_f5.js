// The rows of F5 on the host's page against tests/hostweb/mock_host.py (REG_ROWS: every kind and mark), run in the page as a function body: views.py does it, or any browser's script console.
// Returns the failures, [] when all is well. The page must be on F5.
const bad = [], ok = (n, c) => { if (!c) bad.push(n) }
const tr = id => document.querySelector(`tr[data-reg="${id}"]`), act = id => tr(id)?.querySelector('[data-a=reginstall]')?.textContent || '', last = id => tr(id)?.lastElementChild.textContent.trim()
for (const [id, label, reason] of [['hostnew@0', 'Update'], ['p-holds@0', '', 'New one does not fit'], ['p-current@0', '', 'Up to date'], ['p-update@0', 'Update'], ['p-needs@0', 'Install'], ['p-nofit@0', 'Install'],
  ['c-nosrc@0', 'Reinstall'], ['c-skipped@0', 'Install'], ['c-other@0', '', 'Other registry'], ['c-loose@-', '', '']]) {
  ok(id + ' button: ' + act(id), act(id) === label)
  if (!label) ok(id + ' reason: ' + last(id), last(id) === reason)
}
// T391 D5: a host that is not newer says so and only downloads
const old = tr('hostold@0')
ok('hostold state: ' + old?.children[3]?.textContent, old?.children[3]?.textContent.trim() === 'Not newer')
ok('hostold has Install: ' + act('hostold@0'), !act('hostold@0'))
ok('hostold button: ' + last('hostold@0'), old?.querySelector('[data-a=regdown]')?.textContent === 'Download only')
// T412 S5: the row of a skipped version
ok('c-skipped state: ' + tr('c-skipped@0')?.children[3]?.textContent, tr('c-skipped@0')?.children[3]?.textContent.trim() === 'Skipped')
for (const e of document.querySelectorAll('tr[data-reg] .machine .nm')) ok('name column too narrow: ' + e.textContent + ' ' + e.getBoundingClientRect().width, e.getBoundingClientRect().height < 70)
ok('the page scrolls sideways', document.documentElement.scrollWidth <= innerWidth)
return bad
