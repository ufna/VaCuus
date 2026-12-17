// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, render, useState } from '@vacuus/preact';
import { InventoryGrid, Meter, DetailPanel, ObjectiveList, ToastStack } from '@vacuus/preact/game';

const kit = ([
	['compass', 'Compass', 1, 'Find magnetic north when visibility drops along the ridge.'],
	['cell', 'Power cell', 4, 'Reserve power for the survey beacon. One cell lasts six hours.'],
	['crystal', 'Ice sample', 2, 'Sealed core from the lower glacier. Store below freezing.'],
	['map', 'Trail map', 1, 'Contour survey of the west ridge with three marked camps.'],
	['flask', 'Thermos', 2, 'Insulated water supply for a full day on the ice.'],
	['radio', 'Receiver', 1, 'Track the signal from the observatory between weather windows.'],
] as const).map(([id, label, count, description]) => ({id, label, count, description, icon: id + '.svg'} as const));

function Kit() {
	const [selection, select] = useState(vacuus.model('kit').get('Selected') || 'compass');
	const item = kit.find(t => t.id === selection) || kit[0];
	const [packed, pack] = useState<string[]>([]);
	const done = packed.includes(item.id);
	return <div id="field-kit">
		<div id="call">NORTHBOUND    /    07</div>
		<div id="heading">Field equipment</div>
		<div id="load"><Meter id="capacity" label="PACK LOAD" value={8 + packed.length} max={16} unit=" kg" /></div>
		<div id="inventory">
			<InventoryGrid id="gear" label="Equipment" items={kit} selected={item.id} onSelect={select} />
			<ObjectiveList id="route" label="ROUTE CHECK" items={[
				{id:'base', label:'Leave base camp', complete:true},
				{id:'nav', label:'Pack compass', complete:packed.includes('compass')},
				{id:'power', label:'Pack power cell', complete:packed.includes('cell')},
			]}/>
		</div>
		<div id="summary">
			<svg id="hero" key={item.id} src={item.icon} aria-hidden="true"/>
			<DetailPanel id="detail" title={item.label} action={{
				id:'pack', label:done ? 'Remove from pack' : 'Add to pack',
				onPress:()=>pack(done ? packed.filter(id=>id!==item.id) : [...packed,item.id]),
			}}>{item.description}</DetailPanel>
		</div>
		<ToastStack id="notices" messages={packed.map(id=>({id, text:'Packed  /  '+kit.find(t=>t.id===id)!.label}))} limit={1}/>
	</div>;
}

render(<Kit />, document!.getElementById('mount')!);
