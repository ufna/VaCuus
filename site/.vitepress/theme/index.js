// The product pages share a header, media dialog and footer. Documentation retains VitePress search and navigation.
import { h, nextTick } from 'vue'
import { useData } from 'vitepress'
import DefaultTheme from 'vitepress/theme-without-fonts'
import ProductLayout from './ProductLayout.vue'
import LicenseBox from './LicenseBox.vue'
import DocsFooter from './DocsFooter.vue'
import { METRIKA_ID } from '../analytics.js'
import './style.css'
import './product.css'

// VitePress hides its stock footer when a sidebar is present. Use layout-bottom
// so the author and privacy links also appear on every documentation page.
const Layout = {
  setup() {
    const { frontmatter } = useData()
    return () => frontmatter.value.product ? h(ProductLayout) : h(DefaultTheme.Layout, null, {
        'layout-bottom': () => h(DocsFooter)
      })
  }
}

export default {
  extends: DefaultTheme,
  Layout,
  enhanceApp({ app, router }) {
    app.component('LicenseBox', LicenseBox)

    // VitePress is an SPA: after the first document load nothing navigates again, so the
    // tag's init-time hit would be the only pageview ever recorded and every step through
    // the docs sidebar would be invisible. onAfterRouteChange fires on an internal link
    // click (vitepress/dist/client/app/router.js:30) and on Back/Forward (router.js:175),
    // but NOT on the initial hydration — so the landing page is counted once, by init,
    // and not twice.
    let referer = typeof window === 'undefined' ? '' : window.location.href
    router.onAfterRouteChange = () => {
      // The build renders each page by driving this very router — renderPage() awaits
      // router.go(href) in Node — so the hook fires once per page with no window at all.
      // Verified the hard way: without this line `npm run build` dies on "window is not
      // defined" in .vitepress/.temp/app.js while rendering pages.
      if (typeof window === 'undefined') return
      // pushState runs before the page module loads (router.js:27) and Back/Forward has
      // already moved the address bar, so location IS the new page by the time this fires.
      const url = window.location.href
      // document.title is assigned by a watchEffect on route.data (client/app/composables/
      // head.js:36,44). Awaiting this hook only schedules that job; it has not run. Metrika
      // defaults a hit's title to document.title, so without the tick every pageview would
      // be filed under the title of the page the visitor just left.
      nextTick(() => {
        // Undefined under `vitepress dev`, where transformHead does not run and no tag is
        // served. That is what keeps a local session out of the statistics.
        if (typeof window.ym !== 'function') return
        window.ym(METRIKA_ID, 'hit', url, { referer })
        referer = url
      })
    }
  }
}
