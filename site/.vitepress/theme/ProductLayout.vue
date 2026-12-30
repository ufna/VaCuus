<script setup>
import { computed, ref, shallowRef, watch, provide, defineAsyncComponent, nextTick } from 'vue'
import { Content, useRoute } from 'vitepress'
import { DOWNLOAD_URL, TERMS_URL, CONTACT_EMAIL, TELEGRAM } from './commerce.js'
import AuthorCredit from './AuthorCredit.vue'
import Icon from './Icon.vue'
import { usePageMotion, useEntrances } from './motion.js'
import './motion.css'
import { captures } from './captures.js'
const Play = defineAsyncComponent(() => import('./Play.vue'))
const route = useRoute()
const menu = ref(false)
const navButton = ref(null)
const dialog = ref(null)
const media = ref('')
const movies = {
  movie: {
    title: 'Northbound', duration: '0:18', src: '/northbound/northbound.mp4', poster: '/northbound/kit-thumb.webp',
    label: 'Northbound gear selection, timed boosts, and summit results'
  },
  vault: {
    title: 'Aurora Vault', duration: '0:37', engine: 'Unreal Engine 5.9', src: '/northbound/aurora-vault.mp4', poster: '/features/vault.webp',
    label: 'Niagara refracts a 3D chest, the reward bar and the world behind them. English captions.'
  },
  lab: {
    title: 'Material Lab', duration: '0:30', engine: 'Unreal Engine 5.9', src: '/northbound/lab.mp4', poster: '/features/lab.webp',
    label: 'Six Unreal UI materials responding to charge and tint changes in Material Lab'
  },
  basecamp: {
    title: 'Basecamp tour', duration: '0:22', src: '/northbound/basecamp.mp4?v=60fps', poster: '/northbound/basecamp-cover.webp',
    label: 'Expedition Basecamp suit selection, radio call, trail map and cache'
  }
}
const movieStart = ref(0)
const movie = computed(() => movies[media.value])
const main = ref(null)
const { active, enabled } = usePageMotion(media)
useEntrances(main, route, enabled)
const slides = shallowRef(captures)
const slide = ref(0)
const item = ref(0)
const nav = [
  ['/showcase', 'Showcase'], ['/ai', 'Built for AI'], ['/performance', 'Performance'],
  ['/docs/setup', 'Docs']
]
const git = 'https://github.com/ufna/VaCuus'
function open(kind, index = 0, group = captures) {
  if (kind === 'image') {
    slides.value = group
    slide.value = index
  }
  if (kind === 'play') item.value = index
  movieStart.value = movies[kind] ? index : 0
  media.value = kind
  nextTick(() => dialog.value?.showModal())
}
provide('openMedia', open)
function step(by) {
  if (media.value === 'image') slide.value = (slide.value + by + slides.value.length) % slides.value.length
}
function hideMenu() {
  if (menu.value) navButton.value?.focus()
  menu.value = false
}
watch(() => route.path, () => {
  menu.value = false
  dialog.value?.close()
})
</script>
<template>
  <div class="product dark" :class="{ still: !enabled, suspended: !active }">
    <a class="skip-site" href="#main">Skip to content</a>
    <header class="mast" @keydown.esc="hideMenu">
      <div class="wrap mast-in">
        <a class="brand" href="/" aria-label="VaCuus home"><img src="/mark.svg" width="46" height="38" alt="">VaCuus</a>
        <nav id="main-nav" aria-label="Main" :class="{expanded: menu}">
          <a v-for="[url,label] in nav" :key="url" :href="url" :aria-current="route.path === url ? 'page' : undefined" @click="menu=false">{{ label }}</a>
        </nav>
        <div class="mast-actions">
          <a :href="git" class="gh" aria-label="VaCuus on GitHub"><Icon name="github" :size="23" /></a>
          <a href="/support" class="cta small consult" aria-label="Book a consultation with the author">
            <Icon name="chat" :size="18"/><b>Book a </b>consultation
          </a>
          <a :href="DOWNLOAD_URL" class="cta small download" aria-label="Download free"><Icon name="down" :size="17"/><b>Download</b><span> free</span></a>
          <button ref="navButton" class="nav-toggle" type="button" aria-controls="main-nav"
            :aria-label="menu ? 'Close menu' : 'Open menu'" :aria-expanded="menu" @click="menu=!menu">
            <Icon :name="menu ? 'close' : 'menu'" :size="24"/>
          </button>
        </div>
      </div>
    </header>
    <main id="main" ref="main" @click="menu=false"><Content /></main>
    <footer class="end">
      <div class="wrap">
        <div class="end-cols">
          <div>
            <a class="brand" href="/"><img src="/mark.svg" width="44" height="36" alt="">VaCuus</a>
            <p>Game UI for Unreal&nbsp;Engine.</p>
            <AuthorCredit />
          </div>
          <nav aria-label="Product"><b>Product</b>
            <a href="/showcase">Showcase</a><a href="/performance">Performance</a>
            <a href="/license">MIT license</a><a :href="DOWNLOAD_URL">Releases</a>
          </nav>
          <nav aria-label="Resources"><b>Resources</b>
            <a href="/docs/setup">Documentation</a><a href="/ai">Built for AI</a>
            <a href="/docs/rcss-matrix">RCSS support</a><a :href="git">GitHub</a>
          </nav>
          <nav aria-label="Support"><b>Support</b><a href="/support">Work with the author</a><a :href="git+'/issues'">Report an issue</a>
            <a class="tg-link" :href="TELEGRAM"><Icon name="telegram" :size="18"/> Telegram @ufna4</a><a :href="'mailto:'+CONTACT_EMAIL">Contact</a>
          </nav>
        </div>
        <div class="fineprint"><span>© 2026 Vladimir Alyamkin</span><a :href="TERMS_URL">Service terms</a>
          <a href="/privacy">Privacy &amp; analytics</a></div>
      </div>
    </footer>
    <dialog ref="dialog" class="lightbox" aria-labelledby="modal-title" @close="media=''"
      @click.self="dialog.close()" @keydown.left="step(-1)" @keydown.right="step(1)">
      <section v-if="media" class="viewer">
        <div class="viewer-head">
          <span class="micro" id="modal-title">{{ media==='image' ? slides[slide].name : movie?.title ?? 'Northbound' }}</span>
          <span class="viewer-detail">{{ media==='image' ? 'Unreal Engine' : movie ? (movie.engine || 'VaCuus Preview') + ' / ' + movie.duration : 'Playable web sample' }}</span>
          <button aria-label="Close" class="square" autofocus @click="dialog.close()"><Icon name="close"/></button>
        </div>
        <template v-if="media==='image'">
          <img :src="slides[slide].src" :alt="slides[slide].alt">
          <div class="viewer-foot">
            <template v-if="slides.length > 1">
              <button class="square" aria-label="Previous screenshot" @click="step(-1)"><Icon name="prev"/></button>
              <span aria-live="polite">{{slide+1}} / {{slides.length}}</span>
              <button class="square" aria-label="Next screenshot" @click="step(1)"><Icon name="next"/></button>
            </template>
            <a :href="slides[slide].src" target="_blank" rel="noopener">Full size <Icon name="external" :size="15"/></a>
          </div>
        </template>
        <template v-else-if="movie">
          <video :src="movie.src" :poster="movie.poster" autoplay controls playsinline muted :aria-label="movie.label"
            @loadedmetadata="movieStart && ($event.target.currentTime = movieStart)"></video>
          <div class="viewer-foot"><span>Video without audio</span>
            <a :href="movie.src" download>Save MP4 <Icon name="down" :size="16"/></a></div>
        </template>
        <Play v-else :index="item" />
      </section>
    </dialog>
  </div>
</template>
