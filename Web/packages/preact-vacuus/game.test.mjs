// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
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

test('the public library exports 41 components and tree-shakes text out of a vector-only bundle', () => {
	const components = Object.keys(fixture().api).filter(key => /^[A-Z]/.test(key));
	assert.equal(components.length, 41, components.join(', '));
	assert.doesNotMatch(bundle('ArcMeter'), /UNICODE LICENSE|Grapheme_Extend|Gamepad_FaceButton|vc-typewriter/);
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
	assert.equal(f.root.text,'Mira · Go[Steps]');
	draw(100);
	assert.equal(f.root.text,'[Steps]');
	draw(150);
	assert.equal(f.root.text,'');
	draw(90,{sounds:false});
	assert.equal(f.root.text,'Mira · Go');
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
	assert.equal(f.get('use-food').attrs['aria-label'],'Food · 1s');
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
