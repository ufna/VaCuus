// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { strict as assert } from 'node:assert';
import { test } from 'node:test';
import { runInNewContext } from 'node:vm';
import { buildSync } from 'esbuild';

function bundle(names) {
	return buildSync({
		stdin: {
			contents: 'import { h, render } from "@vacuus/preact"; import {' + names +
				'} from "@vacuus/preact/game"; globalThis.api = {h, render,' + names + '};',
			resolveDir: import.meta.dirname,
		},
		bundle: true, format: 'iife', target: 'es2020', jsxFactory: 'h', write: false,
	}).outputFiles[0].text;
}

const code = bundle('Typewriter, InputPrompt');

// Exercise the actual Preact bundle, including ref cleanup and prop changes.
// Only implement the DOM operations used by these two components.
class Node {
	constructor(tag, text) {
		this.localName = tag;
		this.nodeType = tag ? 1 : 3;
		this.data = text;
		this.attrs = {};
		this.childNodes = [];
	}
	get text() { return this.nodeType === 3 ? this.data : this.childNodes.map(n => n.text).join(''); }
	get firstChild() { return this.childNodes[0] ?? null; }
	get nextSibling() {
		const siblings = this.parentNode?.childNodes ?? [];
		return siblings[siblings.indexOf(this) + 1] ?? null;
	}
	setAttribute(key, value) { this.attrs[key] = String(value); }
	removeAttribute(key) { delete this.attrs[key]; }
	insertBefore(node, anchor) {
		node.remove();
		node.parentNode = this;
		this.childNodes.splice(anchor ? this.childNodes.indexOf(anchor) : this.childNodes.length, 0, node);
	}
	remove() {
		if (!this.parentNode) return;
		const siblings = this.parentNode.childNodes;
		siblings.splice(siblings.indexOf(this), 1);
		this.parentNode = null;
	}
}

function fixture(host) {
	const frames = new Map();
	const root = new Node('div');
	let serial = 0;
	const context = {
		document: {
			createElement: tag => new Node(tag),
			createElementNS: (_, tag) => new Node(tag),
			createTextNode: text => new Node(null, text),
		},
		Intl: undefined,
		requestAnimationFrame(fn) { frames.set(++serial, fn); return serial; },
		cancelAnimationFrame(token) { frames.delete(token); },
		vacuus: host,
	};
	runInNewContext(code, context);
	const {h, render, Typewriter, InputPrompt} = context.api;
	return {
		root, frames,
		line(text, props = {}) { render(h(Typewriter, {id: 'line', text, speed: 10, ...props}), root); },
		prompt(bindings, device) { render(h(InputPrompt, {id: 'key', label: 'Jump', bindings, device}), root); },
		close() { render(null, root); },
		async frame(ms) {
			const pending = [...frames.values()];
			frames.clear();
			for (const fn of pending) fn(ms);
			await Promise.resolve();
		},
	};
}

test('typewriter exposes the sentence immediately and only paints whole graphemes', async () => {
	const f = fixture();
	const units = ['e\u0301', '👩🏿‍🚀', '🇮🇸', '🇯🇵', 'क्ष', '한', '1️⃣', '\r\n', '✈️', '👍🏾'];
	const text = units.join('');
	const done = [];
	f.line(text, {onComplete: reason => done.push(reason)});
	assert.equal(f.root.text, '');
	assert.equal(f.root.firstChild.attrs['aria-label'], text);
	assert.equal(f.root.firstChild.firstChild.attrs['aria-hidden'], 'true');
	for (let i=0; i<units.length; i++) {
		await f.frame(i * 100);
		assert.equal(f.root.text, units.slice(0, i+1).join(''));
	}
	assert.deepEqual(done, ['complete']);
	assert.equal(f.frames.size, 0);
});

test('skip, reduced motion and empty strings settle once, with no pending frame', async () => {
	const f = fixture();
	const done = [];
	const line = (text, props) => f.line(text, {onComplete: reason => done.push(reason), ...props});
	line('jump');
	await f.frame(0);
	line('jump', {skip:true});
	assert.equal(f.root.text, 'jump');
	line('jump', {skip:false});
	assert.equal(f.root.text, 'jump');
	line('<b>{{player}}</b>', {instant:true});
	assert.equal(f.root.text, '<b>{{player}}</b>');
	line('no delay', {speed:0});
	line('');
	assert.deepEqual(done, ['skipped', 'instant', 'instant', 'complete']);
	assert.equal(f.frames.size, 0);
});

test('a late frame cannot complete a replaced line or resume an unmounted one', async () => {
	const f = fixture();
	f.line('old', {onComplete: () => assert.fail('obsolete callback')});
	const stale = [...f.frames.values()][0];
	f.line('Received');
	assert.equal(f.frames.size, 1);
	stale(100);
	await f.frame(150);
	await f.frame(470);
	assert.equal(f.root.text, 'Rece');
	f.close();
	assert.equal(f.frames.size, 0);
	await f.frame(2000);
	assert.equal(f.root.text, '');
});

test('device changes, per-key overrides and disposal use the native subscription', async () => {
	const listeners = new Set();
	let active = 'keyboard';
	const f = fixture({
		inputDevice: () => active,
		onInputDeviceChange(fn) { listeners.add(fn); return () => listeners.delete(fn); },
	});
	const bindings = {keyboard:'LeftMouseButton', gamepad:'Gamepad_FaceButton_Bottom', touch:'Touch1'};
	f.prompt(bindings);
	assert.equal(f.root.text, 'LMBJump');
	assert.equal(f.root.firstChild.attrs['aria-label'], 'Jump, Left mouse button');
	assert.equal(listeners.size, 1);
	for (const [device, caption] of [['gamepad','A'], ['touch','Tap'], ['keyboard','LMB']]) {
		active = device;
		for (const fn of listeners) fn(active);
		await Promise.resolve();
		assert.equal(f.root.text, caption + 'Jump');
	}
	f.prompt({...bindings, gamepad:{key:'South', icon:'keys/cross.svg', name:'Cross'}}, 'gamepad');
	assert.equal(listeners.size, 0);
	assert.equal(f.root.firstChild.firstChild.attrs.src, 'keys/cross.svg');
	assert.equal(f.root.firstChild.attrs['aria-label'], 'Jump, Cross');
	f.prompt({...bindings, gamepad:{key:'South', caption:'X'}}, 'gamepad');
	assert.equal(f.root.text, 'XJump');
	f.prompt(bindings);
	await Promise.resolve();
	assert.equal(listeners.size, 1);
	f.close();
	assert.equal(listeners.size, 0);
});

test('no device API, missing device bindings and unknown names have a readable fallback', () => {
	const f = fixture();
	f.prompt({keyboard:'GrappleKey'});
	assert.equal(f.root.text, 'GrappleKeyJump');
	f.prompt({keyboard:'E'}, 'touch');
	assert.equal(f.root.text, 'EJump');
	f.prompt({keyboard:'__proto__'});
	assert.equal(f.root.text, '__proto__Jump');
});

test('an unrelated game component omits both implementations and the Unicode tables', () => {
	const meter = bundle('Meter');
	assert.doesNotMatch(meter, /UNICODE LICENSE|Grapheme_Extend|Gamepad_FaceButton|vc-typewriter/);
	assert.match(meter, /debounceRendering/);
	assert.match(code, /UNICODE LICENSE/);
});
