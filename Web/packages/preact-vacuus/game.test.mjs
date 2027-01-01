// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { strict as assert } from 'node:assert';
import { test } from 'node:test';
import { runInNewContext } from 'node:vm';
import { buildSync } from 'esbuild';

function bundle(names) {
	return buildSync({
		stdin: {
			contents: 'import { h, render } from "@vacuus/preact"; import ' + (names ? '{' + names + '}' : '* as game') +
				' from "@vacuus/preact/game"; globalThis.api = {h, render,' + (names || '...game') + '};',
			resolveDir: import.meta.dirname,
		},
		bundle: true, format: 'iife', target: 'es2020', jsxFactory: 'h', write: false,
	}).outputFiles[0].text;
}

const code = bundle();

// Exercise the actual Preact bundle, including ref cleanup and prop changes.
// Only implement the DOM operations used by the game components.
class Node {
	constructor(tag, text) {
		this.localName = tag;
		this.nodeType = tag ? 1 : 3;
		this.data = text;
		this.attrs = {};
		this.style = {setProperty(name, value) {this[name] = value;}};
		this.scrollTop = 0;
		this.events = {};
		this.childNodes = [];
	}
	get text() { return this.nodeType === 3 ? this.data : this.childNodes.map(n => n.text).join(''); }
	get id() { return this.attrs.id ?? ""; }
	set id(value) { this.attrs.id = value; }
	get firstChild() { return this.childNodes[0] ?? null; }
	get nextSibling() {
		const siblings = this.parentNode?.childNodes ?? [];
		return siblings[siblings.indexOf(this) + 1] ?? null;
	}
	find(id) {
		if (this.attrs.id === id) return this;
		for (const node of this.childNodes) {
			const result = node.find(id);
			if (result) return result;
		}
	}
	addEventListener(type, handler) { this.events[type] = handler; }
	removeEventListener(type) { delete this.events[type]; }
	click() { this.events.click?.call(this, {type:'click',target:this}); }
	getAttribute(key) { return this.attrs[key] ?? null; }
	focus() {
		if ('disabled' in this.attrs || this.attrs.hidden || !this.parentNode) return false;
		let root = this;
		while (root.parentNode) root = root.parentNode;
		root.focused = this;
		return true;
	}
	querySelectorAll(selector) {
		let root = this;
		while (root.parentNode) root = root.parentNode;
		const found = [];
		function visit(node) {
			if (selector === ':focus' ? node === root.focused : node.localName === 'button') found.push(node);
			node.childNodes.forEach(visit);
		}
		this.childNodes.forEach(visit);
		return found;
	}
	event(type, properties = {}) {
		const event = {type, target:this, currentTarget:this, params:{}, stopped:false,
			preventDefault(){ this.stopped = true; }, ...properties};
		this.events[type]?.call(this,event);
		return event;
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
	const listeners = new Map();
	let serial = 0;
	const context = {
		document: {
			getElementById: id => root.find(id) ?? null,
			addEventListener: (name, fn) => listeners.set(name, fn),
			removeEventListener: name => listeners.delete(name),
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
		root, frames, listeners, api: context.api,
		show(name, props, children, preferences) {
			const view = h(context.api[name], props, children);
			render(preferences ? h(context.api.PlayerUI, {id:'player', settings:preferences}, view) : view, root);
		},
		get(id) { return root.find(id); },
		async click(id) { root.find(id).click(); await Promise.resolve(); },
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

test('default gamepad face buttons have distinct vector artwork, stable text and accessible names', () => {
	const f = fixture();
	const paths = new Set();
	for (const [direction, caption] of [['Bottom','A'], ['Right','B'], ['Left','X'], ['Top','Y']]) {
		const key = 'Gamepad_FaceButton_' + direction;
		f.prompt({keyboard:'Enter', gamepad:key}, 'gamepad');
		const prompt = f.root.firstChild;
		assert.equal(prompt.attrs['aria-label'], 'Jump, Gamepad ' + caption);
		assert.equal(f.root.text, caption + 'Jump');
		const icon = prompt.firstChild;
		assert.equal(icon.attrs.class, 'vc-prompt-icon');
		assert.match(icon.innerRML, /<circle /);
		paths.add(icon.innerRML.match(/<path [^>]+ d="([^"]+)"/)[1]);
	}
	assert.equal(paths.size, 4);
	f.prompt({keyboard:'Enter', gamepad:{key:'Gamepad_FaceButton_Bottom',caption:'OK'}}, 'gamepad');
	assert.equal(f.root.text, 'OKJump');
	assert.match(f.root.firstChild.firstChild.attrs.class, /vc-keycap/);
	f.close();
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
	assert.doesNotMatch(meter, /UNICODE LICENSE|Grapheme_Extend|Gamepad_FaceButton|vc-typewriter|vc-emitter|vc-layer/);
	assert.match(meter, /debounceRendering/);
	assert.match(code, /UNICODE LICENSE/);
});

test('the public library exports 55 components and tree-shakes text out of a vector-only bundle', () => {
	const components = Object.keys(fixture().api).filter(key => /^[A-Z]/.test(key));
	assert.equal(components.length, 55, components.join(', '));
	assert.doesNotMatch(bundle('ArcMeter'), /UNICODE LICENSE|Grapheme_Extend|Gamepad_FaceButton|vc-typewriter|vc-emitter|vc-layer/);
});

test('rich text does not split a grapheme across runs or parse injected markup', async () => {
	const f = fixture();
	const runs = [{text:'A👩',tone:'accent'}, {text:'🏿‍🚀<img/>{{coins}}',emphasis:true}];
	f.line(runs);
	await f.frame(0);
	await f.frame(100);
	assert.equal(f.root.text, 'A👩🏿‍🚀');
	const visible = f.get('line').firstChild;
	assert.equal(visible.childNodes.length, 1);
	assert.match(visible.firstChild.attrs.class, /vc-accent/);
	assert.equal(f.get('line').attrs['aria-label'], 'A👩🏿‍🚀<img/>{{coins}}');
	f.line(runs, {skip:true});
	assert.match(visible.childNodes[1].attrs.class, /vc-emphasis/);
	assert.equal(visible.childNodes[1].firstChild.nodeType, 3);
	f.show('RichText', {id:'rich',text:runs});
	assert.equal(f.root.text, 'A👩🏿‍🚀<img/>{{coins}}');
	assert.equal(f.get('rich').attrs['aria-label'], f.root.text);
	assert.equal(f.api.pseudoLocalize('Ace {name} {{coins}}'), '[ÅÅçëë {name} {{coins}}]');
});

test('dialogue gates replies, blocks disabled choices and resets skip for repeated lines', async () => {
	const f = fixture();
	const picks = [];
	const line = {id:'conversation', speaker:'Mira', text:'Hold on', lineId:'intro',
		choices:[{id:'yes',label:'Yes'}, {id:'no',label:'No',disabled:true}], onSelect:v => picks.push(v)};
	f.show('Dialogue', line);
	assert.equal(f.get('conversation-yes'), undefined);
	await f.click('conversation-advance');
	await Promise.resolve();
	assert.equal(f.get('conversation-line').text, 'Hold on');
	await f.click('conversation-no');
	await f.click('conversation-yes');
	assert.deepEqual(picks, ['yes']);
	f.show('Dialogue', {...line,lineId:'again'});
	assert.equal(f.get('conversation-line').text, '');
	assert.equal(f.frames.size, 1);
	f.close();
	assert.equal(f.frames.size, 0);
});

test('subtitle windows support overlap, seek backwards, disabled sound cues and exclusive end times', () => {
	const f = fixture();
	const cues = [{id:'s',start:80,end:150,text:'Steps',sound:true},
		{id:'v',start:20,end:100,text:'Go',speaker:'Mira'}];
	const draw = (time,props) => f.show('Subtitles',{id:'subs', time, cues,...props});
	draw(80);
	assert.equal(f.root.text,'Mira / Go[Steps]');
	draw(100);
	assert.equal(f.root.text,'[Steps]');
	draw(150);
	assert.equal(f.root.text,'');
	draw(90,{sounds:false});
	assert.equal(f.root.text,'Mira / Go');
	draw(90,{limit:1});
	assert.equal(f.root.text,'[Steps]');
	draw(90,{enabled:false});
	assert.equal(f.root.text,'');
	assert.equal(f.frames.size,0);
});

test('state guards stop illegal transitions and two events in the same frame see current state', async () => {
	const f = fixture();
	let allowed = false, send;
	const changes = [];
	const states = {idle:{go:{to:'run',when:()=>allowed},bad:'missing'}, run:{finish:'done'},done:{}};
	f.show('StateMachine',{initial:'idle',states,onTransition:(...args)=>changes.push(args)}, (state,dispatch) => {
		send=dispatch;
		return state;
	});
	assert.equal(send('go'),false);
	assert.equal(send('__proto__'),false);
	assert.equal(send('bad'),false);
	allowed=true;
	assert.equal(send('go'),true);
	assert.equal(send('go'),false);
	assert.equal(send('finish'),true);
	await Promise.resolve();
	assert.equal(f.root.text,'done');
	assert.deepEqual(changes,[['idle','go','run'],['run','finish','done']]);
});

test('a timeline respects pauses and delays, crosses zero-duration steps and completes once', async () => {
	const f = fixture();
	const events = [];
	const draw = overrides => f.show('Timeline',{steps:[
		{id:'rise',to:10,duration:100}, {id:'jump',to:11,duration:0,delay:50},
		{id:'land',to:1,duration:100,easing:'smooth'},
	], onStep:name=>events.push(name),onComplete:()=>events.push('end'),...overrides}, sample=>String(sample.value));
	draw();
	await f.frame(10);
	await f.frame(60);
	assert.equal(f.root.text,'5');
	draw({paused:true});
	assert.equal(f.frames.size,0);
	draw();
	await f.frame(1000);
	await f.frame(1075);
	assert.equal(f.root.text,'10');
	assert.deepEqual(events,['rise']);
	await f.frame(1150);
	assert.equal(f.root.text,'6');
	await f.frame(1800);
	draw({skip:true});
	assert.equal(f.frames.size,0);
	assert.equal(f.root.text,'1');
	assert.deepEqual(events,['rise','jump','land','end']);
});

test('spring retains velocity and its clock across continuous retargets, then rests', async () => {
	for (const damping of [.55,1,1.8]) {
		const f = fixture();
		const done = [];
		const draw = to => f.show('Spring',{from:0,to,damping,onRest:t=>done.push(t)}, String);
		for (let i=0; i<10; i++) { draw(10+i); await f.frame(16*i); }
		assert.ok(Number(f.root.text) > 1, 'a moving target still animates');
		await f.frame(20000);
		assert.deepEqual(done,[19]);
		assert.equal(f.root.text,'19');
		assert.equal(f.frames.size,0);
		draw(0);
		f.close();
		assert.equal(f.frames.size,0);
	}
});

test('player preferences reach existing children, bypass motion and clamp scale', async () => {
	const f = fixture();
	const spring = reducedMotion => f.show('Spring',{from:0,to:10},String,{reducedMotion,textScale:9,highContrast:true});
	spring(false);
	assert.equal(f.frames.size,1);
	spring(true);
	assert.equal(f.root.text,'10');
	assert.equal(f.frames.size,0);
	assert.equal(f.get('player').style.fontSize,'32dp');
	assert.match(f.get('player').attrs.class,/vc-contrast/);
	f.show('Typewriter',{id:'t',text:'Good morning'},undefined,{instantText:true});
	assert.equal(f.root.text,'Good morning');
	f.show('Typewriter',{id:'t',text:'Good evening'},undefined,{reducedMotion:true});
	assert.equal(f.root.text,'Good evening');
	const events = [];
	f.show('Timeline',{steps:[{id:'a',to:7,duration:500},{id:'b',to:12,duration:200}],
		onStep:id=>events.push(id)},sample=>String(sample.value),{reducedMotion:true});
	assert.equal(f.root.text,'12');
	assert.deepEqual(events,['a','b']);
	assert.equal(f.frames.size,0);
});

test('SVG components update a mounted view and reject injected attributes, XML and bad colours', () => {
	const f = fixture();
	function draw(name,props) {
		f.show(name,{id:'chart',label:'test',...props});
		const node = f.get('chart');
		assert.equal(node.attrs.role,'img');
		assert.doesNotMatch(node.innerRML,/NaN|Infinity|<image|href=|onload=/);
		return node.innerRML;
	}
	const empty = draw('ArcMeter',{value:1,max:0});
	const node = f.get('chart');
	const full = draw('ArcMeter',{value:150,max:100,color:'#fff" onload="a'});
	assert.equal(f.get('chart'),node);
	assert.equal((empty.match(/ A/g)??[]).length,2);
	assert.equal((full.match(/ A/g)??[]).length,4);
	assert.equal(node.attrs['aria-label'],'test 100 / 100');
	assert.notEqual(draw('DialGauge',{max:100,value:20}),draw('DialGauge',{max:100,value:55}));
	assert.equal(draw('VectorPath',{d:'M0 0"/><image href="x"/>',width:60,height:60}),'');
	assert.match(draw('VectorPath',{d:'M0 0L45 18Z',width:60,height:60}),/M0 0L45 18Z/);
	const trace=draw('LineGraph',{values:[0,1,null,30,20,NaN]});
	assert.equal((trace.match(/M/g)??[]).length,3);
	assert.match(draw('LineGraph',{values:[3,3,3]}),/M4,50L160,50L316,50/);
	assert.equal(draw('RadarChart',{axes:[]}), '');
	assert.match(draw('RadarChart',{axes:[1,2,3].map(n=>({label:'n',value:n,max:3}))}), /fill-opacity/);
});

test('player controls keep external state authoritative and block changes beyond a bound', async () => {
	const f = fixture();
	const changes=[];
	const settings = {id:'prefs',value:f.api.defaultPreferences,onChange:v=>changes.push(v)};
	f.show('PlayerSettings',settings);
	await f.click('prefs-highContrast');
	assert.equal(changes[0].highContrast,true);
	assert.equal(f.get('prefs-highContrast').attrs['aria-checked'],'false');
	f.show('PlayerSettings',{...settings,value:changes[0]});
	assert.equal(f.get('prefs-highContrast').attrs['aria-checked'],'true');
	await f.click('prefs-textScale-more');
	assert.equal(changes[1].textScale,1.25);
	f.show('Stepper',{id:'range',label:'Wind',value:.2,min:0,max:.3,step:.1,onChange:n=>changes.push(n)});
	await f.click('range-more');
	assert.equal(changes[2],.3);
	f.show('Stepper',{id:'range',label:'Wind',value:.3,min:0,max:.3,step:.1,onChange:()=>assert.fail()});
	await f.click('range-more');
	assert.equal(f.get('range-more').attrs.disabled,'true');
	f.show('Toggle',{id:'silent',label:'Silent',checked:true,disabled:true,onChange:()=>assert.fail()});
	await f.click('silent');
});

test('controlled navigation, hotbar charges and cooldown reject unavailable actions', async () => {
	const f = fixture();
	const actions=[];
	const items=[{id:'a',label:'A'},{id:'b',label:'B'},{id:'c',label:'C',disabled:true}];
	f.show('TabBar',{id:'pages',items,selected:'a',onSelect:v=>actions.push(v)});
	for (const item of items) await f.click('pages-'+item.id);
	assert.deepEqual(actions,['b']);
	f.show('Hotbar',{id:'use',items:[
		{id:'tea',label:'Tea',bindings:{keyboard:'E'},charges:0},
		{id:'food',label:'Food',bindings:{keyboard:'1'},remainingMs:1},
		{id:'lamp',label:'Lamp',bindings:{keyboard:'2'},charges:1},
	],onActivate:v=>actions.push(v)});
	assert.equal(f.get('use-food').attrs['aria-label'],'Food / 1s');
	for (const id of ['tea','food','lamp']) await f.click('use-'+id);
	assert.deepEqual(actions,['b','lamp']);
	assert.equal(f.get('use-lamp-prompt').attrs['aria-label'],'Lamp × 1, 2');
});

test('leaderboard uses competition ranks for ties, keeps the local player and preserves the source', () => {
	const f = fixture();
	const entries=[7,10,9,10,NaN].map((value,i)=>({name:'P'+i,id:String(i),value}));
	f.show('Leaderboard',{id:'scores',entries,local:'0',limit:2});
	assert.equal(f.get('scores-3').attrs['aria-label'],'1, P3, 10');
	assert.equal(f.get('scores-0').attrs['aria-label'],'4, P0, 7');
	assert.equal(f.get('scores-2'),undefined);
	assert.equal(entries[0].value,7);
	assert.equal(f.get('scores-4'),undefined);
});

test('meter fractions are bounded even with malformed totals', () => {
	const f = fixture();
	f.show('SegmentedMeter',{id:'energy',label:'Battery',value:3,max:8,segments:4});
	const bars = f.get('energy').childNodes[1].childNodes;
	assert.deepEqual(bars.map(b=>b.firstChild.style.width),['100%','50%','0%','0%']);
	f.show('SegmentedMeter',{id:'energy',label:'Battery',value:3,max:0,segments:1e10});
	assert.equal(f.get('energy').childNodes[1].childNodes.length,100);
	assert.equal(f.get('energy').attrs['aria-valuenow'],'0');
	f.show('Meter',{id:'load',label:'Load',value:10,max:3});
	assert.equal(f.get('load').attrs['aria-valuenow'],'3');
});

test('inventory, objectives, notices and details share accessible action semantics', async () => {
	const f = fixture();
	const selected = [];
	f.show('InventoryGrid',{id:'bag',label:'Pack',selected:'tea',items:[{id:'tea',label:'Tea',count:3}],onSelect:id=>selected.push(id)});
	assert.equal(f.get('bag-tea').attrs['aria-pressed'],'true');
	await f.click('bag-tea');
	f.show('ObjectiveList',{id:'missions',label:'Mission',items:[{id:'1',label:'Ready',complete:true}]});
	assert.equal(f.get('missions').childNodes[1].attrs['aria-checked'],'true');
	f.show('ToastStack',{id:'alerts',messages:[{id:'a',text:'Missed'},{id:'b',text:'Visible'}],limit:1});
	assert.equal(f.root.text,'Visible');
	f.show('DetailPanel',{id:'detail',title:'Tea',action:{id:'drink',label:'Drink',onPress:()=>selected.push('drink')}},'Hot');
	await f.click('drink');
	f.show('ActionButton',{id:'stop',label:'Stop',disabled:true,onPress:()=>assert.fail()});
	await f.click('stop');
	assert.deepEqual(selected,['tea','drink']);
});

function modelHost(models) {
	const listeners = new Set(), emitted = [];
	const host = {
		model:name=>({get:path=>path.replace(/\[(\d+)\]/g,'.$1').split('.').reduce((value,k)=>
			Array.isArray(value) && k==='size' ? value.length : value?.[k] ?? null,models[name])}),
		onModelChange:(name,fn)=>{listeners.add(fn);return ()=>listeners.delete(fn);},
		emit:(type,payload)=>emitted.push([type,{...payload}]),
	};
	return {host,listeners,emitted,async publish(){for (const fn of listeners) fn(); await Promise.resolve();}};
}

test('live player mappings pick the first bound slot and send guarded rebind requests', async () => {
	const base = {Action:'Use',Device:'keyboard',Hardware:'desk',Slot:0,Key:'F',DefaultKey:'E',ProfileId:'alex'};
	const rows = [{...base,Slot:1,Key:'Z'}, {...base,Hardware:'other',Key:'Y'}, base];
	const source = modelHost({controls:{Bindings:rows}});
	const f = fixture(source.host);
	const props = {id:'press',label:'Use',action:'USE',hardware:'DESK'};
	f.show('InputPrompt',{...props,keys:{F:{key:'F',caption:'Fn'}}});
	assert.equal(f.root.text,'FnUse');
	base.Key='';
	await source.publish();
	assert.equal(f.root.text,'ZUse');
	f.show('InputPrompt',{...props,slot:0,unbound:'None',bindings:{keyboard:'X'}});
	assert.equal(f.root.text,'NoneUse');
	base.Key='Q';
	await source.publish();
	assert.equal(f.root.text,'QUse');
	f.show('RebindButton',{...props});
	await f.click('press');
	assert.deepEqual(source.emitted,[['rebind',{action:'Use',key:'E',slot:0,hardware:'desk',profile:'alex',previous:'Q'}]]);
	f.show('RebindButton',{...props,targetKey:''});
	await f.click('press');
	assert.equal(source.emitted.length,1);
	f.close();
	assert.equal(source.listeners.size,0);
});

test('world markers handle hidden targets, invalid frames, view scaling, angles and subscription release', async () => {
	const item = {Id:'peak',Label:'Peak',X:50,Y:80,Visible:true,Offscreen:true,Behind:true,Angle:135,Distance:182.8};
	const frame = {Width:200,Height:100,Markers:[item]};
	const source = modelHost({markers:frame});
	const f = fixture(source.host);
	f.show('WorldMarkers',{id:'overlay'});
	const marker=f.get('overlay-peak');
	assert.equal(marker.style.left,'25%');
	assert.equal(marker.style.top,'80%');
	assert.equal(marker.firstChild.style.transform,'rotate(135deg)');
	assert.equal(marker.attrs['aria-label'],'Peak, 183 m');
	f.show('WorldMarkers',{id:'overlay',showBehind:false});
	assert.equal(f.root.text,'');
	item.Behind=false; item.X=500;
	await source.publish();
	assert.equal(f.get('overlay-peak').style.left,'100%');
	item.Visible=false;
	await source.publish();
	assert.equal(f.root.text,'');
	frame.Width=0;
	await source.publish();
	assert.equal(f.get('overlay'), undefined);
	f.close();
	assert.equal(source.listeners.size,0);
});

test('10,000 rows mount only the visible subset and keep a valid range on shrink', async () => {
	const f = fixture();
	const rendered = [];
	const intervals = [];
	const list = (overrides = {}) => f.show('VirtualList', {
		id:'rows',label:'Log',count:10000,height:400,rowHeight:40,overscan:2,
		onRange:r=>intervals.push(r), ...overrides,
	}, i => { rendered.push(i); return 'Site ' + i; });
	list();
	assert.equal(rendered.length,12);
	assert.equal(f.get('rows').firstChild.style.height,'400000px');
	assert.equal(f.get('rows-12'),undefined);
	await f.frame(0);
	await f.frame(16);
	const viewport = f.get('rows');
	viewport.scrollTop=12015;
	viewport.event('scroll');
	await Promise.resolve();
	assert.equal(viewport.firstChild.childNodes.length,15);
	assert.equal(f.get('rows-298').text,'Site 298');
	assert.equal(f.get('rows-297'),undefined);
	assert.equal(intervals.at(-1).firstVisible,300);
	list({scrollToIndex:9999});
	await Promise.resolve();
	assert.equal(viewport.scrollTop,399600);
	assert.equal(viewport.firstChild.childNodes.length,12);
	assert.equal(f.get('rows-9999').attrs['aria-posinset'],'10000');
	assert.equal(f.get('rows-0'),undefined);
	list({count:3,scrollToIndex:9999});
	assert.equal(f.get('rows-2').text,'Site 2');
	assert.equal(viewport.scrollTop,0);
	list({count:0});
	assert.equal(viewport.firstChild.childNodes.length,0);
	assert.equal(intervals.at(-1).lastVisible,-1);
	f.close();
	assert.equal(f.frames.size,0);
});

test('virtual grid keeps partial final row, accepts End and cancels pending focus on unmount', async () => {
	const f=fixture(), picked=[];
	f.show('VirtualGrid',{id:'grid',label:'Pack',count:10000,height:480,rowHeight:120,columns:6,
		onSelect:i=>picked.push(i)}, String);
	const grid=f.get('grid');
	assert.equal(grid.firstChild.childNodes.length,36);
	const key=(i,keyIdentifier)=>grid.event('keydown',{target:f.get('grid-'+i),keyIdentifier});
	assert.equal(key(0,88).stopped,true);
	await Promise.resolve();
	await f.frame(10);
	await f.frame(30);
	assert.equal(f.root.focused?.attrs.id,'grid-9999');
	assert.equal(grid.firstChild.childNodes.length,34);
	assert.equal(f.get('grid-10000'),undefined);
	assert.equal(key(9999,92).stopped,false);
	assert.equal(key(9999,91).stopped,true);
	assert.equal(f.root.focused?.attrs.id,'grid-9993');
	await f.click('grid-9993');
	assert.deepEqual(picked,[9993]);
	key(9993,89);
	f.close();
	assert.equal(f.frames.size,0);
});

test('directional focus skips disabled targets, follows explicit links and terminates cycles', async () => {
	const f=fixture(), {h}=f.api;
	const ids=['a','b','blocked','c'];
	f.show('FocusGroup',{id:'nav',ids,columns:4,initial:'a',wrap:true,
		links:{a:{down:'c',up:'b'},b:{up:'a'}}}, ids.map(id=>h('button',{id,disabled:id==='b','aria-disabled':id==='blocked'},id)));
	await f.frame(0);
	await f.frame(16);
	const move=keyIdentifier=>f.get('nav').event('keydown',{target:f.root.focused,keyIdentifier});
	assert.equal(f.root.focused.attrs.id,'a');
	assert.equal(move(92).stopped,true);
	assert.equal(f.root.focused.attrs.id,'c');
	move(92);
	assert.equal(f.root.focused.attrs.id,'a');
	assert.equal(move(91).stopped,false);
	move(93);
	assert.equal(f.root.focused.attrs.id,'c');
});

test('router keeps the screen mounted, traps modal Tab and restores the actual invoking control', async () => {
	const f=fixture(), {h}=f.api;
	let router;
	const screens={
		map:{focus:'first',render:r=>{router=r; return h('div',null,h('button',{id:'first'}),h('button',{id:'second'}));}},
		confirm:{focus:'accept',modal:true,render:()=>h('div',null,h('button',{id:'accept'}),h('button',{id:'cancel'}))},
	};
	f.show('ScreenRouter',{id:'router',initial:'map',screens});
	await f.frame(0); await f.frame(16);
	assert.equal(f.root.focused.attrs.id,'first');
	const second=f.get('second');
	second.focus();
	assert.equal(router.push('__proto__'),false);
	assert.equal(router.push('confirm'),true);
	assert.equal(router.push('confirm'),false);
	await Promise.resolve();
	await f.frame(32); await f.frame(48);
	assert.equal(f.root.focused.attrs.id,'accept');
	assert.equal(f.get('router-map').attrs['aria-hidden'],'true');
	assert.equal(f.get('router-confirm').attrs['aria-modal'],'true');
	let key=f.get('router').event('keydown',{target:f.root.focused,keyIdentifier:70,shiftKey:true});
	assert.equal(key.stopped,true);
	assert.equal(f.root.focused.attrs.id,'cancel');
	assert.equal(f.get('router').event('vacuusback').stopped,true);
	await Promise.resolve();
	await f.frame(64); await f.frame(80);
	assert.equal(f.root.focused,second);
	assert.equal(f.get('router-confirm'),undefined);
	assert.equal(f.get('router').event('vacuusback').stopped,false);
	router.push('confirm');
	await Promise.resolve();
	f.close();
	assert.equal(f.frames.size,0);
});

test('moveStack splits, merges and swaps atomically with capacity and slot type checks', () => {
	const {moveStack}=fixture().api;
	const stone={item:'stone',label:'Stone',count:6,max:8};
	const oil={item:'oil',label:'Oil',count:2,max:8};
	const slots=[{id:'a',label:'A',stack:stone},{id:'b',label:'B'}];
	const move=(list,amount)=>moveStack(list,{from:'a',to:'b',amount});
	const split=move(slots,3);
	assert.equal(split.kind,'split');
	assert.deepEqual(split.slots.map(s=>s.stack.count),[3,3]);
	const merge=move(split.slots);
	assert.equal(merge.kind,'merge');
	assert.equal(merge.slots[0].stack,undefined);
	assert.equal(merge.slots[1].stack.count,6);
	const pair=[slots[0],{...slots[1],stack:oil}];
	const swap=move(pair);
	assert.equal(swap.kind,'swap');
	assert.equal(swap.slots[0].stack.item,'oil');
	assert.equal(move(pair,2).reason,'type');
	assert.equal(move([{...slots[0],accepts:['stone']},pair[1]]).reason,'type');
	assert.equal(move([slots[0],{...slots[1],stack:stone}]).reason,'full');
	assert.equal(move([slots[0],{...slots[1],locked:true}]).reason,'locked');
	assert.equal(move([slots[0],{...slots[1],accepts:['oil']}]).reason,'type');
	for (const amount of [0,-1,.1,7,NaN]) assert.equal(move(slots,amount).reason,'quantity');
	assert.equal(slots[0].stack.count,6);
	assert.equal(slots[1].stack,undefined);
});

test('drag never commits before dragend, aborts on a miss and refuses stale source counts', async () => {
	const f=fixture(), moves=[], rejects=[];
	const draw=count=>f.show('InventorySlots',{id:'bag',quantity:'half',
		slots:[{id:'a',label:'A',stack:{item:'stone',label:'Stone',count,max:12}},{id:'b',label:'B'}],
		onChange:(next,move)=>moves.push(move),onReject:reason=>rejects.push(reason)});
	draw(7);
	const source=f.get('bag-a').childNodes[1], destination=f.get('bag-b');
	source.event('dragstart');
	source.event('dragend');
	assert.equal(moves.length,0);
	source.event('dragstart');
	destination.event('dragover');
	await Promise.resolve();
	assert.match(destination.attrs.class,/vc-drop/);
	destination.event('dragdrop');
	assert.equal(moves.length,0);
	source.event('dragend');
	assert.equal(moves[0].amount,4);
	source.event('dragstart');
	draw(6);
	destination.event('dragdrop');
	source.event('dragend');
	assert.deepEqual(rejects,['stale']);
	await Promise.resolve();
	assert.equal(moves.length,1);
	await f.click('bag-a'); await f.click('bag-b');
	assert.equal(moves[1].amount,3);
});

test('safe areas combine host insets, dynamic resize, breakpoints, aspect cap and tokens', async () => {
	const host={view:{width:2560,height:1080,safeArea:{left:60,right:20,top:40,bottom:40}}};
	const f=fixture(host);
	const settings={id:'canvas',maxAspect:2,tokens:{accent:'#22f'}};
	f.show('SafeArea',settings,layout=>String(layout.width));
	const node=f.get('canvas');
	assert.equal(node.style.left,'300px');
	assert.equal(node.style.top,'40px');
	assert.equal(node.style.width,'2000px');
	assert.equal(node.style.height,'1000px');
	assert.equal(node.style['--vc-accent'],'#22f');
	assert.match(node.attrs.class,/vc-ultrawide/);
	host.view={width:800,height:640,safeArea:{top:80}};
	f.listeners.get('resize')();
	await Promise.resolve();
	assert.match(node.attrs.class,/vc-compact/);
	assert.equal(node.style.height,'560px');
	assert.equal(node.text,'800');
	f.show('SafeArea',{...settings,view:{width:800,height:440},insets:{left:-20,right:950}},'X');
	assert.equal(node.style.width,'0px');
	assert.equal(f.listeners.size,0);
	f.show('SafeArea',settings,'Y',{highContrast:true});
	assert.equal(f.get('canvas').style['--vc-accent'],'#ff0');
	f.close();
	assert.equal(f.listeners.size,0);
});

test('shared transitions preserve their subtree, reverse from the current frame and bypass reduced motion', async () => {
	const f=fixture();
	const draw=(x,reduce=false)=>f.show('SharedElement',{id:'hero',bounds:{left:x,top:10,width:50+x,height:80},duration:100},
		f.api.h('div',{id:'art'}),{reducedMotion:reduce});
	draw(0);
	const art=f.get('art');
	draw(200);
	await f.frame(0); await f.frame(50);
	assert.equal(f.get('hero').style.left,'100px');
	assert.equal(f.get('hero').style.width,'150px');
	draw(0);
	await f.frame(60); await f.frame(110);
	assert.equal(f.get('hero').style.left,'50px');
	assert.equal(f.get('art'),art);
	draw(200,true);
	assert.equal(f.get('hero').style.left,'200px');
	assert.equal(f.frames.size,0);
	draw(0);
	f.close();
	assert.equal(f.frames.size,0);
});

test('particle bursts are seeded, bounded, short-lived and honour player preferences', async () => {
	const f=fixture();
	let ended=0;
	const draw=(seed,reduce=false)=>f.show('ParticleBurst',{id:'burst',count:9999,duration:500,seed,onComplete:()=>ended++},
		undefined,{reducedMotion:reduce});
	draw(9);
	assert.equal(f.get('burst').childNodes.length,96);
	const a=f.get('burst').firstChild.style.transform;
	await f.frame(0); await f.frame(200);
	assert.notEqual(f.get('burst').firstChild.style.left,'0px');
	await f.frame(800);
	assert.equal(f.get('burst'),undefined);
	assert.equal(ended,1);
	assert.equal(f.frames.size,0);
	draw(8);
	assert.notEqual(f.get('burst').firstChild.style.transform,a);
	draw(9);
	assert.equal(f.get('burst').firstChild.style.transform,a);
	draw(10,true);
	assert.equal(f.get('burst'),undefined);
	assert.equal(f.frames.size,0);
});

test('minimap and tactical map share projection, clamp zoom and pan in local coordinates', async () => {
	const f=fixture(), changes=[], picks=[];
	const props={id:'map',label:'Map',image:'tiles.svg',width:400,height:200,worldWidth:800,worldHeight:400,
		camera:{x:400,y:200,zoom:2}, pins:[{id:'p',label:'Peak',x:420,y:205},{id:'off',label:'Cliff',x:32,y:0},
			{id:'x',label:'Hidden',x:400,y:200,hidden:true}]};
	f.show('MiniMap',props);
	assert.equal(f.get('map-p').style.left,'220px');
	assert.equal(f.get('map-p').style.top,'105px');
	assert.equal(f.get('map-off'),undefined);
	assert.equal(f.get('map-x'),undefined);
	assert.equal(f.get('map-in'),undefined);
	f.show('TacticalMap',{...props,onChange:cam=>changes.push({...cam}),onSelect:id=>picks.push(id),pointerScale:2});
	await f.click('map-p');
	assert.deepEqual(picks,['p']);
	const node=f.get('map');
	node.event('mousedown',{button:0,mouseX:150,mouseY:50});
	node.event('mousemove',{mouseX:190,mouseY:40});
	node.event('mouseup');
	node.event('mousemove',{mouseX:300,mouseY:40});
	assert.deepEqual(changes,[{x:380,y:205,zoom:2}]);
	node.event('mousescroll',{params:{wheel_delta_y:-1}});
	assert.equal(changes.at(-1).zoom,2.5);
	node.event('keydown',{keyIdentifier:92});
	assert.equal(changes.at(-1).x,480);
	await f.click('map-in');
	assert.equal(changes.at(-1).zoom,4);
	const projection=f.api.mapProjection(props,{x:-100,y:10000,zoom:90});
	assert.equal(projection.camera.zoom,8);
	assert.equal(projection.camera.x,50);
	assert.equal(projection.camera.y,375);
});

test('skill unlocks require every parent and an affordable cost, with no silent point spend', async () => {
	const f=fixture(), earned=[], inspected=[];
	const skills=[{id:'a',label:'A',x:30,y:20,cost:1},{id:'b',label:'B',x:80,y:60,cost:1},
		{id:'c',label:'C',x:150,y:80,cost:2,requires:['a','b']}];
	const draw=(owned,points)=>f.show('SkillTree',{id:'tree',width:200,height:200,skills,owned,points,
		onUnlock:(id,cost)=>earned.push([id,cost]),onInspect:(id,state)=>inspected.push(state)});
	draw(['a'],3);
	await f.click('tree-c');
	assert.match(f.get('tree-links').innerRML,/M80 60L150 80/);
	draw(['a','b'],1);
	await f.click('tree-c');
	draw(['a','b'],2);
	await f.click('tree-c');
	draw(['a','b','c'],2);
	await f.click('tree-c');
	assert.deepEqual(earned,[['c',2]]);
	assert.deepEqual(inspected,['locked','unaffordable','owned']);
});

test('removing a drag source without dragend releases the next keyboard selection', async () => {
	const f=fixture(), failures=[], transfers=[];
	const stack={item:'coin',label:'Coin',count:3,max:9};
	const draw=active=>f.show('InventorySlots',{id:'belt',
		slots:[{id:'a',label:'A',stack:active ? stack : undefined},{id:'b',label:'B',stack}],
		onChange:(_,move)=>transfers.push(move.from),onReject:r=>failures.push(r)});
	draw(true);
	f.get('belt-a').childNodes[1].event('dragstart');
	await Promise.resolve();
	draw(false);
	await Promise.resolve();
	assert.deepEqual(failures,['stale']);
	await f.click('belt-b');
	assert.equal(f.get('belt').firstChild.event('vacuusback').stopped,true);
	await Promise.resolve();
	await f.click('belt-b'); await f.click('belt-a');
	assert.deepEqual(transfers,['b']);
});

test('radial wheel tracks stick angle, dead zone, disabled items and same-frame keys', async () => {
	const f = fixture();
	const picked = [];
	const items = ['up','east','south','west'].map(id => ({id, label:id, disabled:id === 'east'}));
	const draw = stick => f.show('RadialMenu',{id:'wheel',size:510,items,stick,
		onSelect:id=>picked.push(id),onCancel:()=>picked.push('cancel')});
	draw();
	await f.frame(0);
	await f.frame(16);
	const wheel = f.get('wheel');
	assert.equal(f.root.focused,wheel);
	const press = keyIdentifier => wheel.event('keydown',{keyIdentifier});
	assert.equal(press(92).stopped,true);
	press(72);
	draw({x:-1,y:0});
	await Promise.resolve();
	assert.match(f.get('wheel-west').attrs.class,/vc-selected/);
	draw({x:.1,y:.1});
	press(72);
	await f.click('wheel-east');
	press(81);
	assert.equal(wheel.event('vacuusback').stopped,true);
	assert.deepEqual(picked,['south','west','cancel','cancel']);
	assert.equal(f.api.radialIndex(8,1,-1),1);
	assert.equal(f.api.radialIndex(8,-1,-1),7);
	assert.equal(f.api.radialIndex(8,NaN,1),-1);
	assert.equal(f.api.radialIndex(0,0,1),-1);
	f.close();
	assert.equal(f.frames.size,0);
});

test('projected wheel coordinates select the annulus and cancel in the hub', async () => {
	const f = fixture();
	const picked = [];
	f.show('RadialMenu',{id:'wheel',size:400,pointerScale:.6,autoFocus:false,
		items:['N','E','S','W'].map(id=>({id,label:id})),
		onSelect:id=>picked.push(id),onCancel:()=>picked.push('cancel')});
	const wheel = f.get('wheel');
	wheel.getBoundingClientRect = () => ({left:150,top:75,width:400,height:400});
	wheel.event('mousemove',{mouseX:190,mouseY:275});
	await Promise.resolve();
	assert.match(f.get('wheel-W').attrs.class,/vc-selected/);
	wheel.event('click',{mouseX:350,mouseY:90});
	wheel.event('click',{mouseX:150,mouseY:75});
	wheel.event('click',{mouseX:350,mouseY:275});
	assert.deepEqual(picked,['N','cancel']);
	assert.equal(f.frames.size,0);
});

test('comparison clamps bars but keeps signed changes, inverse stats and invalid ranges distinct', () => {
	const f = fixture();
	f.show('StatComparison',{id:'stats',rows:[
		{id:'power',label:'Power',base:12,max:100,value:120},
		{id:'time',label:'Time',base:.3,max:1,value:.1,lowerIsBetter:true,unit:' s'},
		{id:'temp',label:'Temp',base:7,min:-10,max:10,value:-3},
		{id:'bad',label:'Bad',base:0,max:0,value:Infinity},
	]});
	assert.match(f.get('stats-power').attrs['aria-label'],/120, \+108/);
	assert.equal(f.get('stats-power').childNodes[1].childNodes[1].style.width,'88%');
	assert.match(f.get('stats-time').attrs.class,/vc-gain/);
	assert.match(f.get('stats-time').text,/-0.2 s/);
	assert.match(f.get('stats-temp').attrs.class,/vc-loss/);
	assert.equal(f.get('stats-bad').text,'Bad—');
});

function pack() {
	return {columns:4,rows:3,slots:[{id:'body',label:'Body'}],
		items:[
			{id:'shell',label:'Shell',slot:'body',shape:[[0,0],[0,1],[1,1]],
				stats:[{id:'warmth',label:'Warmth',value:52,max:100}]},
			{id:'coat',label:'Coat',slot:'body',shape:[[0,0],[1,0]],
				stats:[{id:'warmth',label:'Warmth',value:42,max:100}]},
			{id:'gem',label:'Gem',shape:[[0,0]]},
		], placements:[{id:'shell',x:0,y:0},{id:'coat',slot:'body'},{id:'gem',x:1,y:0}]};
}

test('packing accepts holes, rotates arbitrary offsets and validates the whole equipment swap', () => {
	const {placeItem,rotateShape,compareItems} = fixture().api;
	const layout = pack();
	const before = JSON.stringify(layout);
	const shape = [[-3,4],[-3,5],[-2,5]];
	for (const [angle,expected] of [
		[0,[[0,0],[0,1],[1,1]]], [90,[[1,0],[0,0],[0,1]]],
		[180,[[1,1],[1,0],[0,0]]], [270,[[0,1],[1,1],[1,0]]],
	]) assert.deepEqual(Array.from(rotateShape(shape,angle),c=>[...c]),expected);
	for (const target of [
		{id:'shell',x:3,y:0}, {id:'shell',x:-1,y:1}, {id:'shell',x:0,y:1.5},
	]) assert.equal(placeItem(layout,target).reason,'bounds');
	assert.equal(placeItem(layout,{id:'shell',x:0,y:0}).ok,true);
	assert.equal(placeItem(layout,{id:'shell',x:0,y:0,rotation:90}).reason,'occupied');
	assert.equal(placeItem(layout,{id:'shell',slot:'body'}).reason,'occupied');
	assert.equal(placeItem(layout,{id:'gem',slot:'body'}).reason,'slot');
	assert.equal(placeItem(layout,{id:'missing',x:2,y:2}).reason,'missing');
	assert.equal(placeItem(layout,{id:'shell',x:1,y:1,rotation:1}).reason,'shape');
	assert.equal(rotateShape([[0,0],[0,0]]).length,0);
	assert.equal(placeItem({...layout,items:layout.items.concat(layout.items[0])},{id:'shell',x:0,y:0}).reason,'duplicate');
	assert.equal(JSON.stringify(layout),before);
	const moved = placeItem(layout,{id:'gem',x:3,y:2});
	const equipped = placeItem({...layout,placements:moved.placements},{id:'shell',slot:'body'});
	assert.equal(equipped.ok,true);
	assert.equal(equipped.placements[1].id,'coat');
	assert.equal(equipped.placements[1].x,0);
	assert.equal(equipped.placements[1].y,0);
	assert.equal(compareItems(...layout.items)[0].base,42);
	assert.equal(JSON.stringify(layout),before);
});

test('inventory rotates around the held square, previews all cells, cancels and rejects stale drag sources', async () => {
	const f = fixture();
	const layout = pack();
	const results = [], failures = [], comparisons = [];
	const draw = props => f.show('GridInventory',{id:'bag',...layout,...props,
		onChange:(positions,target)=>results.push(target),onReject:r=>failures.push(r),
		onCompare:(item,old)=>comparisons.push([item.id,old.id])});
	draw();
	await f.click('bag-cell-5');
	assert.match(f.get('bag-compare-warmth').text,/\+10/);
	assert.deepEqual(comparisons,[['shell','coat']]);
	const box = f.get('bag').firstChild;
	assert.equal(box.event('keydown',{keyIdentifier:29}).stopped,true);
	f.get('bag-cell-10').event('focus');
	await Promise.resolve();
	for (const index of [6,7,10]) assert.match(f.get('bag-cell-'+index).attrs.class,/vc-drop/);
	await f.click('bag-cell-10');
	assert.equal(results[0].x,2);
	assert.equal(results[0].y,1);
	assert.equal(results[0].rotation,90);
	await f.click('bag-cell-0');
	await f.click('bag-slot-body');
	assert.deepEqual(failures,['occupied']);
	await f.click('bag-cell-0');
	assert.equal(box.event('vacuusback').stopped,true);
	await Promise.resolve();
	assert.equal(f.get('bag-cancel'),undefined);
	const source = f.get('bag-cell-0').firstChild;
	source.event('dragstart');
	await Promise.resolve();
	f.get('bag-cell-6').event('dragdrop');
	assert.equal(results.length,1);
	draw({placements:layout.placements.slice(1)});
	await Promise.resolve();
	source.event('dragend');
	assert.deepEqual(failures,['occupied','stale']);
	assert.equal(results.length,1);
	assert.equal(f.get('bag-cancel'),undefined);
});

test('interactive runs isolate markup, tooltip focus and whole-grapheme effects including cross-run joins', async () => {
	const f = fixture();
	const links = [];
	const text = [{icon:'icon.svg',alt:'Radio'}, {text:'e',effect:'wave'}, '\u0301', '',
		{text:'👩🏿‍🚀!',effect:'pulse'}, {text:'{{quest}}',link:'map',tooltip:'<button>Route</button>'}];
	const props = {id:'rich',text,onLink:key=>links.push(key)};
	f.show('RichText',props);
	assert.equal(f.get('rich').attrs['aria-label'],'Radioé👩🏿‍🚀!{{quest}}');
	assert.equal(f.get('rich-run-0').firstChild.attrs.src,'icon.svg');
	assert.equal(f.get('rich-run-1').firstChild.text,'é');
	assert.equal(f.get('rich-run-4').childNodes.length,2);
	assert.equal(f.get('rich-run-4').firstChild.text,'👩🏿‍🚀');
	assert.match(f.get('rich-run-4').firstChild.style.animation,/vc-pulse/);
	const action = f.get('rich-run-5');
	action.event('focus');
	await Promise.resolve();
	assert.equal(f.get('rich-run-5-tip').firstChild.nodeType,3);
	assert.equal(f.get('rich-run-5-tip').text,'<button>Route</button>');
	assert.equal(action.event('keydown',{keyIdentifier:81}).stopped,true);
	await Promise.resolve();
	assert.equal(f.get('rich-run-5-tip'),undefined);
	await f.click('rich-run-5');
	assert.deepEqual(links,['map']);
	f.show('RichText',props,undefined,{reducedMotion:true});
	assert.equal(f.get('rich-run-4').firstChild.nodeType,3);
	assert.equal(f.get('rich-run-4').text,'👩🏿‍🚀!');
	f.line(text);
	await f.frame(0);
	assert.equal(f.get('line').firstChild.firstChild.firstChild.attrs.src,'icon.svg');
	assert.equal(f.get('line').attrs['aria-label'],'Radioé👩🏿‍🚀!{{quest}}');
	await f.frame(100);
	assert.equal(f.get('line').text,'é');
});

test('dialogue visits loops, restarts voice, bounds history and advances only once per reply', async () => {
	const f = fixture();
	const events = [], updates = [];
	const nodes = {
		intro:{speaker:'Mira',text:['Ready ',{icon:'snow.svg',alt:'snow'}],portrait:'mira.svg',voice:'greeting',
			choices:[{id:'locked',label:'No',disabled:true},{id:'again',label:'Repeat',next:'intro'},
				{id:'go',label:'Yes',next:'trail'}]},
		trail:{speaker:'Ken',text:'Up we go',voice:'climb',next:'finish'},
		finish:{speaker:'Mira',text:'Made it'},
	};
	const draw = props => f.show('BranchingDialogue',{id:'story',start:'intro',instant:true,nodes,
		showHistory:true,historyLimit:2,onHistory:entries=>updates.push(entries),
		onVoiceStart:cue=>events.push('play '+cue),onVoiceStop:cue=>events.push('stop '+cue),
		onEnd:entries=>events.push('end '+entries.length),...props});
	draw();
	await f.frame(0);
	await f.frame(16);
	await f.frame(32);
	assert.equal(f.root.focused.id,'story-again');
	assert.equal(f.get('story').firstChild.attrs.src,'mira.svg');
	await f.click('story-locked');
	const again = f.get('story-again');
	again.click();
	again.click();
	await Promise.resolve();
	await Promise.resolve();
	assert.equal(updates.length,1);
	assert.equal(updates[0][0].text,'Ready snow');
	assert.equal(updates[0][0].reply,'Repeat');
	assert.deepEqual(events,['play greeting','stop greeting','play greeting']);
	draw({nodes:{...nodes}});
	assert.equal(events.length,3);
	await f.click('story-go');
	await Promise.resolve();
	assert.equal(f.get('story-line').text,'Up we go');
	await f.click('story-advance');
	await Promise.resolve();
	assert.equal(f.get('story-line').text,'Made it');
	assert.doesNotMatch(f.get('story-history').text,/Repeat/);
	await f.click('story-advance');
	assert.equal(f.get('story'),undefined);
	assert.deepEqual(events,['play greeting','stop greeting','play greeting','stop greeting','play climb','stop climb','end 2']);
	assert.equal(updates.length,4);
	assert.deepEqual(Array.from(updates.at(-1),entry=>entry.id),['trail','finish']);
	draw({start:'trail'});
	f.close();
	assert.deepEqual(events.slice(-2),['play climb','stop climb']);
	assert.equal(f.frames.size,0);
});

test('branching dialogue rejects inherited node names and gates replies until reveal', async () => {
	const f = fixture();
	assert.throws(()=>f.show('BranchingDialogue',{id:'bad',nodes:{},start:'__proto__'}), /Undefined dialogue node/);
	const g = fixture();
	const result = [];
	g.show('BranchingDialogue',{id:'line',start:'a',historyLimit:0,nodes:{
		a:{speaker:'Mira',text:'Hello',choices:[{id:'ok',label:'Done'}]},
	},onEnd:entries=>result.push(entries.length)});
	assert.equal(g.get('line-ok'),undefined);
	await g.click('line-advance');
	await Promise.resolve();
	await g.click('line-ok');
	assert.deepEqual(result,[0]);
	assert.equal(g.frames.size,0);
});

test('parallel tracks share a clock, wait for the slowest child and reverse without jumping', async () => {
	const f = fixture();
	let sample;
	const events = [];
	const draw = props => f.show('Timeline',{initialValues:{height:20},steps:[
		{id:'open',duration:100,to:10},
		{id:'show',parallel:[
			{id:'fade',channel:'value',to:30,duration:200},
			{id:'height',to:40,delay:25,duration:50},
		]},
		{id:'exit',duration:100,to:0},
	],onStep:id=>events.push(id),onComplete:()=>events.push('end'),...props},s=>{sample=s;return String(s.value);});
	draw();
	await f.frame(0);
	await f.frame(150);
	assert.equal(sample.values.height,30);
	assert.equal(sample.value,15);
	assert.equal(sample.progress,.25);
	await f.frame(250);
	assert.equal(sample.values.height,40);
	assert.equal(sample.id,'show');
	assert.equal(sample.value,25);
	draw({reverse:true});
	assert.equal(sample.value,25);
	await f.frame(500);
	await f.frame(600);
	assert.equal(sample.values.height,30);
	assert.equal(sample.value,15);
	draw({reverse:true,skip:true});
	assert.equal(sample.values.height,20);
	assert.equal(sample.value,0);
	assert.deepEqual(events,['open','show','open','end']);
	draw({skip:true});
	assert.equal(sample.values.height,40);
	assert.equal(sample.value,0);
	assert.deepEqual(events.slice(-4),['open','show','exit','end']);
	draw({reverse:true});
	await f.frame(700);
	await f.frame(1200);
	assert.deepEqual(events.slice(-4),['exit','show','open','end']);
	assert.equal(f.frames.size,0);
});

test('interrupt freezes a sample, disarms stale frames and notifies once on replacement or unmount', async () => {
	const f = fixture();
	const interruptions = [];
	const draw = (id,props) => f.show('Timeline',{steps:[{id,duration:100,to:100}],
		onComplete:()=>assert.fail('cancelled sequences must not complete'),
		onInterrupt:s=>interruptions.push([s.id,s.value,s.interrupted]),...props},s=>String(s.value));
	draw('a');
	await f.frame(0);
	await f.frame(40);
	const pending = [...f.frames.values()][0];
	draw('a',{interrupt:true});
	assert.equal(f.frames.size,0);
	pending(5000);
	draw('a',{reverse:true,skip:true});
	assert.equal(f.root.text,'40');
	draw('b');
	await f.frame(10);
	await f.frame(70);
	draw('c');
	f.close();
	assert.deepEqual(interruptions,[['a',40,true],['b',60,true],['c',0,true]]);
	assert.equal(f.frames.size,0);
});

test('reversed spring tracks retrace the same pose, including jumps, and forbid simultaneous writers', async () => {
	const steps = [{id:'spring',easing:'spring',duration:100,to:10},{id:'jump',duration:0,to:18}];
	const f = fixture();
	f.show('Timeline',{steps},s=>String(s.value));
	await f.frame(0);
	await f.frame(30);
	const overshoot = Number(f.root.text);
	assert.ok(overshoot > 10);
	const g = fixture();
	g.show('Timeline',{steps,reverse:true},s=>String(s.value));
	assert.equal(g.root.text,'18');
	await g.frame(0);
	await g.frame(70);
	assert.equal(Number(g.root.text),overshoot);
	await g.frame(100);
	assert.equal(g.root.text,'0');
	assert.throws(()=>fixture().show('Timeline',{steps:[{id:'clash',parallel:[steps[0],steps[0]]}]},()=>''), /Duplicate timeline channel/);
	const h = fixture();
	h.show('Timeline',{steps, reverse:true},s=>String(s.value),{reducedMotion:true});
	assert.equal(h.root.text,'0');
	assert.equal(h.frames.size,0);
});

test('spring pauses retain velocity and exclude time spent off screen', async () => {
	const f = fixture();
	const rest = [];
	const draw = paused => f.show('Spring',{from:0,to:0,initialVelocity:100,paused,onRest:v=>rest.push(v)},String);
	draw(false);
	await f.frame(0);
	await f.frame(15);
	const held = Number(f.root.text);
	assert.ok(held>0);
	draw(true);
	assert.equal(f.frames.size,0);
	draw(false);
	await f.frame(3000);
	assert.equal(Number(f.root.text),held);
	await f.frame(3010);
	assert.ok(Number(f.root.text)>held);
	await f.frame(6000);
	assert.deepEqual(rest,[0]);
});

test('all nonempty 3 by 3 footprints preserve the grabbed square through four turns', () => {
	const {rotateShape} = fixture().api;
	for (let mask=1; mask<512; mask++) {
		const shape = [];
		for (let i=0; i<9; i++) if (mask & (1<<i)) shape.push([i%3,Math.floor(i/3)]);
		let cells = rotateShape(shape);
		for (let turn=1; turn<=4; turn++) {
			cells = rotateShape(cells,90);
			assert.deepEqual(cells,rotateShape(shape,(turn*90)%360));
			assert.equal(new Set(cells.map(([x,y])=>y*3+x)).size,shape.length);
		}
	}
});

test('picking an item before starting the drag retains its rotation and rejects a changed shape', async () => {
	const f = fixture();
	const layout = pack();
	const results = [], failures = [];
	const draw = () => f.show('GridInventory',{id:'pack',...layout,onChange:(_,to)=>results.push(to),onReject:r=>failures.push(r)});
	draw();
	await f.click('pack-cell-5');
	await f.click('pack-rotate');
	const source = f.get('pack-cell-5').firstChild;
	source.event('dragstart');
	f.get('pack-cell-10').event('dragdrop');
	source.event('dragend');
	await Promise.resolve();
	assert.deepEqual({...results[0]},{id:'shell',rotation:90,x:2,y:1});
	await f.click('pack-cell-5');
	layout.items = layout.items.map(item => item.id === 'shell' ? {...item,shape:[[0,0],[0,1]]} : item);
	draw();
	await Promise.resolve();
	assert.deepEqual(failures,['stale']);
	assert.equal(f.get('pack-rotate'),undefined);
});

test('stat-only and inventory-only bundles omit unrelated text and animation implementations', () => {
	for (const name of ['StatComparison','GridInventory','RadialMenu']) {
		assert.doesNotMatch(bundle(name),/UNICODE LICENSE|Grapheme_Extend|vc-glyph|vc-dialogue|Duplicate timeline channel/);
	}
	assert.doesNotMatch(bundle('StatComparison'),/vc-radial|vc-pack-piece/);
});

test('voice cleanup stays paired with its original player across prop updates', async () => {
	const f = fixture();
	const calls = [];
	const draw = player => f.show('BranchingDialogue',{id:'line',start:'a',instant:true,
		nodes:{a:{speaker:'Mira',text:'Hi',voice:'greeting',next:'b'},b:{speaker:'Ken',text:'Hello',voice:'reply'}},
		onVoiceStart:cue=>calls.push([player,'start',cue]),onVoiceStop:cue=>calls.push([player,'stop',cue])});
	draw(1);
	await Promise.resolve();
	draw(2);
	await f.click('line-advance');
	f.close();
	assert.deepEqual(calls,[[1,'start','greeting'],[1,'stop','greeting'],[2,'start','reply'],[2,'stop','reply']]);
});

test('scene retarget keeps cover continuous, swaps once, discards stale RAF and chains at rest', async () => {
    const f=fixture();
    const events=[];
    const draw=(target,paused=false)=>f.show('SceneTransition',{
        id:'route',target,duration:200,paused,
        onInterrupt:name=>events.push('interrupt '+name),
        onSwap:name=>events.push('swap '+name),
        onRest:name=>events.push('rest '+name),
    },name=>f.api.h('div',{id:'visible'},name));
    draw('menu');
    assert.equal(f.frames.size,0);
    draw('crew');
    await f.frame(0);
    await f.frame(50);
    const alpha=()=>f.get('route-curtain')?.firstChild.style.opacity;
    assert.equal(alpha(),'0.5');
    assert.equal(f.get('visible').text,'menu');
    const stale=[...f.frames.values()][0];
    draw('map',true);
    stale(300);
    await f.frame(600);
    assert.equal(alpha(),'0.5');
    assert.equal(f.frames.size,0);
    draw('map');
    await f.frame(700);
    await f.frame(750);
    assert.equal(f.get('visible').text,'map');
    assert.equal(alpha(),'1');
    await f.frame(850);
    assert.equal(alpha(),undefined);
    assert.deepEqual(events,['interrupt crew','swap map','rest map']);
    draw('hud');
    await f.frame(900);
    await f.frame(950);
    draw('map');
    await f.frame(1000);
    await f.frame(1050);
    assert.equal(alpha(),undefined);
    assert.equal(f.get('visible').text,'map');
    assert.deepEqual(events.slice(3),['interrupt hud','rest map']);
    draw('goals');
    f.close();
    assert.equal(f.frames.size,0);
});

test('scene transitions can chain routes immediately and skip animation under reduced motion', async () => {
    const f=fixture();
    const log=[];
    const draw=(target,duration)=>f.show('SceneTransition',{
        id:'stage',target,duration,
        onSwap:name=>log.push('in '+name),
        onRest:name=>log.push('open '+name),
    },String,{reducedMotion:true});
    draw('first',1000);
    draw('second',1000);
    await Promise.resolve();
    assert.equal(f.root.text,'second');
    draw('third',0);
    await Promise.resolve();
    assert.equal(f.root.text,'third');
    assert.deepEqual(log,['in second','open second','in third','open third']);
    assert.equal(f.frames.size,0);
    const {advanceScene}=f.api;
    assert.equal(advanceScene({scene:'a',cover:.4},'b',10000,300).cover,0);
    assert.equal(advanceScene({scene:'a',cover:.4},'b',-100,300).cover,.4);
});

test('momentum rail projects flick speed, decays on hold, clamps edges and cancels an unfinished gesture', async () => {
    const f=fixture();
    const {railDestination}=f.api;
    assert.equal(railDestination(1,5,100,-18,-1200),3);
    assert.equal(railDestination(1,5,100,-18,0),1);
    assert.equal(railDestination(1,5,100,-1111,0),4);
    assert.equal(railDestination(1,5,100,1111,0),0);
    assert.equal(railDestination(1,0,100,0,0),-1);
    const picked=[];
    const draw=(reduce=false)=>f.show('MomentumRail',{
        id:'skins',index:1,items:['a','b','c','d'].map(id=>({id,label:id})),
        label:'Jacket',spacing:100,width:300,height:70,onChange:i=>picked.push(i),
    },undefined,{reducedMotion:reduce});
    draw();
    const rail=f.get('skins');
    async function flick(t,hold) {
        rail.event('mousedown',{button:0,mouseX:190});
        await f.frame(t);
        rail.event('mousemove',{mouseX:164});
        await f.frame(t+16);
        if(hold)await f.frame(t+1000);
        rail.event('mouseup');
        await f.click('skins-a');
        await f.frame(t+1100);
    }
    await flick(0,false);
    assert.deepEqual(picked,[2]);
    await flick(2000,true);
    assert.deepEqual(picked,[2]);
    draw(true);
    await flick(4000,false);
    assert.deepEqual(picked,[2]);
    assert.ok(rail.event('keydown',{keyIdentifier:90}).stopped);
    assert.ok(rail.event('mousescroll',{params:{wheel_delta_y:1}}).stopped);
    await f.click('skins-d');
    assert.deepEqual(picked,[2,0,2,3]);
    rail.event('mousedown',{button:0,mouseX:20});
    f.close();
    assert.equal(f.frames.size,0);
    assert.throws(()=>fixture().show('MomentumRail',{width:20,height:30,spacing:0}),/positive/);
});

test('exchange checks all costs and grants before changing balances, including unsafe quantities', () => {
    const {exchange}=fixture().api;
    const bag=Object.freeze({rope:3,cell:1,beacon:2});
    const recipe={cost:{rope:1,cell:1},grants:{beacon:1}};
    const made=exchange(bag,recipe,{beacon:3});
    assert.equal(made.ok,true);
    assert.deepEqual({...made.balance},{rope:2,cell:0,beacon:3});
    assert.equal(exchange(bag,recipe,{beacon:2}).reason,'capacity');
    assert.equal(exchange({...bag,cell:0},recipe).reason,'missing');
    for(const bad of [-1,.5,Infinity,NaN,'1',Number.MAX_SAFE_INTEGER+1]) {
        assert.equal(exchange(bag,{...recipe,cost:{rope:bad}}).reason,'invalid');
        assert.equal(exchange(bag,{...recipe,grants:{rope:bad}}).reason,'invalid');
    }
    assert.equal(exchange(bag,{...recipe,grants:{}}).reason,'invalid');
    assert.equal(exchange({...bag,beacon:Number.MAX_SAFE_INTEGER},recipe).reason,'invalid');
    assert.deepEqual(bag,{rope:3,cell:1,beacon:2});
});

test('party and trade controls forward the selected identity and an atomic trade proposal', async () => {
    const f=fixture();
    const picked=[];
    f.show('PartyRoster',{id:'seat',leader:'l',members:[
        {id:'l',name:'Lumi',role:'Pilot'},{id:'r',name:'Rio',role:'Engineer'},
    ],onLead:id=>picked.push(id)});
    assert.equal(f.get('seat-l').attrs['aria-pressed'],'true');
    assert.equal(f.get('seat-r').attrs['aria-label'],'Rio, Engineer');
    await f.click('seat-r');
    assert.deepEqual(picked,['r']);
    const offer={id:'cord',title:'Rope',icon:'rope.svg',action:'Buy',detail:'A spool',cost:{gold:3},grants:{rope:1}};
    const draw=gold=>f.show('TradePanel',{id:'shop',offers:[offer],balance:{gold},
        onTrade:(item,proposal)=>picked.push(item.id,proposal.ok?proposal.balance.gold:proposal.reason)});
    draw(1);
    assert.match(f.get('shop-cord').attrs.class,/vc-unavailable/);
    await f.click('shop-cord');
    draw(5);
    assert.doesNotMatch(f.get('shop-cord').attrs.class,/vc-unavailable/);
    await f.click('shop-cord');
    assert.deepEqual(picked,['r','cord','missing','cord',2]);
});

test('quests block early and repeat claims, save slots block empty loads and busy writes, forecast updates', async () => {
    const f=fixture();
    const events=[];
    const objective=(current,claimed)=>f.show('QuestBoard',{id:'goal',
        objectives:[{id:'a',title:'Collect',current,goal:3,claimed,reward:'Coins'}],onClaim:id=>events.push(id)});
    objective(1,false);
    await f.click('goal-a');
    objective(3,false);
    assert.match(f.get('goal-a').attrs.class,/vc-ready/);
    await f.click('goal-a');
    objective(3,true);
    await f.click('goal-a');
    assert.deepEqual(events,['a']);
    const slots=(occupied,busy)=>f.show('SaveSlots',{id:'slot',
        slots:[{id:'two',title:'Second',summary:'Peak',occupied,busy}],
        onRead:id=>events.push('load '+id),onWrite:id=>events.push('write '+id)});
    for(const [occupied,busy] of [[false,false],[true,true],[true,false]]) {
        slots(occupied,busy);
        await f.click('slot-two-write');
        await f.click('slot-two-read');
    }
    assert.deepEqual(events,['a','write two','write two','load two']);
    const weather=summary=>f.show('RouteConditions',{id:'forecast',
        forecast:{summary,icon:'sun.svg',temperature:'3C',wind:'20 mph',visibility:'6 km'}});
    weather('Snow');
    weather('Clear');
    assert.equal(f.get('forecast').attrs.role,'status');
    assert.match(f.get('forecast').text,/Clear.*20 mph.*6 km/);
});

test('material bindings sample once then push changed model values, with retry and cleanup', () => {
	const listeners = new Set(), writes = [];
	const values = { charge: 0.4, tint: [1, 0.5, 0, 1] };
	let accept = false;
	const {api, frames} = fixture({
		model: name => ({ get: key => values[key] }),
		onModelChange(name, cb) {
			assert.equal(name, 'hud');
			listeners.add(cb);
			return () => listeners.delete(cb);
		},
		setMaterialScalar(...args) { writes.push(args); return accept; },
		setMaterialVector(...args) { writes.push(args); return true; },
	});
	const notify = () => listeners.forEach(fn => fn());
	const power = api.bindMaterialParameter('hud', 'orb', 'Power', model => model.get('charge'));
	const tint = api.bindMaterialParameter('hud', 'orb', 'Tint', model => model.get('tint'));
	assert.deepEqual(writes, [['orb','Power',0.4], ['orb','Tint',1,0.5,0,1]]);
	accept = true;
	notify();
	notify();
	assert.deepEqual(writes.slice(2), [['orb','Power',0.4]]);
	values.charge = NaN;
	values.tint[2] = Infinity;
	notify();
	values.charge = null;
	notify();
	assert.equal(writes.length, 3);
	values.tint[2] = 2;
	values.charge = 0;
	notify();
	assert.deepEqual(writes.slice(3), [['orb','Power',0], ['orb','Tint',1,0.5,2,1]]);
	power();
	tint();
	assert.equal(listeners.size, 0);
	assert.equal(frames.size, 0);
});

test('motion buttons keep the target and restart particles without remounting the label', async () => {
	const f = fixture();
	let calls = 0;
	const draw = (reducedMotion,disabled=false) => f.show('MotionButton',{
		id:'equip',measureId:103,particles:'gold-sparks',origin:[.9,.25],onClick:()=>calls++,disabled,
	},f.api.h('div',{id:'title'},'Equip'),{reducedMotion});
	draw(false);
	const button = f.get('equip'), label = f.get('title');
	assert.equal(button.attrs['vacuus-measure'],'103');
	await f.click('equip');
	assert.equal(f.get('equip-sparks').childNodes.length,36);
	assert.equal(f.get('equip-sparks').parentNode.style.left,'90%');
	const first = f.get('equip-sparks').firstChild.style.transform;
	await f.frame(0);
	await f.frame(90);
	await f.click('equip');
	assert.notEqual(f.get('equip-sparks').firstChild.style.transform,first);
	assert.equal(f.get('title'),label);
	assert.equal(f.get('equip'),button);
	assert.equal(button.style.transform,undefined);
	draw(true);
	await f.click('equip');
	assert.equal(f.get('equip-sparks'),undefined);
	draw(false,true);
	await f.click('equip');
	assert.equal(calls,3);
	f.close();
	assert.equal(f.frames.size,0);
});

test('depth layers share perspective, reverse Z and release pointer tracking when motion is reduced', async () => {
	const f = fixture({view:{width:800,height:400}});
	const draw = reducedMotion => f.show('DepthStack',{id:'stack',perspective:1200,parallax:10},[
		f.api.h(f.api.Layer,{id:'back',depth:-100},'Back'),
		f.api.h(f.api.Layer,{id:'front',depth:120,facing:0},'Front')
	],{reducedMotion});
	draw(false);
	assert.match(f.get('back').style.transform,/perspective\(1200px\).*translateZ\(-100px\)/);
	assert.match(f.get('front').style.transform,/translateZ\(120px\)/);
	f.listeners.get('mousemove')({mouseX:800,mouseY:200});
	await Promise.resolve();
	await f.frame(0);
	await f.frame(700);
	assert.match(f.get('front').style.transform,/rotateY\(10deg\).*rotateY\(-10deg\)/);
	draw(true);
	assert.equal(f.listeners.has('mousemove'),false);
	assert.match(f.get('front').style.transform,/rotateY\(0deg\)/);
	f.close();
	assert.equal(f.frames.size,0);
});
