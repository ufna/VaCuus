<script setup>
import Icon from './Icon.vue'
</script>

<template>
  <section id="expedition" class="wrap block runtime" aria-labelledby="expedition-title">
    <a class="print" href="/play/" target="_blank" rel="noopener" aria-label="Play Northbound Expedition in a new tab">
      <img src="/features/expedition.webp" width="1920" height="1080" alt="The Northbound Expedition crew in camp" loading="lazy">
      <span><Icon name="play" :size="22"/></span>
    </a>
    <div>
      <div class="micro kicker">Playable demo / Unreal Engine 5.9</div>
      <h2 id="expedition-title">Northbound <em>Expedition</em></h2>
      <p class="lede">Run Unreal in your browser. Drag to turn the crew, choose a route on the map and tap Boost or press Space on the crossing.</p>
      <div class="buttons">
        <a class="cta" href="/play/" target="_blank" rel="noopener"><Icon name="pad"/> Play Expedition <Icon name="external" :size="17"/></a>
        <a class="text-btn" href="/docs/expedition">How it works <Icon name="arrow" :size="17"/></a>
      </div>
      <p class="caption">Desktop &amp; mobile / WebGPU / About 100 MB on first launch</p>
    </div>
  </section>
</template>
