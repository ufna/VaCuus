// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import test from 'node:test';
import assert from 'node:assert/strict';
import { mkdtempSync, writeFileSync, readFileSync, rmSync, existsSync } from 'node:fs';
import { join } from 'node:path';
import { tmpdir } from 'node:os';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';
const preview = process.env.VACUUS_PREVIEW_CLI ?? fileURLToPath(new URL('../../../Intermediate/Preview/' +
	(process.platform === 'win32' ? 'vacuus.exe' : 'vacuus'), import.meta.url));
const cli = fileURLToPath(new URL('./bin/vacuus.mjs', import.meta.url));

function fixture(t) {
	const root = mkdtempSync(join(tmpdir(), 'vacuus-import-'));
	t.after(() => rmSync(root, { recursive: true, force: true }));
	const read = name => readFileSync(join(root, 'export', name), 'utf8');
	const write = (name, data) => writeFileSync(join(root, name), JSON.stringify(data));
	const run = (status, ...args) => {
		const p = spawnSync(process.execPath, [cli, ...args, '--out', 'export', '--json'], { cwd: root, encoding: 'utf8' });
		assert.equal(p.status, status, p.stdout + p.stderr);
		return JSON.parse(p.stdout);
	};
	return { read, write, run, root };
}

test('UMG import preserves anchored children, escapes text and reports dynamic work', t => {
	const { read, write, run } = fixture(t);
	write('hud.json', { format: 'vacuus-umg-1', bindings: ['Coins.Text'], animations: 1,
		root: { name: 'Root', type: 'CanvasPanel', children: [
			{ type: 'Button', name: 'Buy', enabled: false, canvas: {
				offsets: [20, 120, 40, 4], minX: .5, maxX: .5, minY: 0, maxY: 0, alignX: .5, alignY: 0, z: 2,
			}, children: [{ type: 'TextBlock', text: 'a & <script>bad</script>', name: 'Buy', color: '#FF0000FF' }] },
			{ type: 'Image', asset: '/Game/UI/T_Star', name: 'Star' }, { type: 'Unknown', name: 'Special' },
		] } });
	const result = run(0, 'import-ui', 'umg', 'hud.json');
	assert.deepEqual(new Set(result.checks.filter(c => c.level === 'warning').map(c => c.code)),
		new Set(['umg.binding', 'umg.animation', 'image.asset', 'node.unsupported']));
	assert.match(read('screen.rml'), /<button id="buy" disabled/);
	assert.match(read('screen.rml'), /id="buy-2".*a &amp; &lt;script&gt;/);
	assert.match(read('screen.rcss'), /left: calc\(50% - 56px\)/);
	assert.match(read('screen.rcss'), /width: 120px/);
	run(0, 'import-ui', 'umg', 'hud.json', '--check');
	write('export/screen.rml', 'edited');
	run(1, 'import-ui', 'umg', 'hud.json', '--check');
	assert.equal(read('screen.rml'), '"edited"');
});

test('Figma import selects a frame and emits reusable component references and mode tokens', t => {
	const { read, write, run } = fixture(t);
	const chip = { name: 'Chip', id: '2:1', type: 'COMPONENT', layoutMode: 'HORIZONTAL', itemSpacing: 12,
		absoluteBoundingBox: { x: 7, y: 9, width: 280, height: 54 }, children: [
			{ id: '2:2', name: 'Name', type: 'TEXT', characters: 'Day', style: { fontSize: 24 },
				fills: [{ type: 'SOLID', color: { r: 1, g: .5, b: 0 } }] },
			{ id: '2:3', name: 'Icon', type: 'INSTANCE', componentId: '4:2' },
		] };
	write('file.json', { document: { type: 'DOCUMENT', children: [{ type: 'CANVAS', children: [chip] }] } });
	const modes = [{ modeId: 'a', name: 'Light' }, { modeId: 'b', name: 'Dark' }];
	write('vars.json', { meta: { variableCollections: { c: { defaultModeId: 'a', modes } }, variables: {
		v: { name: 'Space/MD', variableCollectionId: 'c', resolvedType: 'FLOAT', valuesByMode: { a: 10, b: 20 } },
		a: { name: 'Content', variableCollectionId: 'c', resolvedType: 'FLOAT', valuesByMode: { a: { type: 'VARIABLE_ALIAS', id: 'v' }, b: 30 } },
	} } });
	run(0, 'import-ui', 'figma', 'file.json', '--node', '2:1', '--variables', 'vars.json');
	assert.match(read('screen.rcss'), /flex-direction: row/);
	assert.match(read('screen.rcss'), /#ff8000/i);
	assert.match(read('screen.rml'), />Day</);
	const components = JSON.parse(read('components.json'));
	assert.equal(components[1].componentId, '4:2');
	const tokens = JSON.parse(read('tokens.json'));
	assert.equal(tokens.metrics.content, '10px');
	assert.equal(tokens.variants.dark.metrics['space-md'], '20px');
	run(0, 'tokens', 'export/tokens.json');
	assert.match(read('tokens.rcss'), /20px/);
});

test('Imports fail safely on token cycles, absent nodes and unsafe paint values', t => {
	const { run, root, write } = fixture(t);
	write('cycle.json', { meta: { variableCollections: { c: { defaultModeId: 'a', modes: [{ modeId: 'a', name: 'L' }] } }, variables: {
		a: { name: 'a', variableCollectionId: 'c', resolvedType: 'FLOAT', valuesByMode: { a: { type: 'VARIABLE_ALIAS', id: 'a' } } },
	} } });
	assert.match(run(1, 'import-ui', 'figma', 'cycle.json').checks.at(-1).message, /cycle/i);
	write('bad.json', { type: 'FRAME', name: 'F', id: '0' });
	run(1, 'import-ui', 'figma', 'bad.json', '--node', 'miss');
	write('bad.json', { format: 'vacuus-umg-1', root: { type: 'TextBlock', color: 'red;} body {background: url(evil)' } });
	run(1, 'import-ui', 'umg', 'bad.json');
	assert.equal(existsSync(join(root, 'export', 'screen.rml')), false);
});

test('both generated screen formats replay escaped text in the native renderer', { skip: !existsSync(preview) }, t => {
	const { run, root, write } = fixture(t);
	const text = 'Trail & <crew>';
	write('expected.json', [{ expect: { id: 'label', visible: true, text } }]);
	write('umg.json', { format: 'vacuus-umg-1', root: { type: 'CanvasPanel', name: 'Root', children: [
		{ type: 'Button', name: 'Go', canvas: { offsets: [20, 200, 40, 4], minX: .5, maxX: .5, minY: 0, maxY: 0,
			alignX: .5, alignY: 0, z: 2 }, children: [{ type: 'TextBlock', text, name: 'Label' }] },
	] } });
	write('figma.json', { type: 'FRAME', name: 'Panel', layoutMode: 'HORIZONTAL', itemSpacing: 10,
		children: [{ type: 'TEXT', name: 'Label', characters: text }] });
	for (const kind of ['umg', 'figma']) {
		run(0, 'import-ui', kind, kind + '.json');
		const p = spawnSync(preview, ['preview', 'export/screen.rml', '--root', 'export', '--strict',
			'--scenario', 'expected.json', '--out', kind + '.png'], { cwd: root, encoding: 'utf8' });
		assert.equal(p.status, 0, p.stdout + p.stderr);
	}
});
