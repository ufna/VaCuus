import { computed, inject, onMounted, onUnmounted, provide, ref, watch } from 'vue'

const motionKey = Symbol('page motion')

export function usePageMotion(media) {
  const enabled = ref(true)
  const hidden = ref(false)
  const active = computed(() => enabled.value && !hidden.value && !media.value)
  provide(motionKey, { enabled, active })

  let preference
  const preferenceChanged = () => { enabled.value = !preference.matches }
  const visibilityChanged = () => { hidden.value = document.hidden }
  onMounted(() => {
    preference = window.matchMedia('(prefers-reduced-motion: reduce)')
    preferenceChanged()
    visibilityChanged()
    preference.addEventListener('change', preferenceChanged)
    document.addEventListener('visibilitychange', visibilityChanged)
  })
  onUnmounted(() => {
    preference.removeEventListener('change', preferenceChanged)
    document.removeEventListener('visibilitychange', visibilityChanged)
  })
  return { active, enabled }
}

function useInView(element, rootMargin = '0px', threshold = 0) {
  const visible = ref(false)
  let observer
  onMounted(() => {
    if (!window.IntersectionObserver) {
      visible.value = true
      return
    }
    observer = new IntersectionObserver(([entry]) => {
      visible.value = entry.isIntersecting && entry.intersectionRatio >= threshold
    }, { rootMargin, threshold })
    observer.observe(element.value)
  })
  onUnmounted(() => observer?.disconnect())
  return visible
}

// Each sequence runs once. Keep the final state readable in the server HTML,
// when motion is disabled and when a visitor jumps between the steps.
export function useSequence(element, durations) {
  const { active, enabled } = inject(motionKey)
  const visible = useInView(element, '-8% 0px -12% 0px')
  const stage = ref(durations.length)
  const running = ref(false)
  const sequence = ref(0)
  const timed = ref(false)
  const playing = computed(() => running.value && active.value && visible.value)
  let started = false

  function select(index) {
    started = true
    timed.value = false
    running.value = false
    stage.value = index
  }
  function replay() {
    started = true
    sequence.value++
    timed.value = enabled.value
    stage.value = enabled.value ? 0 : durations.length
    running.value = enabled.value
  }
  function toggle() {
    if (stage.value === durations.length) replay()
    else {
      timed.value = true
      running.value = !running.value
    }
  }
  watch(visible, inView => {
    if (inView && !started) replay()
  })
  watch(enabled, on => {
    if (!on && (running.value || timed.value)) select(durations.length)
  })
  // A paused or offscreen step resumes with its remaining time, like its CSS animation.
  let remaining = 0
  watch([playing, stage, sequence], ([play, index, run], [,last, priorRun], cleanup) => {
    if (last !== index || run !== priorRun || !remaining) remaining = durations[index] ?? 0
    if (!play) return
    const start = performance.now()
    const timer = setTimeout(() => {
      if (++stage.value === durations.length) running.value = false
    }, remaining)
    cleanup(() => {
      clearTimeout(timer)
      remaining = Math.max(0, remaining - (performance.now() - start))
    })
  })
  return { enabled, stage, running, playing, timed, select, replay, toggle }
}

// Load the small silent loop only when the screen can actually play it.
// The poster and the full-size player still work when autoplay is unavailable.
export function useInlineTour(video, src = '/northbound/basecamp-inline.mp4') {
  const { active } = inject(motionKey)
  const visible = useInView(video, '0px', .35)
  watch([active, visible], ([on, inView], _, cleanup) => {
    const player = video.value
    if (!player || !on || !inView || navigator.connection?.saveData) return
    if (!player.src) player.src = src
    player.muted = true
    player.play().catch(() => { /* Keep the poster if the browser blocks autoplay. */ })
    cleanup(() => player.pause())
  })
}

// Only the three illustration layers move. Buttons and hit targets stay anchored.
export function useDepth(scene) {
  const { active } = inject(motionKey)
  const visible = useInView(scene)
  watch([visible, active], ([inView, on], previous, cleanup) => {
    if (!inView || !on) return
    const el = scene.value
    const layers = ['.peaks', '.portrait', '.wind'].map(selector => el.querySelector(selector))
    let x = 0, y = 0, frame = 0
    function draw() {
      frame = 0
      const depth = Math.min(1, window.scrollY / el.clientHeight)
      const mobile = el.clientWidth <= 760
      layers[0].style.translate = `${x * -9}px ${y * -6 + depth * (mobile ? 34 : 96)}px`
      layers[1].style.translate = `${x * 12}px ${y * 7 + depth * (mobile ? 11 : 33)}px`
      layers[2].style.translate = `${x * 24}px ${y * 14 - depth * 65}px`
    }
    function queue() {
      if (!frame) frame = requestAnimationFrame(draw)
    }
    function move(event) {
      if (event.pointerType !== 'mouse') return
      const box = el.getBoundingClientRect()
      x = 2 * (event.clientX - box.left) / box.width - 1
      y = 2 * (event.clientY - box.top) / box.height - 1
      queue()
    }
    function reset() { x = y = 0; queue() }
    el.addEventListener('pointermove', move)
    el.addEventListener('pointerleave', reset)
    window.addEventListener('scroll', queue, { passive: true })
    window.addEventListener('resize', reset)
    draw()
    cleanup(() => {
      cancelAnimationFrame(frame)
      el.removeEventListener('pointermove', move)
      el.removeEventListener('pointerleave', reset)
      window.removeEventListener('scroll', queue)
      window.removeEventListener('resize', reset)
      layers.forEach(layer => layer.style.removeProperty('translate'))
    })
  })
}

export function useEntrances(main, route, enabled) {
  watch([() => route.data.relativePath, main, enabled], ([path, root, on], previous, cleanup) => {
    if (!root || !on || !window.IntersectionObserver) return
    const observer = new IntersectionObserver(entries => {
      for (const { isIntersecting, target } of entries) {
        if (!isIntersecting) continue
        observer.unobserve(target)
        target.classList.add('arrive')
      }
    }, { rootMargin: '0px 0px -6% 0px' })
    const sections = root.querySelectorAll('[data-enter], .gallery .block-head, .gallery figure, .show-lead, .bench .block')
    sections.forEach(section => observer.observe(section))
    cleanup(() => {
      observer.disconnect()
      sections.forEach(section => section.classList.remove('arrive'))
    })
  }, { flush: 'post' })
}
