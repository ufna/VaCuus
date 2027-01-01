import run from './reference-hud.json' with { type: 'json' }

function feature(id, name, group, description, alt, guide, command = id) {
  return {
    name, group, description, alt,
    src: `/features/${id}.webp`, thumb: `/features/${id}-thumb.webp`,
    cmd: `vacuus.Feature ${command}`, docs: `/docs/${guide}`
  }
}

export const captures = [
  feature('lab', 'Material Lab', 'Effects',
    'Watch six native UI materials change power and tint at runtime.',
    'A glowing plasma core beside the Power slider, tint palette and six animated material swatches.', 'material-lab'),
  feature('prism', 'Material filters', 'Effects',
    'Compare the same spectral material on a UI group and on the live scene behind a panel.',
    'A filtered battery readout beside a spectral lens over the mountain observatory.', 'native-materials#author-a-filter'),
  feature('camp', 'Character equipment', 'Effects',
    'Turn the animated scout, try three suits and compare warmth, agility and pack capacity before equipping one.',
    'Northbound scout in an orange expedition suit with a live equipment comparison and a route to North Peak.', 'basecamp'),
  feature('expedition', 'Animated 3D party', 'Effects',
    'Choose a leader, equip three scouts and rotate the crew. A single Unreal scene capture draws the party over an animated sky.',
    'Three scouts in different winter outfits stand on the selection platform above the expedition route.', 'expedition'),
  feature('scene', 'Interactive 3D item', 'Effects',
    'Rotate the crystal or pause the turntable. An Unreal scene capture draws the item over a transparent surface.',
    'A live 3D crystal mounted on a turntable inside a VaCuus inspection screen.', 'scene-integration'),
  feature('ops', 'Virtual inventory', 'Interface',
    'Browse 10,000 items, split a stack and move it between pockets by dragging or using a controller.',
    'Summit Ops inventory in Unreal with 24 different gear icons and a stack of batteries split between two pockets.', 'advanced-game-ui#inventory-transfers'),
  feature('trail', 'Trail console', 'Interface',
    'Watch altitude, power and terrain change as you climb. Switch to the crew, radio or player settings on the same screen.',
    'Northbound Trail Console in Unreal with a mountain waypoint, live gauges, terrain radar and an altitude profile.', 'game-components#trail-console'),
  feature('radio', 'Dialogue and prompts', 'Interface',
    'Skip a transmission or turn on instant text. Switch from keyboard to gamepad mid-line to change the prompt.',
    'Northbound Radio Log with Mira at base camp, an Enter key prompt and an instant text option.', 'game-components#dialogue-and-input-prompts'),
  feature('hud', 'Live data binding', 'Interface',
    'A C++ model updates the speedometer, boost gauge and distance to the checkpoint.',
    'Neon Bay race HUD with a segmented gauge and a checkpoint 120 metres ahead.', 'setup'),
  feature('input', 'Input and focus', 'Interface',
    'Tab moves the highlight. Enter or a click selects a relic and updates the item preview.',
    'The Frost Shard has focus in a three-item inventory beside a large crystal.', 'ui-recipes#move-the-keyboard-or-gamepad-highlight-from-javascript'),
  feature('world', 'World-space UI', 'Interface',
    'A departure board sits on a tilted surface in the scene. The station name stays on screen.',
    'A floating departures panel for Europa faces the camera at an angle.', 'world-tonemap'),
  feature('relay', 'Gear Relay', 'Interface',
    'Split the display into three layers. Equip a module to fire a Niagara burst from its button.',
    'A blue crystal floats in front of two separated rings beside a tilted equipment panel in a fjord.', 'advanced-game-ui#gear-relay', 'relay world'),
  feature('glass', 'Backdrop blur', 'Effects',
    'The player blurs the mountain behind its rounded edges while the record and waveform animate.',
    'A frosted radio panel over a moonlit mountain range.', 'layers'),
  feature('materials', 'Nine-slice materials', 'Effects',
    'One Unreal material keeps its corners intact as the power bar changes width and the frames change shape.',
    'A reactor control display with a gradient power bar and matching frames around the core and its readings.', 'ui-recipes#keep-a-material-s-corners-at-the-same-size'),
  feature('vectors', 'SVG and Lottie', 'Effects',
    'A looping Lottie animation spins rays behind a winged SVG badge.',
    'A gold star with wings and a ring of animated sparks marks a division promotion.', 'vector-assets')
]

// Each window is five seconds. PerfLog reports to the nearest microsecond.
// Sum the stage means per window before rounding the average for display.
function ms(...keys) {
  const sums = run.windows.map(row => keys.reduce((total, key) => total + Math.round(row[key] * 1000), 0))
  const microseconds = Math.round(sums.reduce((total, value) => total + value, 0) / sums.length)
  return (microseconds / 1000).toFixed(3)
}

export const referenceHud = {
  game: ms('GameTick', 'SlateTick', 'OnPaint', 'ModelSample', 'Input'),
  ui: ms('Update', 'Record'),
  nodes: run.nodes.toLocaleString('en-US'),
  draws: Math.round(run.windows.reduce((sum, row) => sum + row.draws, 0) / run.windows.length).toLocaleString('en-US'),
  name: 'Northbound / Reference HUD', src: '/shots/refhud.png?v=northbound',
  alt: 'Northbound with two live team scoreboards, gear cooldowns, an event feed and radar against a snowy ridge'
}
