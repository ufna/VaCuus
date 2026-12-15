<script setup>
import { reactive, ref, onUnmounted } from 'vue'
import { Expedition } from '../../../Web/apps/northbound/src/expedition.ts'
import Gear from './Gear.vue'
import Icon from './Icon.vue'

const props = defineProps({index: Number})
const run = reactive(new Expedition())
run.select(props.index)
let frame, last
const action = ref(null)
function tick(time) {
  run.advance(Math.max(0, Math.min(.1,(time-last)/1000)))
  last=time
  if (run.phase==='ride') frame=requestAnimationFrame(tick)
}
function press() {
  const start = run.phase==='kit'
  run.act()
  if (start) {
    action.value?.focus({ preventScroll: true })
    last=performance.now()
    frame=requestAnimationFrame(tick)
  }
}
function key(event) {
  if (event.code!=='Space' || run.phase!=='ride') return
  event.preventDefault()
  if (!event.repeat) press()
}
function replay() {
  run.reset(false)
  press()
}
onUnmounted(() => cancelAnimationFrame(frame))
</script>
<template>
  <section class="trial" @keydown="key">
    <div class="sky" :class="{active:run.phase!=='kit'}">
      <div class="height">{{ Math.round(2350+1490*run.progress) }} M<small>{{ run.shortcut?'Shortcut':'Detour' }}</small></div>
      <div v-if="run.phase!=='kit'" class="wire">
        <img src="/northbound/car.svg" alt="" :style="{left: 5+90*run.progress+'%'}">
      </div>
      <div v-if="run.phase==='finish'" class="finish" aria-live="polite">
        <span class="micro">Ridge clear</span>
        <div class="stars" aria-hidden="true"><span v-for="i in 3" :key="i" :class="{earned:i<=run.hits}" :style="{'--delay':i*.12+'s'}">★</span></div>
        <strong>{{ run.seconds.toFixed(2) }} s</strong>
        {{run.hits}} / 3 boosts
      </div>
      <div v-else-if="run.phase==='kit'" class="kit">
        <h2>{{ run.item.name }}</h2>
        <span>{{ run.item.kg }} kg &nbsp; / &nbsp; {{ run.item.range }} range &nbsp; / &nbsp; {{ run.item.speed }} speed</span>
        <Gear :selected="run.selected" @select="run.select($event)"/>
      </div>
      <div v-else-if="run.lastGate===run.gate" class="hit" role="status">{{run.hit?'Perfect −0.30':'Missed'}}</div>
    </div>
    <div class="trial-controls">
      <div v-if="run.phase==='ride'" class="attempt">
        <b>Gate {{run.gate+1}} / 3</b>
        <div class="rail">
          <div :style="{left: (run.target-run.radius)*100+'%',width: run.radius*200+'%'}"/>
          <i :style="{left: run.marker*100+'%'}"/>
        </div>
      </div>
      <p v-else-if="run.phase==='kit'">Choose gear. Boost when the marker reaches yellow. One try per gate.</p>
      <button v-else class="text-btn" @click="replay">Run again <Icon name="arrow"/></button>
      <button ref="action" class="cta" @click="press" :aria-disabled="run.phase==='ride' && (run.lastGate===run.gate || run.age<.9)">
        {{run.phase==='kit'?'Start climb':run.phase==='ride'?'Boost':'Change gear'}}
      </button>
    </div>
  </section>
</template>
