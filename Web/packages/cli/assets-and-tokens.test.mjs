// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { strict as assert } from 'node:assert';
import { spawnSync } from 'node:child_process';
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { test } from 'node:test';
import { inflateSync } from 'node:zlib';
import { transformSync } from 'esbuild';

const cli = join(import.meta.dirname, 'bin/vacuus.mjs');
const fixtures = join(import.meta.dirname, 'fixtures/assets');
const preview = process.env.VACUUS_PREVIEW_CLI ?? resolve(import.meta.dirname, '../../../Intermediate/Preview',
	process.platform === 'win32' ? 'vacuus.exe' : 'vacuus');
const needsPreview = { skip: !process.env.VACUUS_PREVIEW_CLI && !existsSync(preview) && 'Standalone Preview required' };
// A 3x2 PNG with six different texels. Keep the fixture independent of Git LFS.
const signal = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAMAAAACCAYAAACddGYaAAAAG0lEQVR4nGP4z8DwHwwZ/gNJIGAAspTO3H0HAKYNDa/5qwGGAAAAAElFTkSuQmCC', 'base64');

function workspace(t) {
	const root = mkdtempSync(join(tmpdir(), 'vacuus-assets-'));
	t.after(() => rmSync(root, { recursive: true, force: true }));
	const file = path => join(root, path);
	const read = name => readFileSync(file(name), 'utf8');
	const write = (name, data) => {
		mkdirSync(join(file(name), '..'), { recursive: true });
		writeFileSync(file(name), data);
	};
	function run(args, expected = 0) {
		const r = spawnSync(process.execPath, [cli, ...args, '--json'], { cwd: root, encoding: 'utf8', timeout: 30000 });
		assert.equal(r.status, expected, `${args.join(' ')}\n${r.error ?? ''}${r.stderr}${r.stdout}`);
		const report = JSON.parse(r.stdout);
		assert.equal(report.ok, expected === 0);
		assert.equal(report.command, args[0]);
		return report;
	}
	function capture(doc, name, extra = [], size = '80x48') {
		const r = spawnSync(preview, ['preview', file(doc), '--strict', '--out', file(name + '.png'), '--size', size, ...extra],
			{ cwd: root, encoding: 'utf8', timeout: 30000 });
		assert.equal(r.status, 0, `${r.error ?? ''}${r.stderr}${r.stdout}`);
		return JSON.parse(read(name + '.json'));
	}
	return { file, read, write, run, capture };
}

test('tokens generate sorted, typed palettes with full inheritance and check both outputs without writing', async t => {
	const { read, write, file, run } = workspace(t);
	const theme = JSON.parse(readFileSync(join(fixtures, 'theme.json')));
	theme.fonts.title = { family: 'HudFace', src: 'fonts/Title.otf' };
	const args = ['tokens', 'theme.json', '--out', 'DevUI', '--ts', 'src/theme.ts'];
	write('theme.json', JSON.stringify(theme));
	const missing = run([...args, '--check'], 1);
	assert.equal(missing.checks.length, 2);
	assert.ok(!existsSync(file('src')));
	run(args);
	const css = read('DevUI/tokens.rcss');
	assert.match(css, /@font-face \{ font-family: HudFace; src: fonts\/Title.otf; \}/);
	const ts = read('src/theme.ts');
	assert.match(ts, /export type ColorToken = "accent" \| "panel" \| "text";/);
	assert.match(ts, /export type MetricToken = "gap" \| "radius";/);
	assert.match(ts, /export type FontToken = "body" \| "title";/);
	const { code } = transformSync(ts, { loader: 'ts', format: 'esm' });
	const { tokens, themes, themeClasses } = await import('data:text/javascript,' + encodeURIComponent(code));
	assert.deepEqual(tokens, { ...theme.colors, ...theme.metrics, title: 'HudFace', body: 'LatoLatin' });
	assert.deepEqual(themes.night, { ...tokens, panel: '#0c1123', gap: '12dp' });
	assert.equal(themeClasses.contrast, 'vc-theme-contrast');
	assert.equal(themes.contrast.gap, '8dp');
	const reverse = obj => Object.fromEntries(Object.entries(obj).reverse());
	theme.colors = reverse(theme.colors);
	theme.variants = reverse(theme.variants);
	write('theme.json', JSON.stringify(reverse(theme)));
	run([...args, '--check']);
	write('DevUI/tokens.rcss', 'drift');
	write('src/theme.ts', 'stale');
	assert.equal(run([...args, '--check'], 1).checks.filter(c => c.code === 'tokens.stale').length, 2);
	assert.equal(read('DevUI/tokens.rcss'), 'drift');
	assert.equal(read('src/theme.ts'), 'stale');
	run(args);
	assert.equal(read('DevUI/tokens.rcss'), css);
	assert.equal(read('src/theme.ts'), ts);
});

test('bad names, types, cross-group overrides and unsafe values leave the last good tokens untouched', t => {
	const { run, read, write } = workspace(t);
	write('gen/tokens.rcss', 'safe');
	const base = { colors: { accent: '#fff' } };
	for (const change of [
		{ colors: { accent: '#abcd5' } }, { colors: { accent: 123 } }, { fonts: [] },
		{ metrics: { gap: '2' } }, { metrics: { gap: '5pt; width:10px' } }, { fonts: { face: 'a; } body {' } },
		{ fonts: { face: { family: 'Face', src: '../face.ttf' } } }, { metrics: { accent: '2dp' } },
		{ variants: { bad: { colors: { other: '#def' } } } }, { variants: { bad: { metrics: { accent: '8px' } } } },
		{ variants: { bad: { colors: { accent: false } } } }, { variants: { 'evil {}': {} } },
		{ variants: { default: {} } }, { typo: {} },
	]) {
		write('bad.json', JSON.stringify({ ...base, ...change }));
		assert.equal(run(['tokens', 'bad.json', '--out', 'gen'], 1).checks[0].code, 'tokens.invalid');
		assert.equal(read('gen/tokens.rcss'), 'safe');
	}
});

test('SVG optimization preserves text, paint references, CSS and licenses and rejects external resources', t => {
	const { write, read, run, file } = workspace(t);
	const source = `<?xml version="1.0"?>
<svg width = "12" height="10"><!-- discard --><!-- Copyright example -->
<defs><linearGradient id="a"><stop stop-color="#fff"/></linearGradient></defs>
<style><![CDATA[.a { fill: url(#a) }]]></style><text class="a"> a  b </text></svg>`;
	write('src/sub/mark.svg', source);
	const args = ['assets', 'optimize', 'src', '--out', 'dest'];
	const { images } = run(args);
	assert.ok(images[0].before > images[0].after);
	assert.equal(read('src/sub/mark.svg'), source);
	assert.equal(read('dest/sub/mark.svg'), source.slice(source.indexOf('<svg')).replace('width = ', 'width=')
		.replace('<!-- discard -->', '').replaceAll('\n', ''));
	run([...args, '--check']);
	write('dest/sub/mark.svg', 'stale');
	run([...args, '--check'], 1);
	for (const bad of ['<svg><script/></svg>', '<svg onload="bad"/>', '<!DOCTYPE svg><svg/>', '<svg><g></svg>',
		'<svg><use href="remote.svg#icon"/></svg>', '<svg><rect fill="url(remote)"/></svg>',
		'<svg><path id="a"/><path id="a"/></svg>', '<svg><rect fill="url(#missing)"/></svg>']) {
		write('src/bad.svg', bad);
		const failure = run(args, 1);
		assert.equal(failure.checks[0].code, 'svg.invalid');
		assert.equal(read('dest/sub/mark.svg'), 'stale');
		assert.ok(!existsSync(file('dest/bad.svg')));
	}
});

test('pack rejects ambiguous names, broken inputs and overflow before publishing', t => {
	const { write, run, file } = workspace(t);
	write('art/Signal.png', signal);
	write('art/signal.svg', '<svg width="3" height="2"/>');
	write('art/corrupt.png', signal.subarray(0, -4));
	write('art/huge.svg', '<svg width="5000" height="8"/>');
	const args = ['assets', 'pack', 'art', '--out', 'gen'];
	assert.equal(run(args, 1).checks.filter(c => c.code === 'atlas.input').length, 3);
	run([...args, '--padding', '0'], 2);
	run([...args, '--name', '../escape'], 2);
	write('more/a.png', signal);
	write('more/b.png', signal);
	assert.match(run(['assets', 'pack', 'more', '--out', 'gen', '--max-size', '8'], 1).checks[0].message, /Cannot fit/);
	assert.ok(!existsSync(file('gen')));
});

test('audit follows document, stylesheet, font, vector and animation path rules and flags cook failures', t => {
	const { write, run } = workspace(t);
	write('DevUI/HUD/main.rml', `<rml><head><link type="text/rcss" href="skin/style.rcss"/>
		<script src="logic.js"/><!-- <script src="dead.js"/> --><script>const text = '<img src="dead2.png"/>'</script>
	</head><body><img sprite="lamp"/><lottie src="fx/sparks.json"/>
	<svg src="/common/badge.svg"/><img src="unreal://live"/><img src="{{path}}"/>
	<img src="mask://HUD/skin/mask.png"/></body></rml>`);
	write('DevUI/HUD/logic.js', 'void 0');
	write('DevUI/HUD/skin/style.rcss', `@font-face { font-family: Game; src: fonts/LatoLatin-Regular.ttf; }
		@spritesheet a { src: icons.png; lamp: 0px 0px 3px 2px; }
		/* .unused { decorator: image(bad.png); } */ .ok { decorator: svg("arrow.svg"); }
		.tiles { decorator: tiled-horizontal(lamp, icons.png, auto); }`);
	write('DevUI/HUD/skin/icons.png', signal);
	write('DevUI/HUD/skin/mask.png', signal);
	write('DevUI/HUD/arrow.svg', '<svg width="4" height="4"/>');
	write('DevUI/HUD/fx/sparks.json', JSON.stringify({ assets: [{ u: 'img/', p: 'light.png' }] }));
	write('DevUI/HUD/fx/img/light.png', signal);
	write('DevUI/common/badge.svg', '<svg><image xlink:href="../HUD/skin/icons.png"/></svg>');
	const args = ['assets', 'audit', 'DevUI/HUD/main.rml'];
	const good = run(args);
	assert.deepEqual(good.documents, ['HUD/main.rml']);
	assert.ok(good.bundle.files > 7 && good.bundle.bytes > 0);
	assert.ok(good.dependencies.some(e => e.target === 'HUD/arrow.svg'));
	assert.ok(good.dependencies.some(e => e.path.startsWith('mask://') && e.target === 'HUD/skin/mask.png'));
	assert.equal(good.dependencies.filter(e => e.runtime).length, 2);
	run(['assets', 'audit', 'DevUI']);
	write('DevUI/HUD/fx/sparks.json', JSON.stringify({ assets: [{ p: '../skin/icons.png' }] }));
	write('DevUI/HUD/skin/style.rcss', `@spritesheet a { src: icons.png; missing: 1px 0px 3px 2px; }
		@font-face { font-family: Bad; src: fonts/missing.ttf; }
		.a { decorator: image("../TeStS/hidden.png"); }
		.b { decorator: image(icons.webp); } .c { decorator: image(ICONs.png); }
		.tiles { decorator: tiled-horizontal(missing, unshipped.png, auto); }`);
	write('DevUI/HUD/TeStS/hidden.png', signal);
	write('DevUI/HUD/skin/icons.webp', signal);
	write('DevUI/common/badge.svg', '<svg><image href="../../outside.png"/></svg>');
	const bad = run(args, 1);
	for (const code of ['bundle.tests', 'bundle.extension', 'asset.case', 'asset.missing', 'sprite.bounds', 'sprite.missing']) {
		assert.ok(bad.checks.some(c => c.code === code), JSON.stringify(bad));
	}
	assert.equal(bad.checks.filter(c => c.code === 'asset.path').length, 2);
	assert.ok(bad.checks.some(c => c.code === 'asset.missing' && c.message.includes('unshipped.png')));
});

test('audit resolves mask:// from DevUI and only for images', t => {
	const { run, write } = workspace(t);
	write('DevUI/HUD/icon.png', signal);
	write('DevUI/HUD/badge.svg', '<svg width="4" height="4"/>');
	const check = src => {
		write('DevUI/HUD/main.rml', `<rml><head/><body>${src}</body></rml>`);
		return run(['assets', 'audit', 'DevUI/HUD/main.rml'], 1).checks[0].code;
	};
	assert.equal(check('<img src="mask://icon.png"/>'), 'asset.missing');
	assert.equal(check('<img src="mask://../icon.png"/>'), 'asset.path');
	assert.equal(check('<img src="mask:///HUD/icon.png"/>'), 'asset.path');
	assert.equal(check('<img src="mask://HUD/../HUD/icon.png"/>'), 'asset.path');
	assert.equal(check('<img src="mask://C:/HUD/icon.png"/>'), 'asset.path');
	assert.equal(check('<svg src="mask://HUD/badge.svg"/>'), 'asset.path');
	write('DevUI/HUD/badge.svg', '<svg width="4" height="4"><image href="mask://HUD/icon.png"/></svg>');
	assert.equal(check('<svg src="badge.svg"/>'), 'asset.path');
});

test('mask:// renders the alpha of a DevUI image alongside the original color texture', needsPreview, t => {
	const { capture, file, run, write } = workspace(t);
	// The same six alpha values, once on different colors and once on white.
	write('DevUI/art/color.png', Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAMAAAACCAYAAACddGYaAAAAHklEQVR4nGP4z8DwHwgVQBSDBAuDAw+DxAI2wRMPAV5gBv3ydkaJAAAAAElFTkSuQmCC', 'base64'));
	write('DevUI/art/white.png', Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAMAAAACCAYAAACddGYaAAAAGElEQVR4nGP4DwEKQMzAACQcgHgBED8EABChFM98mInDAAAAAElFTkSuQmCC', 'base64'));
	const doc = src => `<rml><head><title>Coverage</title><style>
		@spritesheet atlas { src: ${src}; icon: 0px 0px 3px 2px; }
		img, div { position: absolute; width: 30px; height: 20px; image-color: #68dcffaa; }
		div { left: 40px; top: 24px; decorator: image(${src}); }
	</style></head><body style="margin:0; background-color:#0c1123;">
	<img src="${src}"/><img src="/art/color.png" style="left:40px;"/>
	<img sprite="icon" style="top:24px;"/><div/></body></rml>`;
	write('DevUI/HUD/reference.rml', doc('/art/white.png'));
	write('DevUI/HUD/panel.rml', doc('mask://art/color.png'));
	run(['assets', 'audit', 'DevUI']);
	capture('DevUI/HUD/reference.rml', 'white');
	const frame = capture('DevUI/HUD/panel.rml', 'mask', ['--baseline', file('white.png'), '--max-changed', '0']);
	assert.ok(frame.dependencies.some(path => path.endsWith('color.png')));
	assert.ok(!frame.dependencies.some(path => path.endsWith('white.png')));
});

test('audit detects case-folded bundle collisions, plugin shadowing and the demo exclusion switch', t => {
	const { run, write } = workspace(t);
	write('DevUI/main.rml', '<rml><head/><body><img src="Features/station.png"/></body></rml>');
	const args = ['assets', 'audit', 'DevUI'];
	assert.equal(run(args, 1).checks[0].code, 'bundle.demo');
	run([...args, '--pack-plugin-demos']);
	write('DevUI/Features/station.png', signal);
	assert.equal(run(args, 1).checks[0].code, 'bundle.mismatch');
	write('Other/main.rml', '<rml><head/><body/></rml>');
	write('Other/features/Station.png', signal);
	const bad = run([...args, '--plugin', 'Other'], 1);
	assert.equal(bad.checks.filter(c => c.code === 'bundle.shadowed').length, 2);
});

test('Preview compares optimized SVGs with the original artwork pixel for pixel', needsPreview, t => {
	const { write, file, run, capture } = workspace(t);
	const names = ['confetti.svg', 'crest.svg', 'orbit.svg', 'record.svg'];
	for (const name of names) {
		write('original/' + name, readFileSync(resolve(import.meta.dirname, '../../../Content/DevUI/Features', name)));
	}
	run(['assets', 'optimize', 'original', '--out', 'optimized']);
	for (const dir of ['original', 'optimized']) {
		const images = names.map((name, i) => `<svg src="${dir}/${name}" style="position:absolute; left:${i * 240}px; width:240px; height:240px;"/>`);
		write('comparison.rml', `<rml><head><title>Art</title></head><body>${images.join('')}</body></rml>`);
		const extra = dir === 'original' ? [] : ['--baseline', file('original.png'), '--max-changed', '0'];
		capture('comparison.rml', dir, extra, '960x240');
	}
});

test('mixed atlas and nested theme variants match direct Preview rendering, including scaled edges', needsPreview, t => {
	const { write, read, file, run, capture } = workspace(t);
	cpSync(join(fixtures, 'art'), file('art'), { recursive: true });
	write('art/signal.png', signal);
	write('DevUI/panel.rml', readFileSync(join(fixtures, 'panel.rml')));
	const theme = JSON.parse(readFileSync(join(fixtures, 'theme.json')));
	theme.fonts.body = { family: 'PanelFace', src: 'fonts/LatoLatin-Regular.ttf' };
	write('theme.json', JSON.stringify(theme));
	run(['tokens', 'theme.json', '--out', 'DevUI/gen']);
	const args = ['assets', 'pack', 'art', '--out', 'DevUI/gen'];
	const { atlas } = run(args);
	assert.deepEqual(run([...args, '--check']).atlas, atlas);
	assert.deepEqual(JSON.parse(read('DevUI/gen/atlas.json')), atlas);
	assert.equal(atlas.sprites.length, 3);
	assert.equal(atlas.padding, 2);
	run(['assets', 'audit', 'DevUI']);

	// Verify every gutter texel independently, including the second ring and all corners.
	const png = readFileSync(file('DevUI/gen/atlas.png'));
	const rows = inflateSync(png.subarray(41, 41 + png.readUInt32BE(33)));
	const pixel = (x, y) => rows.readUInt32BE(y * (4 * atlas.width + 1) + 1 + x * 4);
	const occupied = new Set();
	for (const { x, y, width, height } of atlas.sprites) {
		for (let dx = -2; dx < width + 2; ++dx) {
			for (let dy = -2; dy < height + 2; ++dy) {
				const dst = (y + dy) * atlas.width + x + dx;
				assert.ok(!occupied.has(dst), 'padded rectangles overlap');
				occupied.add(dst);
				assert.equal(pixel(x + dx, y + dy), pixel(x + Math.max(0, Math.min(dx, width - 1)), y + Math.max(0, Math.min(dy, height - 1))));
			}
		}
	}

	// GL_REPEAT wraps opposite edges of a magnified loose PNG (RmlUi_Renderer_GL3.cpp:783-784).
	// The independent reference has the six original texels surrounded by a hand-padded 1px ring.
	write('reference.png', Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAUAAAAECAYAAABGM/VAAAAAIklEQVR4nGP4z8DwH4TBEMJEsFAFoYAByFM6c/cdCGMVBABRdjC/fkxiFwAAAABJRU5ErkJggg==', 'base64'));
	write('loose.rml', `<rml><head><title>Loose</title></head>
	<body style="margin:0; width:100%; height:100%; background-color:#0c1123; font-family:LatoLatin;">
	<svg src="art/nav/up.svg" style="position:absolute; left:12px; top:2px; width:8px; height:6px;"/>
	<svg src="art/stop.svg" style="position:absolute; left:24px; top:2px; width:16px; height:16px;"/>
	<img src="reference.png" rect="1 1 3 2" style="position:absolute; left:44px; top:2px; width:15px; height:10px;"/>
	<div style="position:absolute; left:2px; top:22px; color:#ff0; font-size:15px;">Route</div>
	</body></rml>`);
	capture('loose.rml', 'baseline');
	const frame = capture('DevUI/panel.rml', 'actual', ['--expect', 'stop', '--expect', 'direction', '--expect', 'signal',
		'--baseline', file('baseline.png'), '--max-changed', '0']);
	assert.equal(frame.elements.find(e => e.id === 'direction').x, 12);
	assert.ok(frame.dependencies.some(path => path.endsWith('atlas.png')));
	write('DevUI/gen/atlas.png', signal);
	assert.equal(run([...args, '--check'], 1).checks[0].code, 'assets.stale');
	assert.deepEqual(readFileSync(file('DevUI/gen/atlas.png')), signal);
});
