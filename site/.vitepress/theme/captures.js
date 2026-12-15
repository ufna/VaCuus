function feature(id, name, group, description, alt, guide) {
  return {
    name, group, description, alt,
    src: `/features/${id}.webp`, thumb: `/features/${id}-thumb.webp`,
    cmd: `vacuus.Feature ${id}`, docs: `/docs/${guide}`
  }
}

export const captures = [
  feature('hud', 'Live data binding', 'Interface',
    'A C++ model updates the speedometer, boost gauge and distance to the checkpoint.',
    'Neon Bay race HUD with a segmented gauge and a checkpoint 120 metres ahead.', 'setup'),
  feature('input', 'Input and focus', 'Interface',
    'Tab moves the highlight. Enter or a click selects a relic and updates the item preview.',
    'The Frost Shard has focus in a three-item inventory beside a large crystal.', 'ui-recipes#move-the-keyboard-or-gamepad-highlight-from-javascript'),
  feature('world', 'World-space UI', 'Interface',
    'A departure board sits on a tilted surface in the scene. The station name stays on screen.',
    'A floating departures panel for Europa faces the camera at an angle.', 'world-tonemap'),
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

export const referenceHud = {
  name: 'Reference HUD', src: '/shots/refhud.png',
  alt: 'VaCuus reference HUD with live scoreboards in a desert'
}
