import { createHash } from 'node:crypto'
import { readFileSync } from 'node:fs'
import { defineConfig } from 'vitepress'
import icons from './theme/platformIcons.js'
import { GA4_ID, METRIKA_ID } from './analytics.js'

// package.json overrides Vite to 6.4.4: stable VitePress 1.6.4 pins the
// vulnerable Vite 5 branch. Its Vue plugin supports Vite 6; retain this pin
// until VitePress ships a compatible stable dependency update.

// Site root is site/, so index.md -> /, ai.md -> /ai, license.md -> /license,
// docs/*.md -> /docs/*.
// docs/*.md are copies synced from the repo's docs/buyer/ by scripts/sync-docs.mjs
// (wired to predev/prebuild) — never edit them here.

// VitePress uses the History API. GA4's enhanced measurement tracks those
// changes, while Metrica needs the explicit navigation hits in theme/index.js.
const ANALYTICS = `
if (location.origin === 'https://vacuus.ufna.dev' &&
    navigator.doNotTrack !== '1' && !navigator.globalPrivacyControl) {
  const loadTag = src => {
    const script = document.createElement('script')
    script.async = true
    script.src = src
    document.head.append(script)
  }

  window.ym = window.ym || function () { (window.ym.a ||= []).push(arguments) }
  window.ym.l = Date.now()
  window.ym(${METRIKA_ID}, 'init', {
    ssr: true, webvisor: false, clickmap: true, referrer: document.referrer,
    url: location.href, accurateTrackBounce: true, trackLinks: true
  })
  loadTag('https://mc.yandex.ru/metrika/tag.js?id=${METRIKA_ID}')

  window.dataLayer = window.dataLayer || []
  window.gtag = function () { window.dataLayer.push(arguments) }
  window.gtag('js', new Date())
  window.gtag('config', '${GA4_ID}', { allow_google_signals: false, allow_ad_personalization_signals: false })
  loadTag('https://www.googletagmanager.com/gtag/js?id=${GA4_ID}')
}
`

// A new image gets a new preview URL even when the page address stays the same.
function card(file, alt) {
  const image = readFileSync(new URL('../public/' + file, import.meta.url))
  const version = createHash('sha256').update(image).digest('hex').slice(0, 12)
  return { url: 'https://vacuus.ufna.dev/' + file + '?v=' + version, alt }
}
const productCard = card('og.jpg', 'VaCuus AI-first game UI for Unreal Engine 5, with the Northbound climber and inventory.')
const showcaseCard = card('northbound/share.jpg', 'Play Northbound, the VaCuus demo where a cable car climbs through snow-covered peaks.')

const expeditionCard = card('northbound/expedition.jpg', 'Northbound Expedition, the VaCuus UI plugin demo running in Unreal Engine 5 on the web.')

export default defineConfig({
  title: 'VaCuus',
  // First sentence of the descriptor a buyer reads in Edit -> Plugins (VaCuus.uplugin
  // "Description"); the storefront pitch and the site's meta description are the same claim.
  description:
    "Build your game's interface in HTML and CSS, rendered entirely off the game thread — " +
    'menus, HUDs and in-world panels that cost the game thread nothing but input.',

  cleanUrls: true,
  lastUpdated: true,

  head: [
    ['link', { rel: 'icon', type: 'image/png', sizes: '32x32', href: '/favicon-32.png' }],
    ['link', { rel: 'icon', type: 'image/png', sizes: '512x512', href: '/favicon-512.png' }],
    ['link', { rel: 'icon', type: 'image/svg+xml', href: '/mark.svg' }],
    ['link', { rel: 'apple-touch-icon', href: '/apple-touch-icon.png' }],
    ['meta', { property: 'og:type', content: 'website' }],
    ['meta', { property: 'og:site_name', content: 'VaCuus' }],
    // Site-ownership verification for Heleket. It must be served on every page of the
    // origin, so it belongs in the global head, not on one page.
    ['meta', { name: 'heleket', content: '4aea48a5' }]
  ],

  // The counter is injected here rather than appended to `head` above because transformHead
  // runs only in the SSG render pass — `vitepress build`, never `vitepress dev`. A local dev
  // session therefore serves no tag at all and localhost cannot land in the statistics.
  transformHead: ({ pageData }) => {
    const path = pageData.relativePath.replace(/(?:index)?\.md$/, '')
    const url = 'https://vacuus.ufna.dev/' + path
    const image = path === 'showcase' ? showcaseCard : path === 'docs/expedition' ? expeditionCard : productCard
    const title = `VaCuus — ${pageData.title}`
    const description = pageData.description || 'Documentation for the VaCuus UI plugin for Unreal Engine.'
    return [
      // Start decoding the embedded faces before first layout. Otherwise
      // Chromium can paint empty buttons for a frame even with no font request.
      ['script', {}, `for (const face of document.fonts || []) {
        if (face.family.endsWith(' Screen')) face.load().catch(() => {})
      }`],
      ['script', {}, ANALYTICS],
      ['link', { rel: 'canonical', href: url }],
      ['meta', { property: 'og:url', content: url }],
      ['meta', { property: 'og:title', content: title }],
      ['meta', { property: 'og:description', content: description }],
      ['meta', { property: 'og:image', content: image.url }],
      ['meta', { property: 'og:image:type', content: 'image/jpeg' }],
      ['meta', { property: 'og:image:width', content: '1200' }],
      ['meta', { property: 'og:image:height', content: '630' }],
      ['meta', { property: 'og:image:alt', content: image.alt }],
      ['meta', { name: 'twitter:card', content: 'summary_large_image' }],
      ['meta', { name: 'twitter:title', content: title }],
      ['meta', { name: 'twitter:description', content: description }],
      ['meta', { name: 'twitter:image', content: image.url }],
      ['meta', { name: 'twitter:image:alt', content: image.alt }]
    ]
  },

  // The snippet's no-JS pixel, which cannot ride along in the head: the HTML parser's "in
  // head noscript" insertion mode admits only link/style/meta, so an <img> there is a parse
  // error that ejects the element into the body regardless. Put it in the body to begin
  // with. It lands after #app — the element Vue hydrates — so hydration never sees it.
  transformHtml: (code) =>
    code.replace(
      '</body>',
      `<noscript><div><img src="https://mc.yandex.ru/watch/${METRIKA_ID}" style="position:absolute; left:-9999px;" alt="" /></div></noscript></body>`
    ),

  markdown: {
    // VitePress marks fenced blocks `v-pre` but not INLINE code, so Vue's template
    // compiler interpolates `{{ ... }}` inside a `<code>` span. localization.md documents
    // VaCuus's own `{{ t.key }}` syntax in prose — `{{ t.2p_mode }}` is not valid
    // JavaScript, and the build fails on it rather than mis-rendering. Marking every
    // inline span v-pre keeps the source text verbatim; nothing here wants interpolation.
    config: (md) => {
      md.renderer.rules.code_inline = (tokens, idx) =>
        `<code v-pre>${md.utils.escapeHtml(tokens[idx].content)}</code>`

      // ...and an inline span may WRAP a line: ai-guide.md line 114 opens a code span that
      // closes on line 115, which begins `<file>: <line>`. This renderer's html_block rule
      // lets an unknown tag at the start of a continuation line terminate the paragraph
      // (CommonMark type 7 may not), so the span never forms and the raw `<file>` reaches
      // Vue as an unclosed element. Refusing to terminate a paragraph is the narrow fix; an
      // HTML block that starts after a blank line — the only kind these pages use, e.g.
      // localization.md's `<br>` cells — still parses exactly as before.
      const htmlBlock = md.block.ruler.__rules__.find((r) => r.name === 'html_block').fn
      md.block.ruler.at('html_block', (state, startLine, endLine, silent) =>
        silent ? false : htmlBlock(state, startLine, endLine, silent)
      )
    }
  },

  // Apex domain (vacuus.ufna.dev via public/CNAME), so the site is served from the root.
  base: '/',

  themeConfig: {
    logo: '/mark.svg',
    nav: [
      { text: 'Showcase', link: '/showcase' },
      { text: 'Built for AI', link: '/ai' },
      { text: 'Performance', link: '/performance' },
      { text: 'Docs', link: '/docs/setup', activeMatch: '^/docs/' },
      { text: 'License', link: '/license' },
      { text: 'Consultation', link: '/support' }
    ],

    sidebar: {
      '/docs/': [
        {
          // README.md "Read these, in this order" — the order is the page order.
          text: 'Documentation',
          items: [
            { text: 'Setup', link: '/docs/setup' },
            { text: 'Gotchas', link: '/docs/gotchas' },
            { text: 'RCSS Matrix', link: '/docs/rcss-matrix' },
            { text: 'Performance Guide', link: '/docs/perf-guide' },
            { text: 'AI Guide', link: '/docs/ai-guide' },
            { text: 'Automated Preview', link: '/docs/preview' },
            { text: 'MCP and agent tools', link: '/docs/agent-tools' },
            { text: 'TypeScript and project checks', link: '/docs/project-tools' },
            { text: 'Capture and record', link: '/docs/capture' },
            { text: 'Agent QA and exploration', link: '/docs/agent-qa' },
            { text: 'Visual audits', link: '/docs/visual-audit' },
            { text: 'Northbound Expedition', link: '/docs/expedition' },
            { text: 'Settings, party and media', link: '/docs/expedition-integration' },
            { text: 'UMG and Figma imports', link: '/docs/import-ui' },
            { text: 'Expedition Basecamp', link: '/docs/basecamp' },
            { text: 'Gameplay systems', link: '/docs/gameplay-systems' },
            { text: 'Feedback and loading', link: '/docs/feedback-loading' },
            { text: 'Assets and themes', link: '/docs/assets-and-tokens' },
            { text: 'Profiling and reload', link: '/docs/runtime-iteration' },
            { text: 'GAS and MVVM', link: '/docs/model-integrations' },
            { text: 'Multiplayer and spatial input', link: '/docs/multiplayer-input' },
            { text: 'Game Components', link: '/docs/game-components' },
            { text: 'Advanced game UI', link: '/docs/advanced-game-ui' },
            { text: 'Enhanced Input', link: '/docs/game-input' },
            { text: 'World Markers', link: '/docs/markers' },
            { text: 'CommonUI', link: '/docs/common-ui' },
            { text: 'Grid and calc()', link: '/docs/layout' },
            { text: 'CSS and smooth edges', link: '/docs/rendering-2' },
            { text: 'Shadows and Masks', link: '/docs/layers' },
            { text: 'Typography', link: '/docs/typography' },
            { text: 'Accessibility', link: '/docs/accessibility' },
            { text: 'World Panels', link: '/docs/world-tonemap' },
            { text: '3D items and Niagara', link: '/docs/scene-integration' },
            { text: 'Localization', link: '/docs/localization' },
            { text: 'SVG and Lottie', link: '/docs/vector-assets' },
            { text: 'Materials, Focus and Layout', link: '/docs/ui-recipes' }
          ]
        }
      ]
    },

    socialLinks: [{
      icon: { svg: `<svg viewBox="0 0 24 24" fill="currentColor"><path d="${icons.github}"/></svg>` },
      ariaLabel: 'GitHub',
      link: 'https://github.com/ufna/VaCuus'
    }],

    search: { provider: 'local' },

    outline: { level: [2, 3] }
  }
})
