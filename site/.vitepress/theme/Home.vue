<script setup>
import { ref, inject } from 'vue'
import { PRICE } from './commerce.js'
import { referenceHud } from './captures.js'
import { gear } from '../../../Web/apps/northbound/src/expedition.ts'
import Icon from './Icon.vue'
import Gear from './Gear.vue'
import { useDepth, useInlineTour } from './motion.js'
import CaptureGrid from './CaptureGrid.vue'
import Workflow from './Workflow.vue'
import FrameTrace from './FrameTrace.vue'
import './demos.css'

const open = inject('openMedia')
const selected = ref(0)
const scene = ref(null)
const tour = ref(null)
useDepth(scene)
useInlineTour(tour)
const platforms = [['windows','Windows'],['apple','macOS'],['linux','Linux'],['android','Android'],['ios','iOS']]
</script>

<template>
  <section ref="scene" class="scene">
    <div class="peaks" aria-hidden="true"></div>
    <div class="wrap opening">
      <div class="wind" aria-hidden="true"></div>
      <div class="pitch">
        <div class="eyebrow">
          <Icon name="unreal" :size="42"/>
          <strong>Unreal Engine <span>5</span></strong>
          UI plugin
        </div>
        <h1><em>AI-first</em> <span>Game UI</span></h1>
        <p>Describe a HUD or menu. Your agent writes the <strong>HTML &amp; CSS</strong>, previews the result and <a href="/docs/agent-tools#replay-in-unreal">tests it in Unreal</a>.</p>
        <div class="buttons">
          <a class="cta" href="#license">Get started <Icon name="arrow"/></a>
          <button type="button" class="cta ghost" @click="open('basecamp')"><Icon name="play" :size="16" />Watch tour <span>0:22</span></button>
        </div>
        <p class="terms">Free for noncommercial use. <a href="/license">{{PRICE}} per commercial project.</a></p>
      </div>
      <div class="field-demo">
        <button class="tour" type="button" aria-label="Watch Basecamp tour in a larger player, 22 seconds" @click="open('basecamp')">
          <span class="tour-heading">
            <i class="slashes"></i> Basecamp tour
            <span class="micro">60 FPS</span><Icon name="expand" :size="18"/>
          </span>
          <span class="tour-screen">
            <video ref="tour" muted loop playsinline preload="none" poster="/northbound/basecamp-cover.webp"
              width="960" height="540" aria-hidden="true"></video>
          </span>
        </button>
        <div class="belt">
          <Gear :selected="selected" @select="selected=$event" />
          <div class="item-info">
            <span :key="selected" class="item-name" aria-live="polite">{{ gear[selected].name }} <span class="item-weight">{{gear[selected].kg}} KG</span></span>
            <button type="button" class="launch" @click="open('play',selected)"><Icon name="pad" :size="21"/> Play Northbound <Icon name="external" :size="15"/></button>
          </div>
        </div>
      </div>
    </div>
  </section>

  <div class="ribbon">
    <div class="wrap supported">
      <span class="engine"><i class="slashes"></i>UE 5.6 – 5.9</span>
      <div class="systems">
        <span v-for="[icon, label] in platforms" :key="label"><Icon :name="icon" :size="20"/>{{label}}</span>
      </div>
      <a href="/docs/setup">Install guide <Icon name="arrow" :size="17"/></a>
    </div>
  </div>

  <section class="wrap block gallery">
    <div class="micro kicker">Showcase</div>
    <div class="block-head"><h2>Captured in <em>Unreal</em></h2>
      <a class="text-btn" href="/showcase#features">All features <Icon name="arrow"/></a>
    </div>
    <CaptureGrid featured />
    <p class="caption">On master after 2.0.0 / <a href="/docs/basecamp">Run the Basecamp tour</a> in Preview or try the scout in Unreal.</p>
    <p class="caption">VaCuus 2.0 / <a href="/docs/scene-integration">Rotate a live 3D model</a>, <a href="/docs/advanced-game-ui">browse 10,000 inventory items</a> or <a href="/docs/agent-tools">connect an agent to a running game</a>.</p>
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
          <p>Choose the <a href="https://github.com/ufna/VaCuus/releases/tag/v2.0.0">VaCuus 2.0.0 archive</a> for your Unreal Engine version (5.6–5.9). Each archive includes Northbound and Radio Log. Download the <a href="/docs/preview#choose-a-desktop-build">standalone preview</a> for Windows x64 or Apple Silicon, or build it on Linux. <a href="/docs/setup">Installation instructions</a>.</p>
        </details>
      </div>
    </div>
  </section>

  <section class="wrap block licenses" data-enter id="license">
    <div class="micro kicker">Licensing</div>
    <div class="block-head"><h2>Start <em>for free</em></h2>
      <a class="text-btn" href="/license">Full license terms <Icon name="arrow"/></a>
    </div>
    <LicenseBox/>
    <p class="caption">Source available under BUSL 1.1. Each version converts to MIT four years after release. <a href="/terms">Terms of sale</a></p>
  </section>
</template>
