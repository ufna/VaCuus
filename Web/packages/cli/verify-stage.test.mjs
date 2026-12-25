// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { strict as assert } from 'node:assert';
import { spawnSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { test } from 'node:test';

const cli = join(import.meta.dirname, 'bin/vacuus.mjs');
const files = {
	'HUD/panel.rml': '<rml><head><link href="theme.rcss"/></head><body><img src="unreal://cam"/></body></rml>',
	'HUD/theme.rcss': '@font-face{font-family: Test; src: fonts/Test.ttf;}',
	'fonts/Test.ttf': 'test-face',
};
const doc = 'Content/DevUI/HUD/panel.rml';
const prefix = 'Demo/Content/DevUI/';
const paks = 'stage/Demo/Content/Paks/';
const pkg = '/Game/Bundles/HUD.HUD';
function fixture(t) {
	const root = mkdtempSync(join(tmpdir(), 'vacuus-stage-'));
	t.after(() => rmSync(root, { force: true, recursive: true }));
	const write = (name, data) => {
		const path = join(root, name);
		mkdirSync(dirname(path), { recursive: true });
		writeFileSync(path, data);
	};
	for (const [path, data] of Object.entries(files)) write('Content/DevUI/' + path, data);
	mkdirSync(join(root, 'stage'));
	const stage = () => {
		for (const [path, data] of Object.entries(files)) write('stage/' + prefix + path, data);
	};
	function run(args = [], expected = 0, alias = false) {
		const result = spawnSync(process.execPath, [cli, ...(alias ? ['assets'] : []), 'verify-stage', doc,
			'--staged', 'stage', ...args, '--json'], { cwd: root, encoding: 'utf8', timeout: 30000 });
		assert.equal(result.status, expected, result.error ?? result.stderr + result.stdout);
		const report = JSON.parse(result.stdout);
		assert.equal(report.command, 'verify-stage');
		assert.equal(report.ok, expected === 0);
		return report;
	}
	return { root, write, stage, run };
}

test('loose files require every transitive dependency at the right path, with the original bytes', t => {
	const { root, write, run } = fixture(t);
	for (const path of ['HUD/panel.rml', 'HUD/theme.rcss']) write('stage/' + prefix + path, files[path]);
	const failure = run([], 1);
	assert.ok(failure.checks.some(c => c.code === 'stage.missing' && c.path === 'fonts/Test.ttf'));
	write('stage/' + prefix + 'fonts/test.ttf', 'test-face');
	assert.ok(run([], 1).checks.some(c => c.code === 'stage.case'));
	// Overwriting a file on a case-insensitive volume preserves its original spelling.
	rmSync(join(root, 'stage', prefix, 'fonts/test.ttf'));
	write('stage/' + prefix + 'fonts/Test.ttf', 'test-fake');
	assert.ok(run([], 1).checks.some(c => c.code === 'stage.stale'));
	write('stage/' + prefix + 'fonts/Test.ttf', 'test-face');
	const report = run(['--mode', 'loose'], 0, true);
	assert.equal(report.stage.evidence, 'loose-bytes');
	assert.equal(report.stage.files.length, 3);
	assert.equal(report.dependencies.filter(d => d.runtime).length, 1);
});

test('a mask and a color texture share one staged file under DevUI', t => {
	const { write, run } = fixture(t);
	const panel = '<rml><head/><body><img src="mask://art/a.png"/><img src="/art/a.png"/></body></rml>';
	const icon = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAMAAAACCAYAAACddGYaAAAAG0lEQVR4nGP4z8DwHwwZ/gNJIGAAspTO3H0HAKYNDa/5qwGGAAAAAElFTkSuQmCC', 'base64');
	write(doc, panel);
	write('stage/Demo/' + doc, panel);
	write('Content/DevUI/art/a.png', icon);
	assert.ok(run([], 1).checks.some(c => c.code === 'stage.missing' && c.path === 'art/a.png'));
	write('stage/' + prefix + 'art/a.png', icon);
	assert.equal(run().stage.files.length, 2);
});

test('project files cannot replace plugin dependencies and runtime paths can be requested explicitly', t => {
	const { stage, write, run } = fixture(t);
	stage();
	write(doc, '<rml><head><link href="/Extra/paint.rcss"/></head></rml>');
	write('stage/Demo/' + doc, '<rml><head><link href="/Extra/paint.rcss"/></head></rml>');
	write('Plugins/Skin/Content/DevUI/Extra/paint.rcss', '.glow{}');
	write('stage/' + prefix + 'Extra/paint.rcss', '.glow{}');
	const args = ['--plugin', 'Plugins/Skin/Content/DevUI'];
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.missing'));
	write('stage/Demo/Plugins/UX/Skin/Content/DevUI/Extra/paint.rcss', '.glow{}');
	assert.equal(run(args).stage.files.length, 2);
	write('Content/DevUI/item.json', '{}');
	assert.ok(run([...args, '--include', 'item.json'], 1).checks.some(c => c.path === 'item.json'));
});

test('opaque containers need a listing, UAT paths cannot hide missing physical loose files', t => {
	const { write, run } = fixture(t);
	write(paks + 'Demo.pak', 'opaque');
	assert.ok(run([], 1).checks.some(c => c.code === 'stage.opaque'));
	const ufs = 'stage/Manifest_UFSFiles_Linux.txt';
	const rows = Object.keys(files).map(path => prefix + path + '\t2026-09-10T00:00:00.000Z');
	write(ufs, rows.slice(0, 2).join('\r\n'));
	assert.ok(run([], 1).checks.some(c => c.code === 'stage.missing' && c.path === 'fonts/Test.ttf'));
	write(ufs, '\uFEFF' + rows.join('\r\n'));
	const report = run();
	assert.equal(report.stage.evidence, 'manifest-paths');
	assert.ok(report.checks.some(c => c.level === 'warning' && c.code === 'stage.paths'));
	assert.ok(run(['--mode', 'loose'], 1).checks.some(c => c.code === 'stage.missing'));
	write('stage/' + prefix + 'HUD/panel.rml', files['HUD/panel.rml']);
	assert.ok(run([], 1).checks.some(c => c.code === 'stage.missing'));
});

test('a detached manifest, empty container or source-side PrePak path cannot certify an asset', t => {
	const { write, run } = fixture(t);
	const args = ['--mode', 'manifest', '--manifest', 'prepak.txt'];
	const rows = Object.keys(files).map(path => '"' + prefix + path + '" "Demo/Content/Other/' + path + '"');
	write('prepak.txt', rows.join('\n'));
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.container'));
	write(paks + 'Demo.pak', '');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.container'));
	write(paks + 'Demo.pak', 'opaque');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.missing'));
	write('prepak.txt', Object.keys(files).map(path => '"source" "' + prefix + path + '"').join('\n'));
	assert.equal(run(args).stage.evidence, 'manifest-paths');
	write('pak.log', Object.keys(files).map(path =>
		'LogPakFile: Display: "../../../' + prefix + path + '" offset: 122, size: 12 bytes, sha1: 123').join('\n'));
	assert.equal(run(['--manifest', 'pak.log']).stage.evidence, 'manifest-paths');
});

test('UE 5.8 lists relative paths below a single Pak mount point', t => {
	const { write, run } = fixture(t);
	write(paks + 'Demo.pak', 'opaque');
	const log = pak => 'LogPakFile: Display: Listing ' + pak + ' with mount point "../../../' + prefix + '"\n' +
		Object.keys(files).map(path => 'LogPakFile: Display: "' + path + '" offset: 122, size: 12 bytes, sha1: 123').join('\n');
	write('listing.log', log('Demo.pak'));
	assert.equal(run(['--manifest', 'listing.log']).stage.evidence, 'manifest-paths');
	write('listing.log', log('Other.pak'));
	assert.equal(run(['--manifest', 'listing.log'], 1).ok, false);
});

function dump(entries, state = 'MOUNTED') {
	let offset = 0;
	const rows = Object.entries(entries).map(([path, data]) => {
		const start = Math.ceil(offset / 64) * 64;
		offset = start + data.length;
		return 'LogVaCuus: Display:    ' + start + ' +      ' + data.length + '  ' + path.toLowerCase();
	});
	return ['LogVaCuus: Display: DumpBundle: 1 record(s), 1 mounted',
		"LogVaCuus: Display:   '" + pkg + "' [" + state + ']: ' + rows.length + ' entries, ' + offset +
			' bytes, resident, hash ' + 'c'.repeat(64) + ', served 5 open(s)',
		'LogVaCuus: Display:    provenance: built', ...rows].join('\n');
}

test('IoStore bundle needs the matching container pair and the full mounted index, including byte sizes', t => {
	const { write, run } = fixture(t);
	const args = ['--bundle', pkg, '--manifest', 'chunks.csv', '--bundle-dump', 'game.log'];
	write(paks + 'Demo.utoc', 'index');
	write('chunks.csv', 'OrderInContainer, ChunkId, PackageId, PackageName, Filename, ContainerName, Offset\n' +
		'1, abc, 0x417, /Game/Bundles/HUD, ../../../Demo/Content/Bundles/HUD.uasset, Demo, 123');
	write('game.log', dump(files));
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.container'));
	write(paks + 'Other.ucas', 'wrong');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.container'));
	write(paks + 'Demo.ucas', 'bulk');
	assert.ok(run(args.slice(0, 4), 1).checks.some(c => c.code === 'stage.index'));
	const report = run(args);
	assert.equal(report.stage.evidence, 'bundle-index');
	assert.equal(report.stage.package.evidence, 'manifest-paths');
	assert.equal(report.stage.files.length, 3);
	write('game.log', dump(files) + '\n' + dump(files, 'retained, unmounted'));
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.index'));
	write('game.log', dump({ ...files, 'fonts/Test.ttf': 'tiny' }));
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.stale'));
	write('game.log', dump({ 'HUD/panel.rml': files['HUD/panel.rml'], 'HUD/theme.rcss': files['HUD/theme.rcss'] }));
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.missing' && c.path === 'fonts/Test.ttf'));
});

test('an unpacked cooked bundle uses its own package and rejects truncated indexes', t => {
	const { write, run } = fixture(t);
	const args = ['--bundle', pkg, '--bundle-dump', 'game.log'];
	write('game.log', dump(files));
	write('stage/Demo/Plugins/Mist/Content/Bundles/HUD.uasset', 'wrong');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.package'));
	write('stage/Demo/Content/Bundles/HUD.uasset', 'package');
	assert.equal(run(args).stage.package.evidence, 'package-file');
	write('game.log', dump(files).split('\n').slice(0, -1).join('\n'));
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.index'));
});

test('UnrealPak CSV handles UTF-16LE and removes paths deleted in a later patch', t => {
	const { write, run } = fixture(t);
	write(paks + 'Demo.pak', 'opaque');
	const header = 'Filename, Offset, Size, Hash, Deleted, Compressed, CompressionMethod\r\n';
	write('base.csv', Buffer.from('\uFEFF' + header + Object.keys(files).map(path =>
		'../../../' + prefix + path + ', 2280, 100, abcde, false, false, 0').join('\r\n'), 'utf16le'));
	const args = ['--manifest', 'base.csv'];
	assert.equal(run(args).stage.evidence, 'manifest-paths');
	write('patch.csv', header + '../../../' + prefix + 'fonts/Test.ttf, 0, 0, 0, true, false, 0');
	assert.ok(run([...args, '--manifest', 'patch.csv'], 1).checks.some(c =>
		c.code === 'stage.missing' && c.path === 'fonts/Test.ttf'));
});

test('plugin bundles use the plugin mount name, and a bare asset or a malformed flag cannot pass', t => {
	const { write, run } = fixture(t);
	const name = '/Inventory/Bundles/HUD.HUD';
	write('game.log', dump(files).replace(pkg, name));
	write('stage/Demo/Plugins/Inventory/Content/Bundles/HUD.uasset', 'package');
	assert.equal(run(['--bundle', name, '--bundle-dump', 'game.log']).stage.evidence, 'bundle-index');
	assert.ok(run(['--bundle', name], 1).checks.some(c => c.code === 'stage.index'));
	assert.ok(run(['--mode', 'loose', '--bundle', name], 2).checks.some(c => c.code === 'usage'));
	assert.ok(run(['--include', '../outside.json'], 1).checks.some(c => c.code === 'stage.include'));
});

test('manifest entries for another game cannot satisfy this stage', t => {
	const { write, run } = fixture(t);
	write(paks + 'Demo.pak', 'opaque');
	write('Manifest_UFSFiles_Linux.txt', Object.keys(files)
		.map(path => 'Other/Content/DevUI/' + path + '\t2026-09-10T00:00:00.000Z').join('\n'));
	assert.ok(run(['--manifest', 'Manifest_UFSFiles_Linux.txt'], 1).checks.some(c => c.code === 'stage.manifest'));
});

test('dynamic source lists add required runtime files and reject missing and invalid entries', t => {
	const { write, stage, run } = fixture(t);
	stage();
	const args = ['--include-list', 'images.json'];
	write('Content/DevUI/HUD/portrait.json', '{}');
	write('images.json', '["HUD/portrait.json"]');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.missing' && c.path === 'HUD/portrait.json'));
	write('stage/' + prefix + 'HUD/portrait.json', '{}');
	assert.equal(run(args).stage.files.length, 4);
	write('images.json', '["../../outside"]');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.include'));
	write('images.json', '{"assets": []}');
	assert.ok(run(args, 1).checks.some(c => c.code === 'stage.invalid'));
});
