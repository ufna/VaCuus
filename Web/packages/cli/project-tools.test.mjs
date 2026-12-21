// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdirSync, mkdtempSync, readFileSync, renameSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import test from 'node:test';
import { DEVUI_ROOT, DTS_PATH, PLUGIN_ROOT } from './lib/paths.mjs';
import { declarations } from './lib/schema.mjs';

const cli = join(PLUGIN_ROOT, 'Web/packages/cli/bin/vacuus.mjs');
const platform = { win32: 'Win64', linux: 'Linux', darwin: 'Mac' }[process.platform];
const descriptor = JSON.parse(readFileSync(join(PLUGIN_ROOT, 'VaCuus.uplugin'), 'utf8'));
const defaultFont = 'fonts/LatoLatin-Regular.ttf';
const fontBytes = readFileSync(join(DEVUI_ROOT, defaultFont));
const compiler = process.env.TSC || 'tsc';
const hasCompiler = process.env.TSC || spawnSync(compiler, ['--version']).status === 0;

function scratch(t) {
	const dir = mkdtempSync(join(tmpdir(), 'vacuus-tools-'));
	t.after(() => rmSync(dir, { recursive: true, force: true }));
	return dir;
}

function write(file, value) {
	mkdirSync(dirname(file), { recursive: true });
	writeFileSync(file, typeof value === 'string' || Buffer.isBuffer(value) ? value : JSON.stringify(value));
	return file;
}

function run(args, expected = 0) {
	const result = spawnSync(process.execPath, [cli, ...args], { encoding: 'utf8' });
	assert.equal(result.status, expected, `${args.join(' ')}\n${result.stdout}\n${result.stderr}`);
	return result.stdout;
}

function check(args, expected = 0, ...codes) {
	const report = JSON.parse(run([...args, '--json'], expected));
	assert.equal(report.ok, expected === 0);
	assert.equal(report.command, args[0]);
	for (const code of codes) assert.ok(report.checks.some(c => c.code === code), JSON.stringify(report));
	return report;
}

function schema() {
	return {
		format: 1,
		models: {
			hud: { struct: '/Script/Game.Hud', fields: {
				'Stats.Health': 'number', 'Rows.size': 'number', 'Rows[].Label': 'string',
				'Rows[].State.Hidden': 'boolean', 'Ranks[]': 'number', 'Ranks.size': 'number',
			} },
			'profile-ui': { struct: '/Game/UI/Profile.Profile', fields: { Name: 'string' } },
		},
		events: { 'claim-item': { id: 'string', count: 'number', use: 'boolean' }, close: {} },
	};
}

test('project export, offline regeneration, stale output and stale config', t => {
	const root = scratch(t);
	const data = schema();
	const config = { models: { hud: '/Script/Game.Hud', 'profile-ui': '/Game/UI/Profile.Profile' }, events: data.events };
	const project = write(join(root, 'Game.uproject'), { FileVersion: 3 });
	const settings = write(join(root, 'Config/VaCuusBindings.json'), config);
	const input = write(join(root, 'Saved/VaCuus/bindings.json'), data);
	const output = join(root, 'types/vacuus-project.d.ts');
	const args = ['types', '--project', project, '--app', root];
	check([...args, '--check'], 1, 'types.stale');
	check(args, 0, 'types.current');
	check([...args, '--check']);
	const source = readFileSync(output, 'utf8');
	assert.match(source, /Rows\[\$\{number\}\]\.State\.Hidden/);
	assert.match(source, /readonly "Stats.Health": number/);
	assert.match(source, /"claim-item"/);
	data.models.hud.fields = Object.fromEntries(Object.entries(data.models.hud.fields).reverse());
	write(input, data);
	check(['types', '--schema', input, '--check', '--out', output]);
	data.models.hud.fields['Stats.Health'] = 'string';
	write(input, data);
	check([...args, '--check'], 1, 'types.stale');
	assert.equal(readFileSync(output, 'utf8'), source);
	config.events.close = { reason: 'string' };
	write(settings, config);
	check(args, 1, 'types.schema');
	assert.equal(readFileSync(output, 'utf8'), source);
	check(['types', '--schema', input, '--out', input], 2, 'usage');
});

test('rejects invalid metadata, unsupported aggregate reads and raw TypeScript syntax', () => {
	const data = schema();
	for (const [path, value] of [['Rows', 'number'], ['Rows[]', 'number'], ['Bad[].a[]', 'number'],
		['Ranks.size', 'string'], ['Rows[0].Label', 'string'], ['Name', 'any'], ['Rows[].`', 'string']]) {
		const bad = schema();
		bad.models.hud.fields[path] = value;
		assert.throws(() => declarations(bad));
	}
	assert.throws(() => declarations({ ...data, format: 2 }));
	assert.throws(() => declarations({ ...data, models: { ...data.models, HUD: data.models.hud } }));
	assert.throws(() => declarations({ ...data, models: { None: data.models.hud } }));
	assert.throws(() => declarations({ ...data, events: { ['x'.repeat(1024)]: {} } }));
	assert.throws(() => declarations({ ...data, events: { select: {}, Select: {} } }));
	assert.throws(() => declarations({ ...data, events: { close: { meta: { ok: 'boolean' } } } }));
	assert.throws(() => declarations({ ...data, events: { close: { id: 'string; extra: any' } } }));
});

test('strict TypeScript accepts project calls and rejects wrong paths, null assumptions and payloads',
	{ skip: hasCompiler ? false : 'Set TSC or put tsc on PATH to run the type checker' }, t => {
	const dir = scratch(t);
	write(join(dir, 'bindings.d.ts'), declarations(schema()));
	const program = write(join(dir, 'test.ts'), `import type { ProjectBindings } from './bindings';
const ui = vacuus as ProjectBindings;
const hud = ui.model('hud');
const health: number | null = hud.get('Stats.Health');
const label: string | null = hud.get('Rows[1].Label');
const hidden: boolean | null = hud.get('Rows[0].State.Hidden');
const count: number | null = hud.get('Rows.size');
const rank: number | null = hud.get('Ranks[2]');
const name: string | null = ui.model('profile-ui').get('Name');
const dispose = ui.onModelChange('hud', () => {});
dispose();
ui.emit('claim-item', { id: 'A', count: 2, use: false });
ui.emit('close');
const power = vacuus.materials().materials['hud-shield'].parameters.Power;
if (power.type === 'scalar') {
	const accepted: boolean = vacuus.setMaterialScalar('hud-shield', 'Power', power.default);
} else {
	vacuus.setMaterialVector('hud-shield', 'Tint', ...power.default);
}
// @ts-expect-error vectors require four components
vacuus.setMaterialVector('hud-shield', 'Tint', 1, 0, 0);
// @ts-expect-error check the parameter type before using its default
vacuus.setMaterialScalar('hud-shield', 'Power', power.default);
// @ts-expect-error a model can be unbound
const always: number = hud.get('Stats.Health');
// @ts-expect-error wrong model
ui.model('other');
// @ts-expect-error wrong subscription
ui.onModelChange('other', () => {});
// @ts-expect-error wrong row member
hud.get('Rows[0].Labels');
// @ts-expect-error no whole array
hud.get('Rows');
// @ts-expect-error no whole struct row
hud.get('Rows[1]');
// @ts-expect-error event requires a flat payload
ui.emit('claim-item');
// @ts-expect-error wrong payload type
ui.emit('claim-item', { id: 1, count: 2, use: false });
// @ts-expect-error empty event
ui.emit('close', { id: 1 });
// @ts-expect-error undeclared event
ui.emit('clicked');`);
	const result = spawnSync(compiler, ['--noEmit', '--strict', '--target', 'es2020', '--lib', 'es2020', DTS_PATH, program],
		{ cwd: dir, encoding: 'utf8' });
	assert.equal(result.status, 0, result.stdout + result.stderr);
});

function host(t) {
	const root = scratch(t);
	const engine = join(root, 'UE');
	const plugin = join(root, 'Plugins', 'VaCuus');
	const project = write(join(root, 'Game.uproject'), { FileVersion: 3, EngineAssociation: '5.9' });
	const installed = write(join(plugin, 'VaCuus.uplugin'), { ...descriptor, EnabledByDefault: true });
	const content = join(root, 'Content/DevUI');
	const plugins = join(engine, 'Engine/Plugins');
	const dependency = write(join(plugins, 'EnhancedInput/EnhancedInput.uplugin'), { FileVersion: 3 });
	const version = write(join(engine, 'Engine/Build/Build.version'), { MajorVersion: 5, MinorVersion: 9, PatchVersion: 1 });
	const editor = join(engine, 'Engine/Binaries', platform, 'UnrealEditor.modules');
	write(editor, { BuildId: 'host' });
	const bin = join(plugin, 'Binaries', platform);
	const Modules = Object.fromEntries(descriptor.Modules.map(({ Name }) => [Name, Name + '.binary']));
	for (const name of Object.values(Modules)) write(join(bin, name), 'fixture');
	write(join(bin, 'UnrealEditor.modules'), { BuildId: 'host', Modules });
	const font = write(join(plugin, 'Content/DevUI', defaultFont), fontBytes);
	return { root, engine, plugin, project, installed, content, dependency, version, editor, font,
		args: ['doctor', '--project', project, '--engine', engine] };
}

test('doctor verifies installed engine, descriptor, dependencies, activation and editor build ID', t => {
	const f = host(t);
	check([...f.args, '--strict']);
	write(f.version, { MajorVersion: 5, MinorVersion: 5 });
	write(f.installed, { ...descriptor, VersionName: 'outdated', EngineVersion: '5.8.0' });
	write(f.project, { FileVersion: 3, EngineAssociation: '5.9', Plugins: [{ Name: 'VaCuus', Enabled: false }] });
	write(f.editor, { BuildId: 'different' });
	rmSync(f.dependency);
	check(f.args, 1, 'plugin.disabled', 'plugin.version', 'engine.mismatch', 'engine.unsupported',
		'plugin.engine', 'dependency.missing', 'plugin.buildId');
	write(f.project, { FileVersion: 3, Plugins: [{ Name: 'EnhancedInput', Enabled: false }] });
	check(f.args, 1, 'dependency.disabled');
	rmSync(f.installed);
	check(f.args, 1, 'plugin.missing');
	check(['doctor', '--unknown'], 2, 'usage');
});

test('doctor supports an explicitly enabled engine install and catches duplicate or unbuilt copies', t => {
	const f = host(t);
	const installed = join(f.engine, 'Engine/Plugins/Marketplace/VaCuus');
	mkdirSync(dirname(installed), { recursive: true });
	renameSync(f.plugin, installed);
	write(join(installed, 'VaCuus.uplugin'), { ...descriptor, EnabledByDefault: false, Installed: true });
	check(f.args, 1, 'plugin.disabled');
	write(f.project, { FileVersion: 3, Plugins: [{ Name: 'VaCuus', Enabled: true }] });
	check([...f.args, '--strict']);
	write(f.installed, descriptor);
	check(f.args, 1, 'plugin.duplicate');
	rmSync(f.plugin, { recursive: true });
	renameSync(installed, f.plugin);
	rmSync(join(f.plugin, 'Binaries'), { recursive: true });
	for (const { Name } of descriptor.Modules) write(join(f.plugin, 'Source', Name, Name + '.Build.cs'), 'fixture');
	check(f.args, 1, 'plugin.blueprint');
	mkdirSync(join(f.root, 'Source'));
	check(f.args, 0, 'plugin.unbuilt');
	check([...f.args, '--strict'], 1, 'plugin.unbuilt');
});

test('doctor resolves links relative to the document and font sources from DevUI', t => {
	const f = host(t);
	write(join(f.content, 'hud/main.rml'), `<rml><head><!-- <script src="unused.js"/> -->
		<link href="sheet.rcss"/><script src="first.js"/><script src="main.js"></script></head>
		<body><img src="../art.png"/><img src="unreal://live"/><div style="font-family: Demo"/></body></rml>`);
	const script = write(join(f.content, 'hud/main.js'), 'console.log("hi")');
	write(join(f.content, 'hud/first.js'), 'console.log("start")');
	const sheet = write(join(f.content, 'hud/sheet.rcss'), '@font-face { font-family: Demo; src: hud/demo.ttf; }');
	write(join(f.content, 'art.png'), 'fixture');
	write(join(f.content, 'hud/demo.ttf'), fontBytes);
	check([...f.args, '--strict'], 0, 'assets.scanned');
	rmSync(script);
	write(f.font, 'not a font');
	write(sheet, '@font-face { font-family: Demo; src: demo.ttf; }');
	check(f.args, 1, 'font.missing', 'font.invalid', 'asset.missing');
	write(sheet, '@font-face { font-family: Demo; src: url(hud/demo.ttf); }');
	check(f.args, 1, 'font.path');
	check([...f.args, '--document', '../outside.rml'], 1, 'asset.path');
});

test('doctor dry build catches a stale bundle, provenance drift, broken imports and missing dependencies', t => {
	const f = host(t);
	const app = join(f.root, 'Web/apps/hud');
	const entry = write(join(app, 'src/hud.tsx'), 'console.log("first")\n');
	write(join(app, 'package.json'), { vacuus: { entry: 'src/hud.tsx', outDir: 'hud', bundleName: 'app.js' } });
	check(f.args, 1, 'js.dependency', 'js.bundle');
	symlinkSync(join(PLUGIN_ROOT, 'Web/node_modules'), join(app, 'node_modules'), 'junction');
	run(['build', '--app', app, '--devui-dir', f.content]);
	const file = join(f.content, 'hud/app.js');
	const lastGood = readFileSync(file);
	write(entry, 'console.log("first")\r\n');
	check([...f.args, '--strict'], 0, 'js.build');
	write(file, 'console.log("first")');
	check(f.args, 1, 'js.map');
	write(file, lastGood);
	write(entry, 'console.log("second")');
	write(join(f.content, 'hud/app.provenance.json'), { preactVersion: 'old', facadeManifestHash: 'unrelated' });
	check(f.args, 1, 'js.stale', 'js.provenance');
	write(entry, 'import "./missing";');
	const result = check(f.args, 1, 'js.build');
	assert.match(result.checks.find(c => c.code === 'js.build').message, /missing/);
	assert.deepEqual(readFileSync(file), lastGood);
});
