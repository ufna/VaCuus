<script setup>
import Icon from './Icon.vue'

const groups = [
  { title: 'Desktop', devices: [['windows','Windows'], ['apple','macOS'], ['linux','Linux']] },
  { title: 'Mobile', devices: [['android','Android'], ['apple','iOS']] },
  { title: 'Web', devices: [['web','Wasm / WebGPU']] },
  { title: 'Console', devices: [['playstation','PlayStation'], ['xbox','Xbox'], ['nintendoswitch','Nintendo Switch']] }
]
const features = [
  'RML & RCSS', 'Blueprint & C++ bindings', 'JavaScript & Preact',
  'HUD & UMG widgets', '3D previews', 'SVG & Lottie'
]
</script>

<template>
  <section class="wrap block coverage" id="platforms" aria-labelledby="platforms-title">
    <div class="micro kicker">Build targets</div>
    <div class="block-head">
      <h2 id="platforms-title">Supported <em>platforms</em></h2>
      <a class="text-btn" href="/docs/setup">Install guide <Icon name="arrow"/></a>
    </div>
    <table aria-labelledby="platforms-title" aria-describedby="platform-notes">
      <thead>
        <tr>
          <th scope="col">Feature</th>
          <th v-for="group in groups" :key="group.title" scope="col">
            {{ group.title }}
            <span class="devices">
              <span v-for="[icon, label] in group.devices" :key="label"><Icon :name="icon" :size="16"/>{{ label }}</span>
            </span>
          </th>
        </tr>
      </thead>
      <tbody>
        <tr v-for="feature in features" :key="feature">
          <th scope="row">{{ feature }}</th>
          <td v-for="group in groups" :key="group.title">
            <span role="img" :aria-label="group.title === 'Console' ? 'Supported on request' : 'Supported'"><Icon name="check"/></span>
          </td>
        </tr>
      </tbody>
    </table>
    <p id="platform-notes" class="caption">
      <span class="compact-only">Desktop covers Windows, macOS and Linux. Mobile covers Android and iOS. </span>
      <a href="/docs/setup#webgpu-on-ue-5-9">WebGPU</a> requires the current plugin source and UE 5.9 with Wasm.
      PlayStation, Xbox and Nintendo Switch support is <a href="mailto:ufna@ufna.dev">available on request</a>.
    </p>
  </section>
</template>

<style scoped>
.coverage { scroll-margin-top: var(--nav); }
table { width:100%; border-collapse:collapse; color:var(--copy); }
th, td { padding:14px 12px; text-align:center; border-block-end:1px solid var(--line); }
thead th:first-child { vertical-align:middle; }
thead th { background:var(--deck); color:var(--white); vertical-align:top; padding-block:22px; }
th:first-child { text-align:left; padding-left:20px; }
tbody th { font-weight:500; }
tbody tr:hover { background:#ffffff06; }
td span { display:inline-flex; vertical-align:middle; color:var(--gold); }
.devices, .devices span { display:flex; flex-wrap:wrap; align-items:center; justify-content:center; gap:6px; }
.devices { gap:8px 16px; margin-top:10px; font-size:14px; font-weight:500; color:var(--copy); }
.compact-only { display:none; }
@media (max-width:1120px) {
  .devices { flex-direction:column; }
}
@media (max-width:760px) {
  .devices { display:none; }
  .compact-only { display:inline; }
  th, td, th:first-child { padding:12px 3px; }
  table { font-size:clamp(11px,3vw,14px); }
  tbody th { font-size:clamp(12px,3.4vw,15px); }
}
</style>
