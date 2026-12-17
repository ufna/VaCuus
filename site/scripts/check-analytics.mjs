// Run after npm run build. --live reads the published site. No analytics, form
// submissions or game assets leave the test browser in either mode.
import assert from 'node:assert/strict'
import { readFile } from 'node:fs/promises'

const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright')
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_EXECUTABLE })
const origin = 'https://vacuus.ufna.dev'
const dist = new URL('../.vitepress/dist/', import.meta.url)
const live = process.argv.includes('--live')

async function open(path, privacy) {
  const page = await browser.newPage({ serviceWorkers: 'block' })
  page.setDefaultTimeout(7500)
  if (privacy) await page.addInitScript(key => {
    Object.defineProperty(navigator, key, { value: key === 'doNotTrack' ? '1' : true })
  }, privacy)
  await page.route('**/*', async route => {
    const req = route.request()
    const url = new URL(req.url())
    if (url.origin !== origin || req.method() !== 'GET') return route.abort()
    // Isolate the actual game page's analytics module from the Unreal runtime.
    if (url.pathname === '/play/') {
      const html = live ? await (await route.fetch({ maxRedirects: 0 })).text()
        : await readFile(new URL('play/index.html', dist), 'utf8')
      const script = html.match(/<script [^>]*src="\/vacuus-analytics\.js[^"]*"[^>]*><\/script>/)
      return route.fulfill({ contentType: 'text/html', body: script?.[0] || '' })
    }
    if (live) return route.continue()
    let file = url.pathname.slice(1) || 'index.html'
    if (!file.includes('.')) file += '.html'
    return route.fulfill({ path: new URL(file, dist).pathname })
  })
  await page.goto(origin + path)
  if (path !== '/play/') await page.waitForFunction(() => !!document.querySelector('#app')?.__vue_app__)
  return page
}

async function events(page, expected) {
  const { ga, ym } = await page.evaluate(() => ({
    ga: (window.dataLayer || []).filter(r => r[0] === 'event').map(r => [r[1], r[2]]),
    ym: (window.ym?.a || []).filter(r => r[1] === 'reachGoal').map(r => [r[2], r[3]])
  }))
  assert.deepEqual(ga, expected.map(e => typeof e === 'string' ? [e, {}] : e))
  assert.deepEqual(ym, ga)
}

try {
  const page = await open('/')
  const hits = () => page.evaluate(() => window.ym.a.filter(r => r[1] === 'hit').length)
  assert.equal(await hits(), 0)
  assert.equal(await page.evaluate(() => window.dataLayer.find(r => r[0] === 'config')[1]), 'G-NY2RJRK2D0')
  assert.equal(await page.evaluate(() => window.ym.a[0][0]), 111665991)
  const click = selector => page.locator(selector).first().evaluate(link => {
    link.addEventListener('click', event => event.preventDefault(), { once: true })
    link.click()
  })
  await click('a[href="/play/"]')
  await click('a[href="https://github.com/ufna/VaCuus/releases"]')
  await page.locator('.mast a.consult').click()
  await page.waitForURL(origin + '/support')
  await page.locator('.dedicated #contact form').waitFor()
  assert.equal(await hits(), 1)
  await click('#consultation a[href$="/consultation"]')
  await click('#consultation a[href$="#invoice"]')
  await click('#engineering a[href^="https://t.me/"]')
  await click('#engineering a[href^="mailto:"]')
  await page.locator('#engineering a[href="#contact"]').click()
  const form = page.locator('#contact form')
  await form.locator('button').click()
  const expected = ['demo_click', 'download_click', 'support_open', 'crypto_checkout',
    'invoice_checkout', ['contact_click', { method: 'telegram' }], ['contact_click', { method: 'email' }],
    'contact_open', 'contact_start']
  await events(page, expected)
  await form.locator('[name=email]').fill('fixture@example.test')
  await form.locator('textarea').fill('Test message must stay private')
  await form.evaluate(el => {
    window.addEventListener('submit', event => event.preventDefault(), { once: true })
    el.requestSubmit()
  })
  await events(page, [...expected, 'contact_submit'])
  await page.goto('about:blank')
  await page.goto(origin + '/support#message-sent')
  await page.locator('#message-sent').waitFor()
  assert.equal(await form.isVisible(), false)
  await events(page, ['generate_lead'])
  await page.reload()
  await events(page, [])
  await page.locator('#message-sent a').click()
  await form.waitFor()
  await page.close()

  for (const [signal, name] of [['vacuus-playable', 'demo_start'], ['ue-error', 'demo_error']]) {
    const demo = await open('/play/')
    assert.equal(await demo.evaluate(() => !!window.ym), false)
    await demo.evaluate(first => {
      for (const type of [first, 'ue-error', 'vacuus-playable']) {
        window.dispatchEvent(new CustomEvent(type, { detail: { message: 'private' } }))
      }
    }, signal)
    await events(demo, [name])
    assert.equal(await demo.evaluate(() => window.ym.a[0][2].clickmap), false)
    await demo.close()
  }
  for (const privacy of ['doNotTrack', 'globalPrivacyControl']) {
    const optedOut = await open('/support', privacy)
    await optedOut.locator('#contact input[type=email]').focus()
    await events(optedOut, [])
    assert.equal(await optedOut.evaluate(() => !!(window.ym || window.gtag)), false)
    await optedOut.close()
  }
  console.log('GA4 and Metrica match on 12 events. Reload, navigation and opt-out checks passed.')
} finally {
  await browser.close()
}
