// Shared by the documentation and the standalone Unreal build.
export const METRIKA_ID = 111665991
export const GA4_ID = 'G-NY2RJRK2D0'

if (typeof window !== 'undefined' && location.origin === 'https://vacuus.ufna.dev' &&
    navigator.doNotTrack !== '1' && !navigator.globalPrivacyControl) {
  if (location.pathname.startsWith('/play/')) {
    // The UE service worker can reload the page to activate cross-origin isolation.
    // Wait for the menu or a terminal failure, and never capture game inputs.
    let recorded = false
    const finish = name => {
      if (recorded) return
      recorded = true
      start(true)
      track(name)
    }
    window.addEventListener('vacuus-playable', () => finish('demo_start'), { once: true })
    window.addEventListener('ue-error', () => finish('demo_error'), { once: true })
  } else {
    start(false)
    observeActions()
  }
}

function start(game) {
  const load = src => {
    const script = document.createElement('script')
    script.async = true
    if (game) script.crossOrigin = 'anonymous'
    script.src = src
    document.head.append(script)
  }
  window.ym ||= function () { (window.ym.a ||= []).push(arguments) }
  window.ym.l = Date.now()
  window.ym(METRIKA_ID, 'init', {
    ssr: true, webvisor: false, clickmap: !game, trackLinks: !game,
    accurateTrackBounce: true, referrer: document.referrer,
    url: game ? location.origin + '/play/' : location.href
  })
  window.dataLayer ||= []
  window.gtag = function () { window.dataLayer.push(arguments) }
  window.gtag('js', new Date())
  window.gtag('config', GA4_ID, {
    allow_google_signals: false, allow_ad_personalization_signals: false,
    ...(game ? { page_location: location.origin + '/play/' } : {})
  })
  load('https://mc.yandex.ru/metrika/tag.js?id=' + METRIKA_ID)
  load('https://www.googletagmanager.com/gtag/js?id=' + GA4_ID)
}

// Only caller-defined constants may become event values, never a link or form field.
function track(name, params = {}) {
  window.gtag('event', name, params)
  window.ym(METRIKA_ID, 'reachGoal', name, params)
}

function observeActions() {
  const pending = 'vacuus.contact.pending'
  if (location.pathname === '/support' && location.hash === '#message-sent') {
    // The service redirects here only after accepting the message. Consume the
    // short-lived marker once so reloads and shared confirmation links don't count.
    try {
      const elapsed = Date.now() - Number(sessionStorage.getItem(pending))
      sessionStorage.removeItem(pending)
      if (elapsed >= 0 && elapsed < 300000) track('generate_lead')
    } catch { /* Storage can be disabled. Never guess a conversion. */ }
  }

  window.addEventListener('vacuus-navigation', event => {
    window.ym(METRIKA_ID, 'hit', location.href, { referer: event.detail })
  })
  document.addEventListener('click', event => {
    const link = event.target.closest?.('a[href]')
    if (!link) return
    const href = link.href
    if (href === 'https://pay.vacuus.ufna.dev/consultation') track('crypto_checkout')
    else if (href === 'https://optcode.team/vacuus/#invoice') track('invoice_checkout')
    else if (href === 'https://t.me/ufna4') track('contact_click', { method: 'telegram' })
    else if (href === 'mailto:ufna@ufna.dev') track('contact_click', { method: 'email' })
    else if (href === 'https://github.com/ufna/VaCuus/releases') track('download_click')
    else if (link.origin === location.origin && link.pathname === '/play/') track('demo_click')
    else if (link.getAttribute('href') === '/support') track('support_open')
    else if (link.getAttribute('href').startsWith('#contact')) track('contact_open')
  }, true)
  const started = new WeakSet()
  document.addEventListener('focusin', event => {
    const form = event.target.closest?.('#contact form')
    if (!form || started.has(form)) return
    started.add(form)
    track('contact_start')
  })
  document.addEventListener('submit', event => {
    if (!event.target.matches('#contact form') || event.defaultPrevented) return
    try { sessionStorage.setItem(pending, String(Date.now())) } catch { /* Optional. */ }
    track('contact_submit')
  })
}
