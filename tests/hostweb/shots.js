// T360 C: pictures of the page's screens at 390, 820 and 1440 px, by a headless browser (Playwright, in a throwaway container: tests/hostweb/shots.sh).
// node shots.js <base url> <out dir>  - the token is put in the browser's storage as the page keeps it once it was typed, except for the screen "token".
const { chromium } = require('playwright')
const [base, out] = process.argv.slice(2)
const TOKEN = process.env.SHOT_TOKEN || 'trx_MadeUpKeyForTheTestsNotARealOne01234'
const widths = [390, 820, 1440]
const only = process.env.SCREENS ? process.env.SCREENS.split(',') : null
;(async () => {
  const b = await chromium.launch({ args: ['--no-sandbox'] })
  const log = []
  async function shot(name, w, setup, act, tok = TOKEN) {
    if (only && !only.includes(name)) return
    const c = await b.newContext({ viewport: { width: w, height: w === 390 ? 844 : w === 820 ? 1100 : 1024 } })
    const p = await c.newPage()
    p.on('console', m => m.type() === 'error' && log.push(name + ' ' + w + ': ' + m.text()))
    p.on('pageerror', e => log.push(name + ' ' + w + ' pageerror: ' + e.message))
    p.on('request', r => { if (!r.url().startsWith(base) && !r.url().startsWith('ws://' + base.slice(7)) && !r.url().startsWith('data:')) log.push('EXTERNAL ' + r.url()) })
    if (tok) await c.addInitScript(t => localStorage.setItem('trx64-web-token', t), tok)
    if (setup) await setup(p)
    await p.goto(base + '/')
    await p.waitForTimeout(1500)
    if (act) { try { await act(p, w) } catch (e) { log.push(name + ' ' + w + ' act: ' + String(e).split('\n')[0]) } await p.waitForTimeout(900) }
    await p.screenshot({ path: `${out}/${name}-${w}.png`, fullPage: false })
    await c.close()
  }
  for (const w of widths) {
    await shot('F1', w)
    await shot('F7', w, null, p => p.keyboard.press('F7'))
    await shot('F3', w, null, p => p.keyboard.press('F3'))
    await shot('start', w, null, async p => { await p.click('tr[data-id] .cfg') })
    await shot('F5', w, null, async p => { await p.keyboard.press('F5'); await p.waitForTimeout(9000) })
    await shot('F5-details', w, null, async p => { await p.keyboard.press('F5'); await p.waitForTimeout(9000); await p.click('tr[data-reg]'); })
    await shot('F1-details', w, null, async p => { await p.click('tr[data-id]') })
    await shot('F8', w, null, async p => { await p.keyboard.press('F8'); await p.waitForTimeout(1500) })
    await shot('F8-network', w, null, async p => { await p.keyboard.press('F8'); await p.waitForTimeout(1500); await p.click('button[data-n="1"]') })
    await shot('F8-flash', w, null, async p => { await p.keyboard.press('F8'); await p.waitForTimeout(1500); await p.click('button[data-n="2"]') })
    await shot('configs', w, null, async p => { await p.keyboard.press('F7'); await p.waitForTimeout(1500); await p.click('tr[data-id] button.cfg'); await p.waitForTimeout(800) })
    await shot('settings-editor', w, null, async p => { await p.keyboard.press('F7'); await p.waitForTimeout(1500); await p.click('tr[data-id] button.cfg'); await p.waitForTimeout(800); await p.click('dialog button[data-n=settings]'); await p.waitForTimeout(800) })
    await shot('token', w, null, null, '')
    await shot('token-wrong', w, null, async p => { await p.fill('#keyform input[name=pin]', '0'.repeat(32)); await p.press('#keyform input[name=pin]', 'Enter') }, '')
    await shot('empty', w, p => p.route('**/v1/list/menu**', r => r.fulfill({ json: { name: 'menu', rev: 1, boot: 'menu', auto: '', items: [], next: null } })))
    await shot('media', w, null, async p => { await p.keyboard.press('F3'); await p.selectOption('#drive', '/Usb1') })
    await shot('offline', w, p => p.route('**/v1/**', r => r.abort()))
  }
  require('fs').writeFileSync(out + '/log.txt', log.join('\n'))
  await b.close()
})()
