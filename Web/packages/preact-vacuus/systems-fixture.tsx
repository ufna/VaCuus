// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, render, useState } from '@vacuus/preact';
import { BranchingDialogue, GridInventory, RadialMenu, RichText, StatComparison, Timeline, type GridPlacement } from '@vacuus/preact/game';

const items = ['map','compass','flask','radio','cell','crystal'].map(id =>
	({id, label:id.toUpperCase(), icon:'FieldKit/'+id+'.svg', disabled:id === 'compass'}));

function Fixture() {
	const [picked, set] = useState('');
	const [selections, count] = useState(0);
	const [voice, play] = useState('silent');
	const [placements, move] = useState<GridPlacement[]>([{id:'vest', x:0, y:0}, {id:'coat', slot:'body'}]);
	return <div>
		<RadialMenu id="wheel" size={510} items={items} pointerScale={.75}
			onSelect={id => { set(id); count(n => n+1); }} onCancel={() => set('cancel')}/>
		<div id="picked">{picked}</div>
		<div id="selections">{selections}</div>
		<StatComparison id="stats" rows={[
			{id:'warmth', label:'Warmth', value:52, base:42, max:100},
			{id:'weight', label:'Weight', value:18, base:10, max:30, lowerIsBetter:true, unit:' kg'},
		]}/>
		<div id="board">
			<GridInventory id="bag" columns={5} rows={3} slots={[{id:'body',label:'Body'}]}
				items={[
					{id:'vest',label:'Vest',shape:[[0,0],[0,1],[1,1]],slot:'body',icon:'FieldKit/compass.svg',
						stats:[{id:'def',label:'Insulation',value:60,max:100}]},
					{id:'coat',label:'Coat',shape:[[0,0]],slot:'body',
						stats:[{id:'def',label:'Insulation',value:40,max:100}]},
				]} placements={placements} onChange={move}/>
			<RichText id="info" text={['Collect ', {icon:'FieldKit/crystal.svg', alt:'crystal'},
				{text:'provisions',effect:'wave'}, ' at ', {text:'Base', link:'camp', tooltip:'Return to camp'}]} onLink={set}/>
			{picked === 'camp' && <BranchingDialogue id="radio" start="offer" showHistory instant
				onVoiceStart={play} onVoiceStop={() => play('silent')}
				nodes={{
					offer:{speaker:'Mira',text:'Coming back?',voice:'calling',portrait:'FieldKit/radio.svg',
						choices:[{id:'home',label:'Yes',next:'return'}]},
					return:{speaker:'Ken',text:'On my way',voice:'reply'},
				}}/>}
			<div id="voice">{voice}</div>
			<Timeline reverse={picked === 'camp'} steps={[{id:'pack',parallel:[
				{id:'x',duration:50,to:10},{id:'y',duration:100,to:20,easing:'spring'},
			]}]}>{sample => <div id="position">{sample.values.x+','+sample.values.y}</div>}</Timeline>
		</div>
	</div>;
}
render(<Fixture/>, document.getElementById('mount')!);
