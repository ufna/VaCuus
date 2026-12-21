<script setup>
import { inject, ref } from 'vue'
import Icon from './Icon.vue'
import { useInlineTour } from './motion.js'

const open = inject('openMedia')
const player = ref(null)
const index = ref(0)
const effects = ['Plasma', 'Holo', 'Frost', 'Shield', 'Loot', 'Liquid']
useInlineTour(player, '/northbound/lab-inline.mp4')

function seek(i) {
  // Start just past the crossfade so a paused player shows a complete sample.
  const time = i * 5 + .55
  if (player.value.paused || !player.value.readyState) open('lab', time)
  else player.value.currentTime = time
}
</script>

<template>
  <section id="materials" aria-labelledby="materials-title">
    <div class="wrap block lab">
      <div class="intro">
        <div class="micro kicker">Material Lab / Source build</div>
        <h2 id="materials-title">Unreal materials<br><em>in your CSS</em></h2>
        <p>Give a UI material a name. Your agent can look up its parameters, bind a shield to player health or tint an entire panel with one filter.</p>
        <code>decorator: <b>shader(lab-{{ effects[index].toLowerCase() }})</b>;</code>
        <a class="text-btn" href="/docs/native-materials">Connect a material <Icon name="arrow"/></a>
      </div>
      <div class="player">
        <button type="button" class="lab-film" aria-label="Watch Material Lab in a larger player, 30 seconds"
          @click="open('lab', player.currentTime)">
          <video ref="player" width="960" height="540" muted loop playsinline preload="none" poster="/features/lab.webp"
            aria-hidden="true" @timeupdate="index = Math.min(effects.length - 1, Math.floor(player.currentTime / 5))"></video>
          <span class="micro"><span>Unreal Engine 5.9 / 0:30</span><span>Expand <Icon name="expand" :size="16"/></span></span>
        </button>
        <div role="group" aria-label="Jump to material" class="samples">
          <button v-for="(sample, i) of effects" :key="sample" :aria-pressed="index === i" type="button" @click="seek(i)">{{ sample }}</button>
        </div>
      </div>
    </div>
  </section>
</template>

<style scoped>
#materials { scroll-margin-top: var(--nav); background: radial-gradient(ellipse at 82% 55%, #19345a88, transparent 60%), #08111f; border-bottom: 1px solid var(--line); }
.lab { display: grid; grid-template-columns: 2fr 3fr; align-items: center; gap: clamp(24px, 4vw, 72px); }
.intro, .player { min-width: 0; }
.lab h2 { font-size: clamp(40px, 4.25vw, 70px); }
.intro p { margin: 22px 0; font-size: clamp(17px, 1.3vw, 20px); line-height: 1.55; color: var(--copy); max-width: 37ch; }
.intro code { display: block; font: 500 clamp(13px,1.08vw,17px)/1.5 var(--vc-font-mono); color: #77f2ff; padding: 11px 0 11px 14px; background: linear-gradient(90deg, #020a15, transparent); border-left: 2px solid; }
.intro code b { color: var(--gold); font-weight: inherit; }
.text-btn { display: inline-flex; align-items: center; margin-top: 21px; }
.lab-film, video { display: block; width: 100%; }
.lab-film { background: #070e1a; border: 1px solid #385575; border-radius: 12px; overflow: hidden; }
.lab-film:hover { border-color: var(--gold); }
video { height: auto; aspect-ratio: 16/9; }
.lab-film .micro { display: flex; padding: 13px 18px; align-items: center; justify-content: space-between; font-size: 11px; color: var(--copy); }
.lab-film .micro span + span { display: inline-flex; gap: 8px; align-items: center; color: var(--gold); }
.samples { display: grid; grid-template-columns: repeat(6,1fr); gap: 5px; margin-top: 12px; }
.samples button { min-height: 40px; font: var(--display); font-size: clamp(17px,1.25vw,22px); text-transform: uppercase; color: var(--copy); background: #122541; border-radius: 4px; }
.samples button:hover { color: white; background: #214066; }
.samples button[aria-pressed=true] { color: #061323; background: var(--gold); }
@media (max-width: 940px) {
  .lab { grid-template-columns: 1fr; }
  .lab h2 { font-size: clamp(44px,7vw,60px); }
  .intro p { max-width: 58ch; margin-block: 16px; }
  .intro code { font-size: clamp(12px, 3.2vw, 16px); padding-left: 8px; }
  .text-btn { margin-top: 12px; }
}
@media (max-width: 520px) {
  .samples { grid-template-columns: repeat(3,1fr); }
  .lab-film .micro { font-size: 10px; padding: 10px; letter-spacing: .05em; }
}
</style>
