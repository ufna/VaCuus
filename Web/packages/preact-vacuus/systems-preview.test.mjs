// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { test } from 'node:test';
import { strict as assert } from 'node:assert';
import { existsSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, resolve } from 'node:path';
import { spawnSync } from 'node:child_process';
import { buildSync } from 'esbuild';

const preview = resolve(import.meta.dirname, '../../../Intermediate/Preview',
	process.platform === 'win32' ? 'vacuus.exe' : 'vacuus');

test('Preview exercises gameplay controls with native RmlUi input', {skip:!existsSync(preview)}, () => {
	const root = mkdtempSync(join(tmpdir(), 'vacuus-systems-'));
	try {
		const file = name => join(root, name);
		buildSync({
			entryPoints:[join(import.meta.dirname, 'systems-fixture.tsx')],
			outfile:file('fixture.js'), bundle:true, format:'iife', target:'es2020', jsxFactory:'h',
		});
		writeFileSync(file('fixture.rml'), `<rml><head>
			<link type="text/rcss" href="vacuus-game.rcss"/>
			<link type="text/rcss" href="vacuus-systems.rcss"/>
			<style>
				body, div { display:block; }
				body { width:100%; height:100%; margin:0; background-color:#06132b; color:#ffffff; font-family:LatoLatin; font-size:18px; }
				#mount { position:absolute; width:1280px; height:720px; transform-origin:0% 0%; transform:translate(24px, 30px) scale(.75); }
				#stats { width:440px; }
				#board { position:absolute; left:540px; top:10px; width:700px; }
			</style>
			<script src="fixture.js"/>
		</head><body><div id="mount"/></body></rml>`);
		const steps = [
			{wait:4}, {expect:{id:'wheel',focused:true}}, {device:'gamepad'}, {key:'right'}, {key:'enter'},
			{wait:2}, {expect:{id:'picked',text:'flask'}}, {expect:{id:'selections',text:'1'}},
			{hover:'wheel-radio'}, {wait:1}, {expect:{id:'wheel-radio',class:'vc-selected'}},
			{click:'wheel-radio'}, {wait:1}, {expect:{id:'picked',text:'radio'}}, {expect:{id:'selections',text:'2'}},
			{key:'escape'}, {wait:1}, {expect:{id:'picked',text:'cancel'}},
			{expect:{id:'stats-warmth',class:'vc-gain'}},
			{drag:{from:'bag-cell-6',to:'bag-cell-8'}}, {wait:2},
			{expect:{id:'bag-cell-2',class:'vc-filled'}},
			{click:'bag-cell-2'}, {wait:2}, {expect:{id:'bag-compare-def',class:'vc-gain'}},
			{click:'bag-rotate'}, {wait:1}, {expect:{id:'bag',contains:'90°'}},
			{click:'bag-slot-body'}, {wait:2}, {expect:{id:'bag-slot-body',contains:'Vest'}},
			{expect:{id:'bag-cell-2',text:'Coat'}},
			{focus:'bag-cell-2'}, {key:'enter'}, {wait:1}, {focus:'bag-cell-14'}, {key:'down'}, {wait:1},
			{expect:{id:'bag-slot-body',focused:true}}, {key:'down'}, {wait:1},
			{expect:{id:'bag-rotate',focused:true}}, {key:'enter'}, {wait:1}, {expect:{id:'bag',contains:'90°'}},
			{key:'right'}, {key:'enter'}, {wait:2}, {expect:{id:'bag-cell-2',focused:true}},
			{expect:{id:'bag-rotate',visible:false}},
			{expect:{id:'position',text:'10,20'}},
			{hover:'info-run-4'}, {wait:1}, {expect:{id:'info-run-4-tip',text:'Return to camp'}},
			{click:'info-run-4'}, {wait:1}, {expect:{id:'picked',text:'camp'}},
			{wait:4}, {expect:{id:'radio-home',focused:true}}, {expect:{id:'voice',text:'calling'}},
			{key:'enter'}, {wait:4}, {expect:{id:'radio-line',text:'On my way'}},
			{expect:{id:'voice',text:'reply'}}, {expect:{id:'radio-advance',focused:true}},
			{expect:{id:'position',text:'0,0'}},
			{key:'enter'}, {wait:2}, {expect:{id:'voice',text:'silent'}},
			{expect:{id:'radio-history',contains:'Coming back?'}}, {expect:{id:'radio-history',contains:'Yes'}},
			{expect:{id:'radio-history',contains:'On my way'}},
		];
		writeFileSync(file('steps.json'), JSON.stringify(steps));
		const result = spawnSync(preview, ['preview', file('fixture.rml'), '--strict', '--a11y', '--layout', '--contrast', '4.5',
			'--scenario', file('steps.json'), '--out', file('result.png')], {encoding:'utf8',timeout:30000});
		assert.equal(result.status, 0, String(result.error ?? '')+result.stderr+result.stdout.slice(-3000));
	} finally {
		rmSync(root, {recursive:true, force:true});
	}
});

// Exercise the bundled helper against QuickJS, the model dispatcher and Preview's material report.
test('a model update changes the material rendered by Preview', {skip:!existsSync(preview)}, () => {
	const root = mkdtempSync(join(tmpdir(), 'vacuus-material-'));
	try {
		const file = name => join(root, name);
		buildSync({
			stdin: { resolveDir: import.meta.dirname, contents: `
				import { bindMaterialParameter } from '@vacuus/preact/game';
				bindMaterialParameter('hud', 'orb', 'Power', model => model.get('percent') / 100);
				bindMaterialParameter('hud', 'orb', 'Tint', model => model.get('hit') ? [1,0,0,1] : [0,1,0,1]);
			`},
			outfile: file('fixture.js'), bundle: true, format: 'iife', target: 'es2020', jsxFactory: 'h',
		});
		writeFileSync(file('fixture.rml'), `<rml><head><script src="fixture.js"/></head>
			<body data-model="hud" style="font-family:LatoLatin;">
				<div style="display:block;width:120px;height:120px;decorator:shader(orb);"/>
			</body></rml>`);
		writeFileSync(file('materials.json'), JSON.stringify({version:1,materials:{
			orb:{preview:{effect:'plasma'},static:false,parameters:{
				Power:{type:'scalar',default:1},Tint:{type:'vector',default:[1,1,1,1]},
			}},
		}}));
		writeFileSync(file('model.json'), JSON.stringify({hud:{percent:25,hit:false}}));
		writeFileSync(file('steps.json'), JSON.stringify([
			{wait:2}, {model:{name:'hud',values:{percent:75,hit:true}}}, {wait:2},
		]));
		const result = spawnSync(preview, ['preview',file('fixture.rml'),'--strict','--size','240x160',
			'--data',file('model.json'),'--scenario',file('steps.json'),'--out',file('result.png')],
			{encoding:'utf8',timeout:30000});
		assert.equal(result.status, 0, String(result.error ?? '')+result.stderr+result.stdout.slice(-3000));
		assert.deepEqual(JSON.parse(result.stdout).materialPreview.materials.orb.parameters,
			{Power:0.75,Tint:[1,0,0,1]});
	} finally {
		rmSync(root, {recursive:true, force:true});
	}
});
