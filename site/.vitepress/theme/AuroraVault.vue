<script setup>
import { inject, ref } from 'vue'
import { useInlineTour } from './motion.js'
import Icon from './Icon.vue'

const open = inject('openMedia')
const player = ref(null)
useInlineTour(player, '/northbound/aurora-vault-inline.mp4')

const chapters = [
  { start: 3, label: 'Niagara wave' },
  { start: 9, label: 'Studio lights' },
  { start: 18, label: 'FX on / off' }
]
</script>

<template>
  <section id="niagara" aria-labelledby="vault-title">
    <div class="wrap block vault">
      <div class="intro">
        <div class="micro kicker">Aurora Vault / UE 5.9</div>
        <h2 id="vault-title">3D loot and<br><em>Niagara in UI</em></h2>
        <p class="lede">Open a chest over a moving HUD. One Niagara wave bends the wood on the lid, the reward icons and the mountains behind them.</p>
        <p class="lede">Light the chest in its own studio while day turns to night in the game.</p>
        <a class="text-btn" href="/docs/scene-integration#open-a-reward-chest">Try it in VaCuus 2.6 <Icon name="arrow" :size="18"/></a>
      </div>
      <div class="player">
        <button type="button" class="vault-film" aria-label="Watch Aurora Vault from the start, 37 seconds" @click="open('vault')">
          <video ref="player" width="960" height="540" muted loop playsinline preload="none" poster="/features/vault.webp" aria-hidden="true"></video>
          <span class="micro">
            <span><Icon name="play" :size="14"/> Watch full video</span>
            <span>0:37 / 1080p60</span>
          </span>
        </button>
        <div class="chapters" role="group" aria-label="Jump to a scene in Aurora Vault">
          <button v-for="chapter in chapters" :key="chapter.start" type="button" @click="open('vault', chapter.start)">
            <span>0:{{ String(chapter.start).padStart(2, '0') }}</span>
            {{ chapter.label }}
          </button>
        </div>
      </div>
    </div>
  </section>
</template>

<style scoped>
#niagara {
  scroll-margin-top: var(--nav);
  background: radial-gradient(ellipse at 29% 42%, #213b69 0%, transparent 58%), #081424;
  border-bottom: 1px solid var(--line);
}
.vault { display: grid; grid-template-columns: 3fr 2fr; gap: clamp(24px, 5vw, 82px); align-items: center; }
.vault h2 { font-size: clamp(42px, 4.65vw, 75px); }
.vault .lede { max-width: 42ch; margin: 15px 0; line-height: 1.5; }
.text-btn { display: inline-flex; align-items: center; }
.intro, .player { min-width: 0; }
.player { grid-column: 1; grid-row: 1; }
.vault-film, video { display: block; width: 100%; }
.vault-film { border-radius: 12px; background: #070e1a; border: 1px solid #41648c; overflow: hidden; }
.vault-film:hover { border-color: var(--gold); }
video { aspect-ratio: 16/9; height: auto; }
.vault-film .micro { display: flex; padding: 14px 18px; justify-content: space-between; color: var(--copy); font-size: 11px; }
.vault-film .micro span:first-child { display: inline-flex; align-items: center; gap: 9px; color: var(--gold); }
.chapters { display: grid; grid-template-columns: repeat(3, 1fr); gap: 6px; margin-top: 10px; }
.chapters button { display: flex; align-items: center; justify-content: center; gap: 10px; padding: 11px 4px; background: #142a47; border-radius: 5px; font: var(--display); font-size: clamp(17px,1.35vw,22px); text-transform: uppercase; }
.chapters button:hover { background: #214066; }
.chapters span { color: #77f2ff; font: 500 12px/1.2 var(--vc-font-mono); }
@media (max-width: 940px) {
  .vault { grid-template-columns: 1fr; }
  .player { grid-row: auto; }
  .vault h2 { font-size: clamp(40px,7vw,60px); }
  .vault h2 br { display: none; }
  .vault h2 em::before { content: ' '; }
  .vault .lede { max-width: 58ch; }
}
@media (max-width: 560px) {
  .chapters button { flex-direction: column; gap: 4px; font-size: clamp(14px,4.35vw,19px); }
  .vault-film .micro { padding: 11px 10px; font-size: 10px; letter-spacing: .05em; }
}
</style>
