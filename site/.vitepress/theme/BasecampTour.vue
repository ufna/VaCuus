<script setup>
import { inject, ref } from 'vue'
import { useInlineTour } from './motion.js'
import Icon from './Icon.vue'

const open = inject('openMedia')
const tour = ref(null)
useInlineTour(tour)

const chapters = [
  { start: 0, icon: 'jacket', label: 'Suit selection' },
  { start: 6, icon: 'radio', label: 'Quick menu and radio call' },
  { start: 14, icon: 'map', label: 'Trail map' },
  { start: 18, icon: 'cache', label: 'Summit cache' }
]
const current = ref(0)
function syncChapter() {
  current.value = chapters.findLast(chapter => chapter.start <= tour.value.currentTime)?.start ?? 0
}

function jump(start) {
  // A poster can be the only thing loaded with reduced motion or Data Saver.
  const player = tour.value
  if (player.paused || !player.readyState) open('basecamp', start)
  else player.currentTime = start
}
</script>

<template>
  <section class="basecamp" aria-labelledby="basecamp-title">
    <div class="wrap block tour-layout" id="basecamp">
      <header class="tour-intro">
        <div class="micro kicker">Northbound demo</div>
        <h2 id="basecamp-title">Basecamp <em>tour</em></h2>
        <p>The lift is out above Glass Pass. See how one dialogue choice changes the route on the map.</p>
      </header>
      <button class="tour" data-enter type="button" aria-label="Watch Basecamp tour in a larger player, 22 seconds"
        @click="open('basecamp', tour.currentTime)">
        <span class="tour-screen">
          <video ref="tour" muted loop playsinline preload="none" poster="/northbound/basecamp-cover.webp"
            width="960" height="540" aria-hidden="true" @timeupdate="syncChapter"></video>
        </span>
        <span class="tour-info micro">
          <span>VaCuus Preview / 0:22 / 60 FPS</span>
          <span>Expand <Icon name="expand" :size="17"/></span>
        </span>
      </button>
      <div class="tour-index">
        <div role="group" aria-label="Jump to a chapter">
          <button v-for="chapter in chapters" :key="chapter.start" class="chapter" type="button"
            :aria-current="current === chapter.start ? 'time' : undefined" @click="jump(chapter.start)">
            <Icon :name="chapter.icon" :size="21"/>
            {{ chapter.label }}
            <span class="micro">0:{{ String(chapter.start).padStart(2, '0') }}</span>
            <Icon name="play" :size="13"/>
          </button>
        </div>
        <a class="text-btn" href="/docs/basecamp">Run the demo from master <Icon name="arrow" :size="18"/></a>
      </div>
    </div>
  </section>
</template>

<style scoped>
.basecamp {
  background: radial-gradient(ellipse at 30% 54%, #163965 0%, transparent 62%), linear-gradient(120deg,#0d2039,#08101f 80%);
  border-bottom: 1px solid var(--line);
}
.tour-layout {
  scroll-margin-top: var(--nav);
  display:grid;
  grid-template-columns: minmax(0, 62fr) minmax(0, 33fr);
  column-gap:5%;
  grid-template-rows: 1fr auto auto 1fr;
}
.tour-intro { grid-area: 2 / 2; }
.tour-index { grid-area: 3 / 2; }
.tour-intro p { margin: 16px 0 22px; color:var(--copy); font-size:clamp(16px,1.22vw,19px); line-height:1.55; text-wrap:pretty; }
.tour { grid-area: 1 / 1 / -1; align-self:center; display:block; min-width:0; width:100%; text-align:left; }
.tour-screen {
  display:block; position:relative; border: 1px solid #9ed5ff99; background:#051024;
  box-shadow:0 0 0 5px #06112475,0 16px 46px #01081766; transition:border-color .2s,box-shadow .2s;
}
.tour-screen::before,.tour-screen::after {
  content:''; position:absolute; width:42px; height:14px; border:solid var(--gold); z-index:1;
}
.tour-screen::before { top:-2px; left:-2px; border-width:3px 0 0 3px; }
.tour-screen::after { bottom:-2px; right:-2px; border-width:0 3px 3px 0; }
.tour video { display:block; width:100%; height:auto; aspect-ratio:16/9; pointer-events:none; }
.tour:hover .tour-screen { border-color:var(--gold); box-shadow:0 0 0 5px #06112499,0 0 25px #ffda2329; }
.tour-info { display:flex; align-items:center; justify-content:space-between; margin-top:17px; color:#bcd3ec; }
.tour-info span:last-child { display:flex; align-items:center; gap:9px; color:var(--gold); }
.tour:hover .tour-info span:last-child { color:#fff; }
.chapter {
  display:grid; grid-template-columns:22px 1fr auto 14px; gap:14px; width:100%; min-height:50px;
  padding:10px 15px; align-items:center; border-bottom:1px solid var(--line);
  font-size:16px; font-weight:650; text-align:left; color:#c0cfe4;
}
.chapter:first-child { border-top:1px solid var(--line); }
.chapter svg { color:#92abca; }
.chapter[aria-current] {
  color:var(--gold); background:linear-gradient(100deg,#ffda2320,#ffda2304);
  box-shadow:inset 3px 0 var(--gold);
}
.chapter:hover { color:white; background-color:#c3dfff12; }
.chapter:is(:hover,[aria-current]) svg { color:inherit; }
.tour-index .text-btn { margin-top:18px; }
@media (max-width:1150px) {
  .tour-layout { grid-template-columns:minmax(0,57fr) minmax(0,39fr); column-gap:4%; }
  .chapter { gap:10px; min-height:45px; font-size:15px; padding-inline:10px; }
}
@media (max-width:900px) {
  .tour-layout { display:flex; flex-direction:column; max-width:790px; }
  .tour-intro p { margin-top:12px; }
  .tour-index { margin-top:24px; }
  .tour-info { margin-top:14px; }
}
@media (max-width:480px) {
  .tour-info.micro { font-size:10px; letter-spacing:.06em; }
  .chapter { gap:8px; padding-inline:9px; font-size:14px; }
  .tour-info span:last-child { gap:6px; }
}
@media (max-width:360px) {
  .chapter { grid-template-columns:22px 1fr auto; }
  .chapter svg:last-child { display:none; }
}
</style>
