<script setup>
import { ref, computed } from 'vue'
import data from '../../../Tools/Benchmark/measurements.json'
import Icon from './Icon.vue'
import { referenceHud as hud } from './captures.js'
import run from './reference-hud.json'
const samples = 'data:application/json;charset=utf-8,' + encodeURIComponent(JSON.stringify(run, null, 2))
const download = 'data:application/json;charset=utf-8,' + encodeURIComponent(JSON.stringify(data, null, 2))
const motion = ref(true)
const metric = ref('p50')
const rows = computed(() => ['VaCuus', 'Competing UI plugin', 'UMG', 'Empty'].flatMap(variant => {
  const values = data.runs
    .filter(run => run.variant === variant && run.animated===motion.value)
    .map(run => run[metric.value]).sort((a,b) => a-b)
  return values.length ? [{
    variant: variant === 'Empty' ? 'Empty host' : variant,
    value: Math.round(values[Math.floor(values.length/2)]),
    low: Math.round(values[0]), high: Math.round(values.at(-1))
  }] : []
}))
const max = Math.ceil(Math.max(...data.runs.map(r=>r.p95))/100)*100
</script>
<template>
  <div class="wrap block perf">
    <div class="micro kicker">Performance / Reference HUD</div>
    <h1>Off the game thread</h1>
    <p class="lede">The game queues input and reads a snapshot. A dedicated UI thread updates the document and records draw commands. The render thread replays them into a texture that Slate composites. <a class="frame-link" href="/#rendering">Follow a frame</a>.</p>
    <div class="readout">
      <div v-for="[value,unit,label] in [[hud.game,'ms','Game thread per frame'],[hud.ui,'ms','UI update + recording'],[hud.nodes,'','Live nodes'],[hud.draws,'','Draws per frame']]" :key="label">
        <strong>{{value}} <small>{{unit}}</small></strong><span>{{label}}</span>
      </div>
    </div>
    <p class="caption">Northbound ran at 60 fps (1920 × 1080) in a UE 5.9 Development build on Linux with Vulkan. Timings are averages of six 5-second windows after warmup.</p>
    <div class="buttons">
      <a class="text-btn" :href="samples" download="northbound-hud.json">Download measurements <Icon name="down"/></a>
      <a class="text-btn" href="/docs/perf-guide#northbound-hud">Reproduce this run <Icon name="arrow"/></a>
    </div>
  </div>
  <section class="bench">
    <div class="wrap block">
      <div class="micro kicker">Isolated test / Development</div>
      <h2>Same workload, <em>192 tiles</em></h2>
      <p class="lede">Game thread CPU time in microseconds per frame, including the host. Lower is better. The empty host is a separate baseline.</p>
      <div class="selectors">
        <div class="choices" role="group" aria-label="Workload">
          <button :aria-pressed="!motion" @click="motion=false">Static</button>
          <button :aria-pressed="motion" @click="motion=true">Animated</button>
        </div>
        <div class="choices" role="group" aria-label="Statistic">
          <button :aria-pressed="metric==='p50'" @click="metric='p50'">Median</button>
          <button :aria-pressed="metric==='p95'" @click="metric='p95'">P95</button>
        </div>
      </div>
      <div aria-live="polite" class="bars">
        <div v-for="row in rows" :key="row.variant" class="bar-row">
          <b>{{row.variant}}</b>
          <div class="bar"><i :style="{width:row.value/max*100+'%'}"></i></div>
          <strong>{{row.value.toLocaleString('en-US')}} µs</strong>
          <span>{{row.low}}–{{row.high}} µs</span>
        </div>
      </div>
      <p class="caption">VaCuus and the competing UI plugin render identical RML. UMG draws the same tiles on a canvas. Bars show the middle result of three trials. Ranges give the lowest and highest results. Each trial records 600 frames after a 240-frame warmup. The static results overlap. For animated tiles, VaCuus has the lowest median and UMG the lowest P95.</p>
      <p class="caption">We ran the test at 1280 × 720 in UE 5.9 on Linux with Vulkan ({{data.cpu}}, {{data.gpu}}). These results cover one machine and one layout. They exclude GPU time, input latency and work done on other threads.</p>
      <div class="buttons">
        <a class="text-btn" :href="download" download="measurements.json">Download the measurements <Icon name="down"/></a>
        <a class="text-btn" href="/docs/perf-guide">Performance guide <Icon name="arrow"/></a>
      </div>
    </div>
  </section>
</template>
