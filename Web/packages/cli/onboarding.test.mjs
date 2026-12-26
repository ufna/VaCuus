// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, symlinkSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import test from 'node:test';
import { PLUGIN_ROOT } from './lib/paths.mjs';

const cli = join(PLUGIN_ROOT, 'Web/packages/cli/bin/vacuus.mjs');
const preview = process.env.VACUUS_PREVIEW_CLI ? resolve(process.env.VACUUS_PREVIEW_CLI) :
	join(PLUGIN_ROOT, 'Intermediate/Preview', process.platform === 'win32' ? 'vacuus.exe' : 'vacuus');
const needsPreview = { skip: !process.env.VACUUS_PREVIEW_CLI && !existsSync(preview) && 'Standalone Preview required' };

function project(t) {
	const root = mkdtempSync(join(tmpdir(), 'vacuus game-'));
	t.after(() => rmSync(root, { recursive: true, force: true }));
	const file = path => join(root, path);
	function run(binary, ...args) {
		const r = spawnSync(binary, args, { cwd: root, encoding: 'utf8', timeout: 30000 });
		assert.equal(r.status, 0, [r.error, r.stderr, r.stdout].join('\n'));
		return r.stdout;
	}
	function capture(doc, ...args) {
		run(preview, 'preview', doc, '--strict', '--debug', ...args, '--out', 'frame.png');
		return JSON.parse(readFileSync(file('frame.json'), 'utf8'));
	}
	return { file, run, capture };
}

const create = ['create', 'myhud', '--apps-dir', 'Web/apps', '--devui-dir', 'Content/DevUI'];

test('external create points to the local adapter, CLI and game DevUI', t => {
	const { file, run } = project(t);
	const next = run(process.execPath, cli, ...create);
	const app = file('Web/apps/myhud');
	const readme = readFileSync(join(app, 'README.md'), 'utf8');
	const { dependencies } = JSON.parse(readFileSync(join(app, 'package.json'), 'utf8'));
	const adapter = join(PLUGIN_ROOT, 'Web/packages/preact-vacuus');
	assert.ok(dependencies['@vacuus/preact'].startsWith('file:'));
	assert.equal(resolve(app, dependencies['@vacuus/preact'].slice(5)), adapter);
	assert.equal(dependencies.preact, JSON.parse(readFileSync(join(adapter, 'package.json'), 'utf8')).dependencies.preact);
	const build = readme.split('\n').find(line => line.includes(' build --app '));
	const [, entry, output] = build.match(/^node "([^"]+)" build --app \. --devui-dir "([^"]+)"/);
	assert.equal(resolve(app, entry), cli);
	assert.equal(resolve(app, output), file('Content/DevUI'));
	assert.match(next, /--devui-dir "Content\/DevUI"/);
});

function freshApp(t) {
	const app = project(t);
	app.run(process.execPath, cli, ...create);
	// Reuse the workspace install so the test needs no registry access.
	symlinkSync(join(PLUGIN_ROOT, 'Web/node_modules'), app.file('Web/apps/myhud/node_modules'), 'junction');
	return app;
}

const compiler = process.env.TSC || 'tsc';
const hasCompiler = process.env.TSC || spawnSync(compiler, ['--version']).status === 0;
test('the generated TSX type-checks with the VaCuus globals and adapter',
	{ skip: hasCompiler ? false : 'Set TSC or put tsc on PATH to run the type checker' }, t => {
		freshApp(t).run(compiler, '--noEmit', '--project', 'Web/apps/myhud');
	});

test('a fresh app renders its heading and increments the counter in strict Preview', needsPreview, t => {
	const { run, capture } = freshApp(t);
	run(process.execPath, cli, 'build', '--app', 'Web/apps/myhud', '--devui-dir', 'Content/DevUI');
	const doc = 'Content/DevUI/myhud/myhud.rml';
	const text = frame => frame.elements.map(e => e.text).filter(Boolean);
	const first = text(capture(doc, '--expect', 'app-root'));
	assert.ok(first.includes('myhud ready'));
	assert.ok(first.includes('Clicks: 0'));
	assert.ok(text(capture(doc, '--click', 'bump')).includes('Clicks: 1'));
});

function echoExample(t) {
	const app = project(t);
	const { file } = app;
	const setup = readFileSync(join(PLUGIN_ROOT, 'docs/buyer/setup.md'), 'utf8');
	const section = setup.split('### Send text between JavaScript and Blueprints')[1]?.split('\n### ')[0];
	assert.ok(section, 'Setup must contain the Blueprint example');
	const [rml, script] = [...section.matchAll(/```(?:html|js)\r?\n([\s\S]*?)```/g)].map(match => match[1]);
	// Preview dispatches RmlUi clicks without consulting the game's input snapshot.
	assert.match(rml, /<div [^>]*id="send"[^>]*\bvacuus-interactive\b/);
	mkdirSync(file('Content/DevUI/MyHud'), { recursive: true });
	writeFileSync(file('Content/DevUI/MyHud/echo.rml'), rml);
	writeFileSync(file('Content/DevUI/MyHud/echo.js'), script);
	return { ...app, script };
}

test('the Setup text example accepts two sends and displays a fixture reply', needsPreview, t => {
	const { file, capture } = echoExample(t);
	writeFileSync(file('model.json'), JSON.stringify({ ui: { Reply: 'Fixture reply' } }));
	writeFileSync(file('steps.json'), JSON.stringify([
		{ focus: 'msg' }, { text: 'Hello' }, { expect: { id: 'msg', value: 'Hello' } },
		{ click: 'send' }, { click: 'send' }, { expect: { id: 'reply', text: 'Fixture reply' } }
	]));
	const frame = capture('Content/DevUI/MyHud/echo.rml', '--scenario', 'steps.json', '--data', 'model.json');
	assert.deepEqual(frame.debug.filter(e => e.kind === 'emit').map(e => e.message), ['send', 'send']);
});

test('the debugging guide traces a click back to the handler and the winning style', needsPreview, t => {
	const { file, capture, script } = echoExample(t);
	const guide = readFileSync(join(PLUGIN_ROOT, 'docs/buyer/development-and-debugging.md'), 'utf8');
	const [model, steps, trace] = [...guide.matchAll(/```(?:json|js)\r?\n([\s\S]*?)```/g)].map(match => match[1]);
	writeFileSync(file('model.json'), model);
	writeFileSync(file('steps.json'), steps);
	writeFileSync(file('Content/DevUI/MyHud/echo.js'), script.replace('vacuus.emit', trace + 'vacuus.emit'));
	const frame = capture('Content/DevUI/MyHud/echo.rml', '--data', 'model.json', '--scenario', 'steps.json',
		'--styles', '--layout');
	const send = frame.elements.find(e => e.id === 'send');
	const background = send.styles.find(s => s.property === 'background-color');
	assert.equal(background.selector, '#send');
	assert.match(background.source, /echo\.rml$/);
	assert.ok(background.line > 0);
	assert.ok(frame.debug.some(e => e.kind === 'log' && e.message === 'Sending Hello'));
	assert.ok(frame.debug.some(e => e.kind === 'trace' && e.message.includes('echo.js')));
	assert.ok(frame.debug.some(e => e.kind === 'emit' && e.message === 'send'));
});
