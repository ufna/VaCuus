// Run against a production build with node site/scripts/check-contact.mjs http://localhost:4173/
import assert from 'node:assert/strict'

const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright')
const url = new URL('/support', process.argv[2] || 'http://localhost:4173/')
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_EXECUTABLE })
try {
  for (const [topic, selector] of [
    ['engineering', '#engineering a[href="#contact"]'],
    ['feature', '.sponsor a'],
    ['consultation', '.questions details[open] a[href^="#contact"]'],
  ]) {
    const page = await browser.newPage({ viewport: { width: 390, height: 805 } })
    page.setDefaultTimeout(8000)
    // Hold the page module until the user follows the server-rendered link.
    const { promise, resolve } = Promise.withResolvers()
    await page.route('**/*', async route => {
      const request = route.request()
      const asset = new URL(request.url())
      if (request.method() !== 'GET' || asset.origin !== url.origin) return route.abort()
      if (asset.pathname.includes('/support.md.') && asset.pathname.endsWith('.js')) await promise
      return route.continue()
    })
    await page.goto(url.href, { waitUntil: 'commit' })
    try {
      await page.locator(selector).click()
      assert.equal(await page.evaluate(() => !!document.querySelector('#app').__vue_app__), false)
    } finally {
      resolve()
    }
    await page.waitForFunction(() => !!document.querySelector('#app').__vue_app__)
    await page.evaluate(() => new Promise(done => requestAnimationFrame(() => requestAnimationFrame(() => done()))))

    const select = page.locator('#contact select')
    assert.equal(await select.inputValue(), topic)
    const field = await select.boundingBox()
    const header = await page.locator('.mast').boundingBox()
    assert.ok(field.y >= header.y + header.height && field.y + field.height <= page.viewportSize().height,
      `${topic} contact field is outside the visible page`)
    console.log(topic, 'OK')
    await page.close()
  }
} finally {
  await browser.close()
}
