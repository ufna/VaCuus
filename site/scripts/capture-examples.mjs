// Run from the checkout after building Tools/Preview. The static site needs only the captured files.
import { execFileSync } from 'node:child_process'
import { readFileSync, writeFileSync, mkdirSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

process.chdir(fileURLToPath(new URL('../..', import.meta.url)))
const out = 'Saved/Preview/Site/Examples'
mkdirSync(out, { recursive: true })
// The inspection outline is drawn on the element's line box. Its glyphs
// can look fine while the box still crosses the caption above or below.
const examples = {
  ascent: { id: 'reading', above: 'tag', below: 'bar' },
  storm: { id: 'timer', above: 'tag', below: 'warning' },
  summit: { id: 'time', above: 'score' }
}
const frames = {}
for (const [name, {id, above, below}] of Object.entries(examples)) {
  const file = `${out}/${name}.png`
  const args = ['preview', `site/examples/${name}.rml`, '--expect', id, '--strict', '--a11y', '--out', file]
  const summary = JSON.parse(execFileSync('Intermediate/Preview/vacuus', args, { encoding: 'utf8' }))
  if (!summary.ok) throw new Error(`Failed preview of ${name}`)
  const report = JSON.parse(readFileSync(summary.report, 'utf8'))
  function visible(key) {
    const element = report.elements.find(el => el.id === key && el.visible)
    if (!element) throw new Error(`${name} is missing #${key}`)
    return element
  }
  const { x, y, width, height } = visible(id)
  const previous = visible(above)
  if (previous.y + previous.height > y || (below && y + height > visible(below).y))
    throw new Error(`${name} inspection box overlaps a neighbouring label`)
  // Reports contain absolute file paths. Publish only the fields used in the replay.
  const { ok, frame, warnings, errors, issues, size } = report
  frames[name] = { id, bounds: [x,y,width,height].map(Math.round), report: { ok, frame, size, warnings, errors, issues } }
  execFileSync('ffmpeg', ['-loglevel','error','-y','-i',file,'-c:v','libwebp','-quality','84','-compression_level','6',
    `site/public/northbound/example-${name}.webp`])
  console.log(`Captured ${name} with #${id}`)
}
writeFileSync('site/examples/frames.json', JSON.stringify(frames, null, 2) + '\n')
