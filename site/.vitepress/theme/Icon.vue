<script setup>
import icons from './platformIcons.js'
defineProps({name: String, size: { type: Number, default: 20 }})
const lines = {
  web:'M22 12a10 10 0 1 1-20 0 10 10 0 1 1 20 0M2 12h20M12 2c-6 5-6 15 0 20 6-5 6-15 0-20Z',
  jacket:'m9 3 3 4 3-4 4 2 3 10-3 1-2-5v10H7V11l-2 5-3-1L5 5z M12 7v14M9 3h6',
  radio:'M6 6h12v15H6z M8 6V1m6 5V4h2v2M9 10h6m-6 3h6m-6 4h1',
  map:'M3 5l6-3 6 3 6-3v17l-6 3-6-3-6 3z M9 2v17m6-14v17',
  cache:'M3 10V7l3-3h12l3 3v3M3 10h18v10H3z M7 4v6m10-6v6M10 10v4h4v-4',
  layers:'M2 7l10-5 10 5-10 5-10-5zm0 5 10 5 10-5M2 17l10 5 10-5',
  pause: 'M8 5h2v14H8zM15 5h2v14h-2z',
  replay: 'M3 5v6h6M3.3 11a9 9 0 1 1 2.2 7',
  arrow: 'M3 12h17m-7-7 7 7-7 7',
  external: 'M5 19 19 5M6 5h13v13',
  chat: 'M6 4h12a3 3 0 0 1 3 3v8a3 3 0 0 1-3 3h-7l-6 4v-4a3 3 0 0 1-2-3V7a3 3 0 0 1 3-3Z M8 9h8 M8 13h5',
  down: 'M12 3v12m-5-5 5 5 5-5 M4 16v4h16v-4',
  next: 'm9 5 7 7-7 7',
  prev: 'm15 5-7 7 7 7',
  close: 'M5 5l14 14m0-14L5 19',
  menu: 'M3 6h18M3 12h18M3 18h18',
  expand:'M4 10V4h6m4 0h6v6m0 4v6h-6m-4 0H4v-6',
  copy: 'M9 9h12v12H9zM15 5V3H3v12h2',
  check: 'm3 13 6 6L21 5',
  pad: 'M5 6h14l3 11-2 2-5-4H9l-5 4-2-2z M8 9v4m-2-2h4m6-1h.1m2 2h.1',
}
</script>
<template>
  <svg :width="size" :height="size" viewBox="0 0 24 24" fill="none" aria-hidden="true">
    <circle v-if="name==='telegram'" cx="12" cy="12" r="11.5" fill="#fff" />
    <path v-if="icons[name]" :d="icons[name]" :fill="name === 'telegram' ? '#249bd7' : 'currentColor'" />
    <path v-else-if="name==='play'" d="M5 3.8q0-2 1.8-1L21 11q1.6 1 0 2L6.8 21.2q-1.8 1-1.8-1z" fill="currentColor"/>
    <path v-else :d="lines[name]" stroke="currentColor" stroke-width="1.85" stroke-linecap="round" stroke-linejoin="round"/>
  </svg>
</template>
