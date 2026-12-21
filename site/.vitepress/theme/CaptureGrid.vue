<script setup>
import { inject, ref, computed } from 'vue'
import { captures } from './captures.js'
import Icon from './Icon.vue'
const props = defineProps({featured: Boolean})
const open = inject('openMedia')
const filter = ref('All')
const filters = ['All', ...new Set(captures.map(s => s.group))]
const shots = computed(() => {
  // The home page already has dedicated players for the three demos.
  if (props.featured) return captures.filter(s => !['/docs/basecamp', '/docs/material-lab', '/docs/expedition'].includes(s.docs)).slice(0,3)
  return captures.filter(s => filter.value==='All' || filter.value===s.group)
})
function enlarge(shot) {
  open('image', shots.value.indexOf(shot), shots.value)
}
</script>
<template>
  <div v-if="!featured" class="choices" aria-label="Filter screenshots" role="group">
    <button v-for="name in filters" :key="name" :aria-pressed="filter===name" @click="filter=name">{{name}}</button>
    <span class="micro" aria-live="polite">{{ shots.length }} captures</span>
  </div>
  <div class="stills">
    <figure v-for="(s,i) in shots" :key="s.src">
      <button class="print" :aria-label="'Enlarge '+s.name" @click="enlarge(s)">
        <img :src="s.thumb" :alt="s.alt" loading="lazy" width="768" height="432">
        <span><Icon name="expand" :size="18"/></span>
      </button>
      <figcaption>
        <span class="micro">{{ featured ? '0'+(i+1) : s.group }}</span>
        <button @click="enlarge(s)">{{ s.name }}</button>
      </figcaption>
      <p v-if="!featured" class="shot-description">{{ s.description }}</p>
      <div v-if="!featured" class="shot-info">
        <code>{{ s.cmd }}</code><a :href="s.docs" :aria-label="'Guide to '+s.name">Guide <Icon name="arrow" :size="15" /></a>
      </div>
    </figure>
  </div>
</template>
