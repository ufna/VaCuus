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

    if (typeof window === 'undefined' || typeof window.ym !== 'function') return

    // VitePress calls router.go() on startup too. Metrica's init already
    // counted that page. Only report navigation to a different document.
    let referer = window.location.href
    router.onAfterRouteChange = async () => {
      await nextTick() // Wait for VitePress to update document.title.
      const url = window.location.href
      if (url.split('#')[0] === referer.split('#')[0]) return
      window.ym(METRIKA_ID, 'hit', url, { referer })
      referer = url
    }
  }
}
