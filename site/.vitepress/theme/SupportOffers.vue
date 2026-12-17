<script setup>
import Icon from './Icon.vue'
import { services, requestLink, CONTACT_EMAIL } from './commerce.js'
defineProps({ dedicated: Boolean })
const sponsorLink = requestLink('Sponsored development', 'Which feature would you like to fund?')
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
        <a class="cta" :class="{ ghost: offer.from }" :href="requestLink(offer.title, offer.prompt)">
          {{ offer.action }} <Icon name="arrow" :size="19"/>
        </a>
      </article>
    </div>
    <div class="sponsor">
      <div>
        <strong>Sponsor a feature</strong>
        <p>Fund a capability your team needs and bring it to the community under MIT.</p>
      </div>
      <a class="text-btn" :href="sponsorLink">Propose a feature <Icon name="arrow"/></a>
    </div>
    <p class="caption">Requests open your email app. You can also write to <a :href="'mailto:'+CONTACT_EMAIL">{{ CONTACT_EMAIL }}</a>.
      We confirm scope and dates before payment.
      <a :href="dedicated ? '/terms' : '/support'">{{ dedicated ? 'Service terms' : 'How it works' }}</a>
    </p>
    <div v-if="dedicated" class="questions">
      <details open>
        <summary>What should I send?</summary>
        <p>Describe the result you need, your Unreal version, target devices and time zone. For a consultation, suggest two possible times. Wait for us to agree on access before sending private files.</p>
      </details>
      <details>
        <summary>Can I get help for free?</summary>
        <p>Yes. Start with the <a href="/docs/setup">setup guide</a> or open a <a href="https://github.com/ufna/VaCuus/issues">public issue</a> with steps to reproduce the problem. Include your plugin and engine versions.</p>
      </details>
      <details>
        <summary>How do I arrange a studio invoice?</summary>
        <p>Mention the contracting entity and any procurement requirements in your request. For Russian companies and individual entrepreneurs, contact <a href="https://optcode.team/vacuus/" lang="ru">ОПТКОД</a> for a quote in rubles.</p>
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
@media (max-width:760px) {
  .offers { grid-template-columns:1fr; }
  .sponsor { flex-direction:column; align-items:start; }
  .offers article { padding:21px; }
  .offers li { font-size:15px; }
}
</style>
