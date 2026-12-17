// Render the local Northbound template without a running site or a network connection.
import { fileURLToPath, pathToFileURL } from 'node:url'

const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright')
const browser = await chromium.launch({
  headless: true,
  ...(process.env.CHROMIUM_EXECUTABLE ? { executablePath: process.env.CHROMIUM_EXECUTABLE } : {})
})
const template = new URL('../docs/marketing/src/social-preview.html', import.meta.url)
const root = new URL('../', import.meta.url)
const output = process.argv[2]
// Pass a 16:9 screenshot of the live title screen to refresh the playable demo card.
const expedition = output === '--expedition'
const cards = expedition ? [
  ['site/public/northbound/expedition.jpg', 1200, 630, '?expedition']
] : output === '--all' ? [
  ['site/public/og.jpg', 1200, 630],
  ['site/public/northbound/share.jpg', 1200, 630, '?showcase'],
  ['docs/marketing/social-preview.png', 1280, 640]
] : [[output || 'site-card.png', 1200, 630]]

try {
  const page = await browser.newPage({ deviceScaleFactor: 1, offline: true })
  for (const [file, width, height, variant = ''] of cards) {
    await page.setViewportSize({ width, height })
    await page.goto(template.href + variant)
    if (expedition) {
      await page.locator('.crew').evaluate((image, url) => { image.src = url }, pathToFileURL(process.argv[3]).href)
    }
    await page.evaluate(async () => {
      await document.fonts.ready
      await Promise.all([...document.images].map(image => image.decode()))
      if ([...document.fonts].some(font => font.status !== 'loaded')) throw new Error('Card font missing')
      const slot = document.querySelector('.kit div')
      if (slot) {
        const image = new Image()
        image.src = getComputedStyle(slot, '::after').backgroundImage.slice(5, -2)
        await image.decode()
      }
    })
    const path = output === '--all' || expedition ? fileURLToPath(new URL(file, root)) : file
    const options = /\.jpe?g$/i.test(file) ? { quality: 90 } : {}
    await page.screenshot({ path, ...options })
    console.log(`Rendered ${file} (${width} × ${height})`)
  }
} finally {
  await browser.close()
}
