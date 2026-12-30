<script setup>
import { ref, inject } from 'vue'
import SupportOffers from './SupportOffers.vue'
import { referenceHud } from './captures.js'
import { gear } from '../../../Web/apps/northbound/src/expedition.ts'
import Icon from './Icon.vue'
import Gear from './Gear.vue'
import { useDepth } from './motion.js'
import BasecampTour from './BasecampTour.vue'
import CaptureGrid from './CaptureGrid.vue'
import Workflow from './Workflow.vue'
import Platforms from './Platforms.vue'
import AuroraVault from './AuroraVault.vue'
import MaterialLab from './MaterialLab.vue'
import Expedition from './Expedition.vue'
import FrameTrace from './FrameTrace.vue'
import './demos.css'

const open = inject('openMedia')
const selected = ref(0)
const scene = ref(null)
useDepth(scene)
const platforms = [['windows','Windows'],['apple','macOS'],['linux','Linux'],['android','Android'],['apple','iOS'],['web','Web'],['pad','Console']]
</script>

<template>
  <section ref="scene" class="scene">
    <div class="peaks" aria-hidden="true"></div>
    <div class="wrap opening">
      <div class="portrait" aria-hidden="true">
        <picture>
          <source media="(max-width:1000px)" srcset="/northbound/pilot-small.webp">
          <img src="/northbound/pilot.webp" width="1254" height="1254" fetchpriority="high" alt="">
        </picture>
        <i class="glint"></i>
      </div>
      <div class="wind" aria-hidden="true"></div>
      <div class="pitch">
        <div class="eyebrow">
          <Icon name="unreal" :size="42"/>
          <strong>Unreal Engine <span>5</span></strong>
          UI plugin
        </div>
        <h1><em>AI-first</em> <span>Game UI</span></h1>
        <p>Describe a HUD. Your agent writes <strong>HTML &amp; CSS</strong>, connects <a href="#materials">Unreal materials</a> and <a href="#niagara">Niagara</a>, then tests the result in your game.</p>
        <div class="buttons">
          <a class="cta" href="/play/" target="_blank" rel="noopener"><Icon name="pad" /> Play demo</a>
          <button type="button" class="cta ghost" @click="open('basecamp')"><Icon name="play" :size="16" />Watch tour <span>0:22</span></button>
        </div>
        <p class="terms"><a href="/license">Open source under MIT.</a> Free for commercial games.</p>
      </div>
      <div class="belt">
        <div class="item-info">
          <span :key="selected" class="item-name" aria-live="polite">{{ gear[selected].name }}</span>
          <span class="item-weight">{{gear[selected].kg}} KG</span>
        </div>
        <Gear :selected="selected" @select="selected=$event" />
        <button class="launch" @click="open('play',selected)"><Icon name="pad" :size="22"/> Quick climb <Icon name="external" :size="16"/></button>
      </div>
    </div>
  </section>

  <div class="ribbon">
    <div class="wrap supported">
      <span class="engine"><i class="slashes"></i>UE 5.6 – 5.9</span>
      <div class="systems">
        <span v-for="[icon, label] in platforms" :key="label"><Icon :name="icon" :size="20"/>{{label}}</span>
      </div>
      <a href="#platforms">Platforms <Icon name="arrow" :size="17"/></a>
    </div>
  </div>

  <AuroraVault />
  <MaterialLab />
  <Expedition />
  <BasecampTour />

  <section class="wrap block gallery">
    <div class="micro kicker">Showcase</div>
    <div class="block-head"><h2>Captured in <em>Unreal</em></h2>
      <a class="text-btn" href="/showcase#features">All features <Icon name="arrow"/></a>
    </div>
    <CaptureGrid featured />
    <p class="caption"><a href="#expedition">Play Northbound Expedition</a>, <a href="/docs/import-ui">import UMG or Figma</a> or <a href="/docs/agent-qa">generate regression tests from gameplay</a>.</p>
  </section>

  <Workflow />
  <FrameTrace />

  <section class="wrap block runtime" data-enter>
    <div class="runtime-art">
      <button class="print" aria-label="Enlarge reference HUD" @click="open('image',0,[referenceHud])">
        <img :src="referenceHud.src" width="1920" height="1080" :alt="referenceHud.alt" loading="lazy">
        <span><Icon name="expand" :size="18"/></span>
      </button>
      <p class="caption">Northbound / {{ referenceHud.nodes }} live nodes / UE 5.9 Development / 1080p</p>
    </div>
    <div>
      <div class="micro kicker">Performance</div>
      <h2>Off the <em>game thread</em></h2>
      <p class="lede">A dedicated thread handles styles, layout and draw commands. The game sends input and reads a snapshot of interactive regions.</p>
      <div class="stats">
        <div><strong>{{ referenceHud.game }} <small>ms</small></strong><span>Game thread / frame</span></div>
        <div><strong>{{ referenceHud.ui }} <small>ms</small></strong><span>UI update + recording</span></div>
      </div>
      <a class="text-btn" href="/performance">Explore the measurements <Icon name="arrow"/></a>
    </div>
  </section>

  <Platforms />

  <section class="faq" id="why-not-a-browser">
    <div class="wrap block" data-enter>
      <div>
        <div class="micro kicker">Under the hood</div>
        <h2>How it works</h2>
        <a class="text-btn" href="/docs/setup">Read the docs <Icon name="arrow"/></a>
      </div>
      <div class="questions">
        <details open><summary>Does VaCuus embed a browser?</summary>
          <p>VaCuus uses RmlUi for markup and layout, QuickJS for scripting and Unreal’s renderer for drawing. You write HTML-style RML and a CSS dialect called RCSS. Check the <a href="/docs/rcss-matrix">property matrix</a> before adapting existing web code.</p>
        </details>
        <details><summary>How do I connect game data?</summary>
          <p>Bind a data model to reflected Unreal properties. A document can show live values and send events back to gameplay. See <a href="/docs/setup">setup and data binding</a>.</p>
        </details>
        <details><summary>Can I use a controller or a touchscreen?</summary>
          <p>VaCuus routes keyboard, pointer, gamepad and touch input through Slate. <a href="/docs/game-components#dialogue-and-input-prompts">InputPrompt</a> shows the binding you provide for the active device. Use the <a href="/docs/ui-recipes">focus and layout recipes</a> to configure navigation.</p>
        </details>
        <details><summary>Which version should I install?</summary>
          <p>Choose the <a href="https://github.com/ufna/VaCuus/releases/tag/v2.6.0">VaCuus 2.6.0 archive</a> for your Unreal Engine version (5.6–5.9). Try <a href="/docs/scene-integration#open-a-reward-chest">Aurora Vault with Niagara</a> in the UE 5.9 editor. Each archive includes Northbound Expedition, Basecamp, Radio Log and <a href="/docs/material-lab">Material Lab</a>. On UE 5.6–5.8, generate the sample graphs once with the included script. For WebGPU, use the UE 5.9 archive. Download the <a href="/docs/preview#choose-a-desktop-build">standalone preview</a> for Windows x64 or Apple Silicon, or build it on Linux. <a href="/docs/setup">Installation instructions</a>.</p>
        </details>
        <details id="license" open><summary>Can I ship a commercial game for free?</summary>
          <p>Yes. <a href="https://github.com/ufna/VaCuus/releases">Download VaCuus</a> and use it in as many games as you like. Include the MIT and applicable third-party notices when you ship. The <a href="/license">MIT grant also covers earlier GitHub releases</a>.</p>
        </details>
      </div>
    </div>
  </section>

  <SupportOffers />
</template>
