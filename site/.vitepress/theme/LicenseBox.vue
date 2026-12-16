<script setup>
// The Free | Commercial readout. A component rather than markup in Home.vue because it is
// read twice: closing the landing page, and opening /license. Every figure and
// URL in it comes from commerce.js, so the price exists once in the source.
//
// It renders in two different CSS contexts — the landing (markdownStyles: false, no prose
// wrapper) and /license (inside .vp-doc, which styles ul/li/a/h3 of its own accord). That is
// why every rule in style.css under .vc-lic is two classes deep: .vp-doc's selectors are
// (0,1,1) and would otherwise win.
import Icon from './Icon.vue'
import PurchaseIcon from './PurchaseIcon.vue'
import { BUY_URL, PRICE, PRICE_UNIT, DOWNLOAD_URL, CONTACT_EMAIL, FAB_URL, OPTKOD_INVOICE_URL, buyHref } from './commerce.js'

const buy = buyHref()
</script>

<template>
  <div class="vc-lic">
    <!-- ======================================================== free == -->
    <section class="vc-lic-col" aria-label="Free use">
      <span class="vc-ticks" aria-hidden="true"><i /><i /><i /><i /></span>
      <h3 class="vc-lic-h">Free</h3>
      <p class="vc-lic-fig">
        <b>$0</b>
        <span>no signup, no licence key</span>
      </p>

      <p class="vc-lic-when">
        Build, evaluate and release a noncommercial project without a time limit.
      </p>

      <ul class="vc-lic-list">
        <li>Read, fork and modify the source</li>
        <li>Prototypes, evaluation, internal tools, game jams</li>
        <li>Ship a free, hobby or academic game</li>
        <li>Full source and tests for UE 5.6–5.9</li>
      </ul>

      <div class="vc-lic-cta">
        <a class="vc-btn" :href="DOWNLOAD_URL" target="_blank" rel="noreferrer">
          <Icon name="github" :size="19"/> Download free
        </a>
      </div>

      <p class="vc-lic-foot">
        GitHub Releases &mdash; one archive per engine version, with
        <code>SHA256SUMS.txt</code> beside them.
      </p>
      <p class="vc-lic-foot">
        The free and commercial licenses use the same plugin.
      </p>
    </section>

    <!-- ================================================== commercial == -->
    <section class="vc-lic-col vc-lic-buy" aria-label="Commercial licence">
      <span class="vc-ticks" aria-hidden="true"><i /><i /><i /><i /></span>
      <h3 class="vc-lic-h">Commercial</h3>
      <p class="vc-lic-fig">
        <b>{{ PRICE }}</b>
        <span>{{ PRICE_UNIT }}</span>
      </p>

      <p class="vc-lic-when">
        Needed when you ship or operate a product for commercial advantage or monetary
        compensation.
      </p>

      <ul class="vc-lic-list">
        <li>One title, any team size</li>
        <li>Direct licences include all 1.x and 2.x releases</li>
        <li>Invoices and custom terms available from the author</li>
      </ul>

      <div class="vc-lic-cta">
        <a class="vc-btn vc-btn-primary" :href="buy">
          <PurchaseIcon v-if="BUY_URL" channel="crypto"/>{{ BUY_URL ? 'Pay with crypto' : 'Request a license' }}
        </a>
        <!-- FAB_URL is live today, so the <a> below is the branch that renders. The
             disabled <button> stays as the null branch — a route that exists but cannot be
             linked yet is stated and marked, never hidden — and `disabled` on a real
             <button> is what keeps it out of the tab order and unclickable; a styled <a>
             with no href would still be announced as a link to a screen reader. -->
        <button v-if="!FAB_URL" class="vc-btn vc-btn-soon" type="button" disabled>
          Fab, <span class="vc-lic-soon">soon</span>
        </button>
        <a v-else class="vc-btn" :href="FAB_URL" target="_blank" rel="noreferrer">
          <PurchaseIcon channel="fab"/> Buy on Fab
        </a>
        <a class="vc-btn" :href="OPTKOD_INVOICE_URL" lang="ru" title="По счёту для российских организаций и ИП">
          <PurchaseIcon channel="invoice"/> Счёт юрлицам и ИП
        </a>
      </div>

      <p class="vc-lic-foot">
        Consoles, source escrow or purchase-order terms &mdash;
        <a :href="`mailto:${CONTACT_EMAIL}`">{{ CONTACT_EMAIL }}</a>
      </p>
      <p class="vc-lic-foot">
        Ship the copy you develop with. The plugin requires no activation.
      </p>
    </section>
  </div>
</template>
