<script setup>
import icons from './platformIcons.js'
defineProps({name: String, size: { type: Number, default: 20 }})
const lines = {
  layers:'M2 7l10-5 10 5-10 5-10-5zm0 5 10 5 10-5M2 17l10 5 10-5',
  pause: 'M8 5h2v14H8zM15 5h2v14h-2z',
  replay: 'M3 5v6h6M3.3 11a9 9 0 1 1 2.2 7',
  arrow: 'M3 12h17m-7-7 7 7-7 7',
  external: 'M5 19 19 5M6 5h13v13',
  down: 'M12 3v12m-5-5 5 5 5-5 M4 16v4h16v-4',
  next: 'm9 5 7 7-7 7',
  prev: 'm15 5-7 7 7 7',
  close: 'M5 5l14 14m0-14L5 19',
  menu: 'M3 6h18M3 12h18M3 18h18',
  expand:'M4 10V4h6m4 0h6v6m0 4v6h-6m-4 0H4v-6',
  copy: 'M9 9h12v12H9zM15 5V3H3v12h2',
  check: 'm3 13 6 6L21 5',
  pad: 'M5 6h14l3 11-2 2-5-4H9l-5 4-2-2z M8 9v4m-2-2h4m6-1h.1m2 2h.1',
  ios:'M7 2h10v20H7zm4 17h2'
}
</script>
<template>
  <svg :width="size" :height="size" viewBox="0 0 24 24" fill="none" aria-hidden="true">
    <path v-if="icons[name]" :d="icons[name]" fill="currentColor" />
    <path v-else-if="name==='play'" d="M5 3.8q0-2 1.8-1L21 11q1.6 1 0 2L6.8 21.2q-1.8 1-1.8-1z" fill="currentColor"/>
    <path v-else :d="lines[name]" stroke="currentColor" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round"/>
  </svg>
</template>
