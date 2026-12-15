// Run against the built site, e.g. node site/scripts/check-altimeter.mjs http://localhost:4173/
import assert from 'node:assert/strict'

const { chromium } = await import(process.env.PLAYWRIGHT_MODULE || 'playwright')
const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_EXECUTABLE })
try {
  const page = await browser.newPage({ reducedMotion: 'reduce' })
  // The full Barlow font can mask missing figures in the embedded first-paint subset.
  await page.route('**/fonts/**', route => route.abort())
  await page.goto(process.argv[2] || 'http://localhost:4173/')
  await page.locator('.launch').click()
  const panel = page.locator('.trial .height')
  for (const [width, height] of [[1600, 900], [390, 844], [844, 390]]) {
    await page.setViewportSize({ width, height })
    for (const [gear, route] of [['STORM COMPASS', 'Shortcut'], ['POWER CELL', 'Detour']]) {
      await page.getByRole('dialog').getByRole('button', { name: gear }).click()
      assert.equal(await panel.locator('small').textContent(), route)
      const drift = await panel.evaluate(async el => {
        await document.fonts.ready
        const reading = el.firstChild
        const original = reading.data
        const range = document.createRange()
        const label = el.querySelector('small')
        // A fixed box alone can hide a shifting tens or hundreds column.
        function measure() {
          const box = el.getBoundingClientRect()
          const positions = [box.x, box.y, box.width, label.getBoundingClientRect().x]
          for (const index of [0, 1, 2, 3, 5]) {
            range.setStart(reading, index)
            range.setEnd(reading, index + 1)
            positions.push(range.getBoundingClientRect().x)
          }
          return positions
        }
        const start = measure()
        let max = 0
        try {
          for (let m = 2350; m <= 3840; m++) {
            reading.data = m + ' M'
            measure().forEach((value, i) => { max = Math.max(max, Math.abs(value - start[i])) })
          }
        } finally {
          reading.data = original
        }
        return max
      })
      assert.equal(drift, 0, `${width} × ${height} ${route} moved by ${drift}px`)
      console.log(`${width} × ${height} ${route} stable from 2350 to 3840 m`)
    }
  }
} finally {
  await browser.close()
}
