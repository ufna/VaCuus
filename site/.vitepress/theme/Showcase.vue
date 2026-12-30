<script setup>
import { inject } from 'vue'
import AuroraVault from './AuroraVault.vue'
import Expedition from './Expedition.vue'
import CaptureGrid from './CaptureGrid.vue'
import Icon from './Icon.vue'
const open = inject('openMedia')
</script>
<template>
  <section class="wrap block show-lead">
    <div>
      <div class="micro kicker">Showcase / Playable demo</div>
      <h1>Northbound</h1>
      <p class="lede">Choose your gear to set the route, then time three boosts on the way to the summit. Try the web sample or watch the full UI recorded in VaCuus Preview.</p>
      <div class="buttons">
        <button class="cta" @click="open('play')"><Icon name="pad"/> Play sample</button>
        <button class="cta ghost" @click="open('movie')"><Icon name="play" :size="16"/> Watch demo</button>
      </div>
      <p class="caption">The browser sample shares the gear and timing code with the plugin. <a href="/docs/game-components#northbound">Run it in Unreal</a>.</p>
    </div>
    <button class="film" aria-label="Watch Northbound video" @click="open('movie')">
      <img src="/northbound/kit-thumb.webp" srcset="/northbound/kit-thumb.webp 768w, /northbound/kit.webp 2560w" sizes="(max-width: 760px) 90vw, 46vw" width="2560" height="1440" alt="Northbound loadout screen">
      <span><Icon name="play" :size="28"/></span>
    </button>
  </section>
  <AuroraVault />
  <Expedition />
  <section id="features" class="wrap block gallery all-shots">
    <div class="micro kicker">Unreal Engine 5.9 / Feature demos</div>
    <h2>UI features <em>in Unreal</em></h2>
    <p class="lede">Open a screenshot to see it at full size. To try the feature in a <a href="/docs/game-components#feature-demos">development build</a>, run the command below the image in the game console.</p>
    <CaptureGrid/>
  </section>
</template>
