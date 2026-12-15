<script setup>
import { ref, computed } from 'vue'
import { useSequence } from './motion.js'
import Icon from './Icon.vue'

const diagram = ref(null)
const changed = ref(true)
const { stage, running, playing, enabled, select, toggle, replay } = useSequence(diagram, [2400, 2700, 2500])
const layers = ref(false)
const expanded = computed(() => stage.value < 3 || layers.value)
const altitude = computed(() => changed.value && stage.value < 2 ? '2,994' : '2,995')
const steps = computed(() => [
  {
    label: 'Game thread', action: changed.value ? 'Queue data' : 'Pulse the view',
    text: changed.value
      ? 'The game queues the new altitude. For input, it reads the latest snapshot of interactive regions without waiting for layout.'
      : 'The game still ticks the view and routes input using its latest snapshot. The altitude stays at 2,995 m.'
  },
  {
    label: 'UI thread', action: 'Update and record',
    text: 'RmlUi updates the document and layout on the UI thread. VaCuus publishes a fresh input snapshot and records drawing commands.'
  },
  {
    label: 'Render thread', action: changed.value ? 'Draw the HUD' : 'Reuse the texture',
    text: changed.value
      ? 'The altitude changed. VaCuus publishes the new commands and the render thread draws the HUD into the view’s persistent texture.'
      : 'The drawing commands match and no resource updates are pending. With no forced refresh, the recorder skips publication and the texture stays intact.'
  },
  {
    label: 'Slate', action: 'Composite',
    text: changed.value
      ? 'Slate composites the updated HUD texture over the game scene. The player sees 2,995 m.'
      : 'Slate composites the existing HUD texture over the current scene. The world can keep moving while the interface stays still.'
  }
])
function trace(value) {
  changed.value = value
  layers.value = false
  if (enabled.value) replay()
  else select(2)
}
function toggleTrace() {
  layers.value = false
  toggle()
}
function jump(index) {
  layers.value = false
  select(index)
}
</script>

<template>
  <section class="wrap block render-story" id="rendering" data-enter>
    <div class="micro kicker">Architecture / Interactive model</div>
    <div class="block-head">
      <h2>Follow a <em>frame</em></h2>
      <div class="modes" role="group" aria-label="HUD updates">
        <button :aria-pressed="changed" @click="trace(true)">Altitude changes</button>
        <button :aria-pressed="!changed" @click="trace(false)">Static HUD</button>
      </div>
    </div>
    <div class="pipeline" ref="diagram" :class="{waiting: !playing}">
      <div class="path-select" role="group" aria-label="Rendering stages">
        <button v-for="(node,i) in steps" :key="node.label" :aria-pressed="stage===i" @click="jump(i)"
          :class="{passed:stage>i, cached:i===2 && !changed}">
          <span class="node-icon">0{{i+1}}</span>
          <span class="node-label">{{node.label}}<small>{{node.action}}</small></span>
          <Icon name="next" :size="17"/>
        </button>
      </div>
      <div class="schematic" :class="['trace-'+stage, { expanded, cached: !changed }]">
        <div class="drafting" aria-hidden="true">
          <div class="sheets">
            <div class="sheet terrain">
              <picture>
                <source media="(max-width:760px)" srcset="/northbound/summit-small.webp">
                <img src="/northbound/summit.webp" alt="" loading="lazy" width="1672" height="941">
              </picture>
            </div>
            <div class="sheet texture">
              <svg viewBox="0 0 640 360" fill="none">
                <path d="M25 21h184l-9 47H17zM357 213h264l-19 115H338z" fill="#061733" opacity=".94"/>
                <path d="M25 21h5l-8 47h-5z" fill="#46e9ff"/>
                <path d="M357 213h5l-19 115h-5zM369 307h161l-4 9H365z" fill="#ffdd00"/>
                <path d="M532 307h48l-4 9h-48z" fill="#486394"/>
                <path d="M409 105l11 11-11 11-11-11z" fill="#ffdb00" stroke="#001329" stroke-width="3"/>
                <text x="46" y="53" font-size="25" fill="white">RIDGE EXPRESS</text>
                <text x="383" y="242" font-size="21" fill="#ffde14">ALTITUDE</text>
                <text x="376" y="295" font-size="66" fill="white">{{altitude}} M</text>
              </svg>
            </div>
            <div class="sheet wireframe">
              <svg viewBox="0 0 640 360" stroke="currentColor" fill="none" stroke-width="2">
                <path d="M20 20h182v49H20zM345 213h266v115H345zM370 224h104v24H370zM370 304h208v14H370zM370 250h204v48H370zM398 105h22v22h-22z"/>
                <path d="M20 0v360M0 213h640M345 0v360M409 0v360M0 116h640M0 69h640" stroke-dasharray="6 7" opacity=".6"/>
                <path d="M340 208h10v10h-10zM340 323h10v10h-10zM606 323h10v10h-10zM606 208h10v10h-10z" fill="currentColor"/>
              </svg>
            </div>
          </div>
        </div>
        <div class="signal" :key="changed+'-'+stage">
          <i></i>{{ [
            changed ? '2,994 → 2,995 m' : '2,995 m (unchanged)',
            'Layout + draw commands',
            changed ? 'New texture content' : 'Publication skipped',
            changed ? 'New HUD frame' : 'Cached HUD frame'
          ][stage] }}
        </div>
        <button v-if="stage===3" class="view-mode" @click="layers=!layers">
          <Icon :name="layers?'expand':'layers'" :size="17"/>{{layers?'Composite':'Show layers'}}
        </button>
      </div>
      <div class="pipeline-detail">
        <p :aria-live="running ? 'off' : 'polite'">{{steps[stage].text}}</p>
        <button v-if="enabled" class="text-btn" @click="toggleTrace">
          <Icon :name="running?'pause':stage===3?'replay':'play'" :size="16"/>
          {{running?'Pause':stage===3?'Replay':'Continue'}}
        </button>
      </div>
    </div>
  </section>
</template>
