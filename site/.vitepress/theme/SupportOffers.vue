<script setup>
import { onMounted, ref } from 'vue'
import Icon from './Icon.vue'
import { services, CONTACT_EMAIL, TELEGRAM, PAY, INVOICE } from './commerce.js'
defineProps({ dedicated: Boolean })
const topic = ref('engineering')
const contact = ref(null)

// A visitor can follow a rendered link before Vue attaches the click handlers.
// VitePress finishes its initial navigation using the URL from before that click.
onMounted(() => {
  const hash = window.location.hash
  if (hash === '#message-sent') {
    requestAnimationFrame(() => document.getElementById('message-sent')?.scrollIntoView({ behavior: 'instant' }))
    return
  }
  if (hash === '#contact-feature') topic.value = 'feature'
  else if (hash === '#contact-consultation') topic.value = 'consultation'
  else if (hash !== '#contact') return
  requestAnimationFrame(() => {
    if (window.location.hash === hash) contact.value?.scrollIntoView({ behavior: 'instant' })
  })
})
</script>

<template>
  <section class="wrap block help" :class="{ dedicated }" id="support">
    <div class="micro kicker">Professional support</div>
    <component :is="dedicated ? 'h1' : 'h2'">Work with <em>the author</em></component>
    <p class="intro">Get help from Vladimir Alyamkin, creator of VaCuus and VaRest.
      VaCuus itself is <a href="/license">free for commercial use under MIT</a>.</p>
    <div class="offers">
      <article v-for="offer in services" :key="offer.key" :id="offer.key">
        <div class="stripe">
          <Icon :name="offer.from ? 'layers' : 'pad'" :size="26"/>
          <span class="micro">{{ offer.from ? 'Implementation' : 'Code and UI review' }}</span>
        </div>
        <component :is="dedicated ? 'h2' : 'h3'" class="name">{{ offer.title }}</component>
        <p>{{ offer.description }}</p>
        <ul>
          <li v-for="item in offer.included" :key="item"><Icon name="check" :size="18"/>{{ item }}</li>
        </ul>
        <div class="cost">
          <span v-if="offer.from">From</span><strong>{{ offer.price }}</strong><span>USD / {{ offer.unit }}</span>
        </div>
        <template v-if="offer.key === 'consultation'">
          <a class="cta" :href="PAY+'/consultation'">{{ offer.action }} <Icon name="arrow" :size="19"/></a>
          <a class="cta ghost secondary" :href="INVOICE" lang="ru" aria-label="Оплата по счёту в России">
            <svg aria-hidden="true" width="24" height="16" viewBox="0 0 24 16" class="flag">
              <path fill="#fff" d="M0 0h24v16H0z"/>
              <path fill="#0039a6" d="M0 5.33h24V16H0z"/>
              <path fill="#d52b1e" d="M0 10.67h24V16H0z"/>
            </svg>
            Оплата по счёту
          </a>
        </template>
        <template v-else>
          <a class="cta ghost" target="_self" href="#contact" @click="topic='engineering'">{{ offer.action }} <Icon name="arrow" :size="19"/></a>
          <a class="cta ghost secondary" :href="TELEGRAM"><Icon name="telegram" :size="20"/> Telegram @ufna4</a>
          <p class="method"><a :href="'mailto:'+CONTACT_EMAIL">{{ CONTACT_EMAIL }}</a></p>
        </template>
      </article>
    </div>
    <div class="sponsor">
      <div>
        <strong>Sponsor a feature</strong>
        <p>Fund a capability your team needs and bring it to the community under MIT.</p>
      </div>
      <a class="text-btn" target="_self" href="#contact-feature" @click="topic='feature'">Propose a feature <Icon name="arrow"/></a>
    </div>
    <div id="contact" ref="contact" class="contact">
      <span id="contact-feature" class="contact-anchor" aria-hidden="true"></span>
      <span id="contact-consultation" class="contact-anchor" aria-hidden="true"></span>
      <div>
        <div class="micro kicker">Direct contact</div>
        <h2>Write to <em>Vladimir</em></h2>
        <p>Tell me what you’re building, which Unreal version you use and where you need help. Leave private files and credentials out.</p>
        <a class="text-btn" :href="TELEGRAM"><Icon name="telegram" :size="22"/> Telegram @ufna4</a>
        <a class="text-btn" :href="'mailto:'+CONTACT_EMAIL">{{ CONTACT_EMAIL }}</a>
      </div>
      <!-- Native #contact links update :target. VitePress uses pushState, which leaves it unchanged. -->
      <aside v-if="dedicated" id="message-sent" role="status">
        <h2>Message sent</h2>
        <p>Thank you. Vladimir will reply to the address you provided.</p>
        <a class="text-btn" target="_self" href="#contact">Send another message <Icon name="arrow"/></a>
      </aside>
      <form class="ym-disable-keys" :action="PAY+'/contact?confirmation=site'" method="post">
        <label>What do you need?
          <select name="topic" v-model="topic">
            <option value="engineering">Custom engineering</option>
            <option value="feature">Sponsor a feature</option>
            <option value="consultation">Ask about a consultation</option>
          </select>
        </label>
        <label>Reply email<input name="email" type="email" autocomplete="email" maxlength="200" required></label>
        <input hidden name="website" tabindex="-1" autocomplete="off">
        <label>Message<textarea name="message" minlength="10" maxlength="2400" rows="4" required></textarea></label>
        <div class="buttons">
          <button type="submit" class="cta">Send message <Icon name="arrow"/></button>
          <a href="/privacy">Privacy</a>
          <a href="/terms">Service terms</a>
        </div>
      </form>
    </div>
    <div v-if="dedicated" class="questions">
      <details open>
        <summary>How do I schedule a consultation?</summary>
        <p>After payment is confirmed you’ll receive a PDF certificate. Reply to that email with your topic, time zone and two dates that work for you. We’ll confirm a time together. You can also <a target="_self" href="#contact-consultation" @click="topic='consultation'">check availability before buying</a>.</p>
      </details>
      <details>
        <summary>Can I get help for free?</summary>
        <p>Yes. Start with the <a href="/docs/setup">setup guide</a> or open a <a href="https://github.com/ufna/VaCuus/issues">public issue</a> with steps to reproduce the problem. Include your plugin and engine versions.</p>
      </details>
      <details>
        <summary>How do I arrange a studio invoice?</summary>
        <p>Russian companies and individual entrepreneurs can <a :href="INVOICE">get a consultation invoice in rubles</a> from ОПТКОД. For other invoicing needs, <a target="_self" href="#contact">contact me</a> before paying.</p>
      </details>
    </div>
  </section>
</template>

<style scoped>
.help .intro { margin: 20px 0 34px; font-size: clamp(17px,1.5vw,21px); max-width: 62ch; }
.help .intro a { color: white; text-decoration: underline; text-decoration-color: var(--muted); text-underline-offset: .22em; }
.help.dedicated h1 { font-size:clamp(52px,7vw,100px); }
.offers { display:grid; grid-template-columns:repeat(2,minmax(0,1fr)); gap:20px; }
.offers article { padding:clamp(22px,3vw,44px); display:flex; flex-direction:column; border:1px solid #344763; background:linear-gradient(125deg,#142740,#0a1527 85%); border-radius:9px; }
.offers article:first-child { border-color:#ffda2380; }
.stripe, .cost, .offers li, .sponsor { display:flex; align-items:center; gap:12px; }
.stripe, li svg { color:var(--gold); }
.help .offers .name { font:var(--display); font-size:clamp(32px,3.3vw,50px); text-transform:uppercase; margin:21px 0 12px; }
.help p { color:var(--copy); }
.offers ul { margin:24px 0; display:grid; gap:10px; }
.cost { margin-top:auto; padding:24px 0; border-top:1px solid var(--line); color:var(--copy); font-size:14px; align-items:baseline; flex-wrap:wrap; gap:7px; }
.cost strong { font:var(--display); font-size:clamp(44px,4vw,60px); color:var(--white); }
.sponsor { margin-top:20px; border-block:1px solid var(--line); padding:25px 0; justify-content:space-between; }
.sponsor strong { font-size:21px; }
.sponsor p { margin-top:4px; }
.sponsor a { flex:none; }
.help .questions { margin-top:46px; }
.help .secondary { margin-top:12px; }
.flag { border-radius:3px; }
.help .method { margin-top:14px; color:var(--copy); font-size:14px; text-align:center }
.help .method a, .help form a { color:white; text-decoration:underline; text-underline-offset:3px }
.contact, .contact-anchor { scroll-margin-top:calc(var(--nav) + 32px) }
.contact-anchor { position:absolute; top:0; left:0; }
.contact { position:relative; display:grid; grid-template-columns:1fr 1.15fr; gap:7%; margin-top:54px; }
.help .contact h2 { font-size:clamp(39px,4vw,70px); margin-block:14px }
.contact .text-btn { margin-top:18px; width:fit-content }
#message-sent { display:none; scroll-margin-top:calc(var(--nav) + 32px); }
#message-sent:target { display:block; }
#message-sent:target + form { display:none; }
.contact form { display:grid; gap:18px; font-size:15px; min-width:0 }
.contact :is(input:not([hidden]),textarea,select) { display:block; font:inherit; font-size:16px; width:100%; min-width:0; margin-top:6px; border:1px solid #495d79; border-radius:6px; padding:11px 14px; background:#0b1c34; color:white; resize:vertical }
.contact :is(input,textarea,select):focus { outline:2px solid var(--gold); outline-offset:2px }
.contact .buttons { font-size:14px }
/* Align both cards even when only the engineering card has an email below its buttons. */
@media (min-width:761px) {
  .offers { row-gap:0; }
  .offers article { display:grid; grid-row:span 8; grid-template-rows:subgrid; grid-template-columns:minmax(0,1fr); }
}
@media (max-width:760px) {
  .contact .buttons .cta { width:100% }
  .contact { grid-template-columns:minmax(0,1fr); gap:28px; margin-top:32px }
  .offers { grid-template-columns:1fr; }
  .sponsor { flex-direction:column; align-items:start; }
  .offers article { padding:21px; }
  .offers li { font-size:15px; }
}
</style>
