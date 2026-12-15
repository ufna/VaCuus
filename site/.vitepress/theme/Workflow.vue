<script setup>
import { ref, computed, watch, onUnmounted } from 'vue'
import { useSequence } from './motion.js'
import Icon from './Icon.vue'
import ascent from '../../examples/ascent.rml?raw'
import storm from '../../examples/storm.rml?raw'
import summit from '../../examples/summit.rml?raw'
import frames from '../../examples/frames.json'

const examples = [
  { key: 'ascent', label: 'Altitude HUD', source: ascent,
    prompt: 'Build a HUD for the ascent. Put the altitude at the bottom right and mark the ridge station 845 metres ahead.',
    alt: 'A yellow waypoint above the ridge station and a 2,995 metre altitude gauge.' },
  { key: 'storm', label: 'Storm alert', source: storm,
    prompt: 'Warn the player about a storm. Show 45 seconds left to reach the station. Keep the route visible on the right.',
    alt: 'An orange storm alert with a large 45 second timer to the left of the ridge.' },
  { key: 'summit', label: 'Summit', source: summit,
    prompt: 'Design a victory screen. Give the player three stars for hitting all three boosts and highlight the finish time in gold.',
    alt: 'A three-star Ridge Clear banner with a finish time of 5.96 seconds.' }
]
const example = ref(examples[0])
const capture = computed(() => frames[example.value.key])
const image = computed(() => '/northbound/example-' + example.value.key + '.webp')
const file = computed(() => example.value.key + '.rml')
const source = computed(() => 'data:text/plain;charset=utf-8,' + encodeURIComponent(example.value.source))
const terminal = ref(null)
const { enabled, stage, running, playing, timed, select, replay, toggle } = useSequence(terminal, [2000, 2450, 1600])
const command = computed(() => [
  'Intermediate/Preview/vacuus preview',
  '  site/examples/' + file.value,
  '  --expect ' + capture.value.id + ' --strict --a11y',
  '  --out Saved/Preview/' + example.value.key + '.png'
].join(' \\\n'))
const excerpt = computed(() => example.value.source.split('<body>')[1].split('</body>')[0]
  .trimEnd().split('\n').slice(-5).map(line => line.trim()).join('\n'))
const steps = computed(() => [
  { label: 'Brief', title: 'Prompt', text: example.value.prompt },
  { label: 'RML', title: file.value + ' (excerpt)', text: excerpt.value },
  { label: 'Capture', title: 'Shell command', text: command.value },
  { label: 'Report', title: example.value.key + '.json (excerpt)', text: JSON.stringify(capture.value.report, null, 2).replace(/\[\s*(\d+),\s*(\d+)\s*\]/, '[$1, $2]') }
])
const step = computed(() => steps.value[stage.value])
const overlay = ref(true)
const message = ref('')
const box = computed(() => {
  const { bounds: [x,y,w,h], report: { size: [width,height] } } = capture.value
  return { left: x/width*100+'%', top: y/height*100+'%', width: w/width*100+'%', height: h/height*100+'%' }
})
function choose(item) {
  example.value = item
  overlay.value = true
  replay()
}

let timer
watch(step, () => { message.value = '' })
async function copy() {
  clearTimeout(timer)
  select(stage.value)
  try {
    await navigator.clipboard.writeText(step.value.text)
    message.value = 'Copied'
  } catch {
    message.value = 'Select text to copy'
  }
  timer = setTimeout(() => { message.value = '' }, 2000)
}
onUnmounted(() => clearTimeout(timer))
</script>

<template>
  <section class="flow" id="agent">
    <div class="wrap block" data-enter>
      <div class="micro kicker">From prompt to pixels</div>
      <div class="block-head">
        <h2>Built for <em>AI agents</em></h2>
        <a class="text-btn" href="/ai">See the workflow <Icon name="arrow"/></a>
      </div>
      <p class="lede">Choose a brief to replay an agent building a screen. Each frame and report comes from the VaCuus preview tool.</p>
      <div class="briefs" role="group" aria-label="Choose a design brief">
        <button v-for="item in examples" :key="item.key" :aria-pressed="item.key===example.key" @click="choose(item)">
          {{item.label}}
        </button>
      </div>

      <div class="studio" ref="terminal" :class="{waiting: !playing}">
        <div class="console">
          <div class="steps" role="group" aria-label="Replay steps">
            <button v-for="(item,i) in steps" :key="item.label" :aria-pressed="i===stage" @click="select(i)">{{item.label}}</button>
          </div>
          <div class="terminal-head">
            <span>{{step.title}}</span>
            <button type="button" aria-label="Copy example" @click="copy"><span aria-live="polite">{{message || 'Copy'}}</span>
              <Icon :name="message==='Copied'?'check':'copy'" :size="15" /></button>
          </div>
          <div class="script" :key="example.key + stage">
            <p v-if="stage===0" class="prompt">{{step.text}}</p>
            <pre v-else tabindex="0" @focus="select(stage)" :class="{typing:stage===1 && timed}"><code><span
              v-for="(line,index) in step.text.split('\n')" :key="index" :style="{'--line':index}">{{line}}</span></code></pre>
          </div>
          <div class="studio-controls">
            <button v-if="enabled" class="text-btn" @click="toggle">
              <Icon :name="running?'pause':stage===3?'replay':'play'" :size="16"/>
              {{running?'Pause':stage===3?'Replay':'Continue'}}
            </button>
            <a class="text-btn" :download="file" :href="source">Save RML <Icon name="down" :size="16"/></a>
          </div>
        </div>
        <div class="monitor" :key="example.key">
          <div class="monitor-head"><span class="micro">VaCuus Preview</span><span>{{capture.report.size.join(' × ')}}</span></div>
          <div class="screen" :class="{expose:stage>=2, scanning:stage===2 && timed}">
            <img :src="image" :alt="stage>=2 ? example.alt : ''" loading="lazy" width="1280" height="720">
            <div v-if="stage===3 && overlay" class="bounds" :style="box"></div>
            <div v-if="stage===1" class="draft" :style="box"></div>
          </div>
          <div class="monitor-foot">
            <template v-if="stage===3">
              <span><Icon name="check" :size="16"/> #{{capture.id}} visible</span>
              <button :aria-pressed="overlay" @click="overlay=!overlay"><Icon name="expand" :size="15"/>Bounds</button>
            </template>
            <span v-else>{{ ['Waiting for markup','Writing the interface','Rendering frame ' + capture.report.frame][stage] }}</span>
          </div>
        </div>
      </div>
      <p class="caption">Reproduce this example with the <a href="/docs/preview">desktop preview</a> from the current source checkout. Save the RML in <code>site/examples/</code> and run the Capture command from the plugin root.</p>
    </div>
  </section>
</template>
