// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

import assert from 'node:assert/strict';
import { test } from 'node:test';
import { runInNewContext } from 'node:vm';
import { buildSync } from 'esbuild';

const code = buildSync({
	stdin: {
		contents: `
			import { h, render, createReloadState } from '@vacuus/preact';
			const useReloadState = createReloadState(globalThis.version);
			const root = { nodeType: 1, childNodes: [] };
			function Counter({ name }) {
				const [value, setValue] = useReloadState(name, () => ++globalThis.initialized);
				globalThis.values[name] = value;
				globalThis.set[name] = setValue;
				return null;
			}
			globalThis.mount = names => render(names.map(name => h(Counter, { key: name, name })), root);
			globalThis.registerAgain = () => createReloadState('v1');
		`,
		resolveDir: import.meta.dirname,
	},
	bundle: true, format: 'iife', target: 'es2020', write: false,
}).outputFiles[0].text;

function boot(version = 'v1', state, editor = true) {
	const view = {
		version, vacuus: editor ? { saveReloadState: null, reloadState: state } : {},
		values: Object.create(null), set: Object.create(null), initialized: 0,
	};
	runInNewContext(code, view);
	return view;
}

test('Preact restores only committed live slots into a new realm, by key and schema', async () => {
	const old = boot();
	old.mount(['volume', 'page', 'discarded', '__proto__']);
	old.set.volume(0);
	old.set.page('船 "deck"');
	old.set.__proto__(false);
	await new Promise(resolve => setImmediate(resolve));
	old.mount(['volume', 'page', '__proto__']);
	const state = JSON.parse(JSON.stringify(old.vacuus.saveReloadState()));
	assert.equal(Object.hasOwn(state.slots, 'discarded'), false);
	const next = boot('v1', state);
	next.mount(['page', 'volume', '__proto__']);
	assert.equal(next.values.volume, 0);
	assert.equal(next.values.page, '船 "deck"');
	assert.equal(next.values.__proto__, false);
	assert.equal(next.initialized, 0);
	next.mount([]);
	next.mount(['page']);
	assert.equal(next.values.page, 1);
	const changed = boot('v2', state);
	changed.mount(['volume']);
	assert.equal(changed.values.volume, 1);
});

test('one provider per view, cold path has no state registry', () => {
	const a = boot();
	const b = boot();
	a.mount(['one']);
	b.mount(['two']);
	assert.deepEqual(Object.keys(a.vacuus.saveReloadState().slots), ['one']);
	assert.deepEqual(Object.keys(b.vacuus.saveReloadState().slots), ['two']);
	assert.throws(a.registerAgain, /one reload state provider/);
	const game = boot('v1', null, false);
	game.mount(['page']);
	assert.equal(game.values.page, 1);
	assert.deepEqual(Object.keys(game.vacuus), []);
});

test('invalid keys and duplicate slots are rejected', () => {
	assert.throws(() => boot(''), /non-empty reload schema/);
	const missing = boot();
	assert.throws(() => missing.mount(['']), /non-empty reload key/);
	const duplicate = boot();
	assert.throws(() => duplicate.mount(['page', 'page']), /Duplicate VaCuus reload key/);
});
