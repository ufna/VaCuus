// Exercise the installed Shipping game in a fresh browser profile with WebGPU.
import assert from 'node:assert/strict'

const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright')
const url = process.argv.slice(2).find(arg => !arg.startsWith('--')) || 'http://127.0.0.1:8984/play/'
const phone = process.argv.includes('--phone')
const browser = await chromium.launch({
  headless: false,
  executablePath: process.env.CHROMIUM_EXECUTABLE,
})

// A black canvas with Unreal's virtual sticks also passes the engine ready check.
// Check the actual yellow Enter camp button on the composed frame.
async function checkMenu(page) {
  const png = await page.screenshot({ scale: 'css' })
  const yellow = await page.evaluate(async data => {
    const bytes = Uint8Array.from(atob(data), c => c.charCodeAt(0))
    const image = await createImageBitmap(new Blob([bytes], { type: 'image/png' }))
    const ctx = new OffscreenCanvas(image.width, image.height).getContext('2d', { willReadFrequently: true })
    ctx.drawImage(image, 0, 0)
    const { data: pixels } = ctx.getImageData(0, Math.floor(image.height / 2), image.width, Math.floor(image.height / 4))
    let count = 0
    for (let i = 0; i < pixels.length; i += 4) {
      if (pixels[i] > 220 && pixels[i + 1] > 160 && pixels[i + 2] < 105) count++
    }
    return count
  }, png.toString('base64'))
  assert.ok(yellow > 2000, 'No Enter camp button on the rendered frame')
}

try {
  const page = await browser.newPage(phone ? {
    viewport: { width: 360, height: 680 }, deviceScaleFactor: 3, isMobile: true, hasTouch: true,
    userAgent: 'Mozilla/5.0 (Linux; Android 15) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/159.0.0.0 Mobile Safari/537.36',
  } : { viewport: { width: 1440, height: 810 } })
  page.setDefaultTimeout(120000)
  await page.addInitScript(() => {
    const fetch = window.fetch
    window.listPolicies = {}
    window.fetch = function (input, options) {
      if (typeof input === 'string' && /^wasm-(cache|manifest|tiers)\.json$/.test(input)) {
        window.listPolicies[input] = options?.cache
      }
      return fetch.call(this, input, options)
    }
    window.addEventListener('ue-game-ready', event => {
      window.menuReady = true
      if (location.hash === '#missing-menu') event.stopImmediatePropagation()
    }, true)
  })
  for (const visit of ['cold', 'warm']) {
    const response = await page.goto(url, { waitUntil: 'domcontentloaded' })
    await page.waitForSelector('#cover[hidden]', { state: 'attached' })
    const state = await page.evaluate(() => ({
      ready: window.menuReady, isolated: crossOriginIsolated, bytes: window.ueBootDownload.netBytes,
      worker: new URL(navigator.serviceWorker.controller.scriptURL).searchParams.get('v'),
      policies: window.listPolicies,
    }))
    console.log(visit, state)
    assert.ok(state.isolated && state.ready)
    assert.match(state.worker, /^[a-f0-9]{16}$/)
    for (const name of ['wasm-cache.json', 'wasm-manifest.json']) assert.equal(state.policies[name], 'no-store')
    await checkMenu(page)
    if (visit === 'warm') {
      assert.match(response.headers()['cache-control'], /no-store/)
      assert.ok(state.bytes < 1024 * 1024, 'Downloaded game files on repeat launch')
    }
    await page.goto('about:blank')
  }
  if (process.argv.includes('--missing-menu')) {
    await page.goto(url + '#missing-menu', { waitUntil: 'domcontentloaded' })
    await page.getByText('The Expedition menu did not start.', { exact: false }).waitFor()
    assert.ok(await page.locator('#reload').isVisible())
    assert.ok(await page.locator('#error a[href="/showcase"]').isVisible())
    console.log('Missing menu kept the recovery controls visible')
  }
} finally {
  await browser.close()
}
