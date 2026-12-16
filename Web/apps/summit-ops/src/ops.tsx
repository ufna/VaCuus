// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h, render, useState } from '@vacuus/preact';
import {
	FocusGroup, InventorySlots, MiniMap, ParticleBurst, SafeArea, ScreenRouter, SharedElement,
	SkillTree, TacticalMap, Toggle, VirtualGrid, VirtualList,
	type Direction, type FocusLinks, type MapCamera, type Router, type Skill, type StackSlot, type ViewLayout,
} from '@vacuus/preact/game';

const chart = {image:'topo.svg',worldWidth:1280,worldHeight:720};
const sites = [
	{id:'base', label:'Base camp', x:159, y:549, elevation:1050, distance:0},
	{id:'pass', label:'Glass pass', x:395, y:339, elevation:1780, distance:870},
	{id:'lake', label:'Blue lake', x:757, y:382, elevation:2400, distance:2180},
	{id:'peak', label:'North peak', x:1062, y:156, elevation:3120, distance:4140},
];
const pins = sites.map(s => ({...s,y:s.y-47}));
const navigation = [['map','Atlas'],['pack','Gear'],['log','Sites'],['skills','Training']];
const names = ['Cell','Crystal','Flask','Compass','Radio','Map'];
const icon = (i:number) => '../FieldKit/' + names[i%names.length].toLowerCase() + '.svg';
const gear = (i:number,count:number) => ({item:names[i],label:names[i],icon:icon(i),count,max:12});
const initial:StackSlot[] = [
	{id:'a',label:'Pocket 1',stack:gear(0,8)}, {id:'b',label:'Pocket 2'},
	{id:'c',label:'Pocket 3',stack:gear(1,3)}, {id:'d',label:'Pocket 4',stack:gear(2,2)},
];
const skills:Skill[] = [
	{id:'scout',label:'Scout',x:110,y:251,cost:0,icon:icon(3)},
	{id:'radio',label:'Signal',x:360,y:122,cost:1,icon:icon(4),requires:['scout']},
	{id:'tracking',label:'Tracking',x:360,y:383,cost:1,icon:icon(5),requires:['scout']},
	{id:'shield',label:'Shelter',x:650,y:122,cost:2,icon:icon(1),requires:['radio']},
	{id:'water',label:'Survival',x:650,y:383,cost:2,icon:icon(2),requires:['tracking']},
	{id:'lead',label:'Leader',x:915,y:251,cost:2,icon:icon(0),requires:['shield','water']},
];

// Inner widgets handle their own directions first. At a boundary the event
// reaches this outer group so a controller can leave a grid without a Tab key.
function Page({entry, links, children}: {entry:string; links:FocusLinks; children:import('preact').ComponentChildren}) {
	const routes:Record<string,Partial<Record<Direction,string>>> = {...links};
	for (const [page] of navigation) routes['tab-'+page] = {down:entry};
	const ids = [...new Set([...Object.keys(routes), ...Object.values(routes).flatMap(d=>Object.values(d))])];
	return <FocusGroup id="page" ids={ids} links={routes} explicitOnly>{children}</FocusGroup>;
}

function useJump() {
	const [request, set] = useState({start:0,key:0});
	return {request,seek:(start:number)=>set(last=>({start,key:last.key+1}))};
}

function Header({router,title,subtitle}: {router:Router;title:string;subtitle:string}) {
	const ids = navigation.map(([name]) => 'tab-' + name);
	return <div class="top">
		<svg class="logo" src="../Northbound/crest.svg" aria-hidden="true"/>
		<div class="brand">NORTHBOUND</div>
		<FocusGroup id="nav" ids={ids} columns={4} wrap>
			{navigation.map(([name,label]) => <button key={name} id={'tab-'+name}
				class={router.current === name ? 'tab selected' : 'tab'} aria-pressed={router.current===name}
				onClick={() => {if (router.current !== name) router.replace(name);}}>{label}</button>)}
		</FocusGroup>
		<div class="title">{title}</div>
		<div class="subtitle">{subtitle}</div>
	</div>;
}

function Atlas({router,scale,selected,select,tracked}: {
	router:Router; scale:number; selected:number; select:(index:number)=>void; tracked:string;
}) {
	const [camera, update] = useState<MapCamera>({x:640,y:360,zoom:1});
	const site = sites[selected];
	return <Page entry="track" links={{
		track:{up:'tab-map',right:'atlas-base'},
		'atlas-base':{up:'atlas-pass',right:'atlas-pass',left:'track'},
		'atlas-pass':{up:'tab-map',left:'track',right:'atlas-lake',down:'atlas-base'},
		'atlas-lake':{up:'tab-map',left:'atlas-pass',right:'atlas-peak',down:'atlas-in'},
		'atlas-peak':{up:'tab-map',left:'atlas-lake',down:'atlas-in'},
		'atlas-in':{up:'atlas-lake',left:'atlas-out',right:'track'},
		'atlas-out':{up:'atlas-lake',left:'track',right:'atlas-in'},
	}}>
		<Header router={router} title="FIELD ATLAS" subtitle="03    /    GLACIER PASS"/>
		<div class="aside">
			<div class="eyebrow">WAYPOINT   0{selected+1}</div>
			<div class="place" id="place">{site.label}</div>
			<div class="compass-ring"/>
			<div class="metrics">
				<div class="stat"><span>Elevation</span><span class="value">{site.elevation + ' m'}</span></div>
				<div class="stat"><span>Distance</span><span class="value">{site.distance + ' m'}</span></div>
			</div>
			<button class="primary" id="track" onClick={()=>router.push('confirm','track')}>
				{tracked === site.id ? 'Tracking ' + site.label : 'Set waypoint'}
			</button>
		</div>
		<div class="panel map-panel">
			<TacticalMap id="atlas" {...chart} label="Glacier trail" width={1040} height={586} pins={pins}
				selected={site.id} onSelect={id=>select(sites.findIndex(s=>s.id===id))}
				camera={camera} onChange={update} pointerScale={scale}/>
			<div id="zoom-value">{Math.round(camera.zoom*100)+'%'}</div>
		</div>
	</Page>;
}

function Pack({router,slots,change}: {router:Router; slots:StackSlot[]; change:(next:StackSlot[])=>void}) {
	const [split,setSplit] = useState(false);
	const [message,say] = useState('Drag a stack or pick two pockets.');
	const [index,set] = useState(0);
	const {request,seek} = useJump();
	return <Page entry="pockets-a" links={{
		'pockets-a':{up:'tab-pack'}, 'pockets-b':{up:'tab-pack',right:'first-stock'},
		'pockets-c':{down:'split'}, 'pockets-d':{right:'first-stock',down:'split'},
		split:{up:'pockets-c',right:'first-stock'}, 'first-stock':{left:'pockets-b',up:'tab-pack',right:'last-stock',down:'stock-0'},
		'last-stock':{up:'tab-pack',left:'first-stock',down:'stock-9999'},
	}}>
		<Header router={router} title="FIELD KIT" subtitle="CARGO    /    10,000 ITEMS"/>
		<div class="aside">
			<div class="eyebrow">YOUR PACK</div>
			<InventorySlots id="pockets" columns={2} slots={slots} quantity={split ? 'half' : 'all'}
				onChange={(updated,request) => { change(updated); say('Moved ' + request.amount + ' to pocket ' + request.to.toUpperCase()); }}
				onReject={reason => say('Cannot move / ' + reason)}/>
			<Toggle id="split" label="Split in half" checked={split} onChange={setSplit}/>
			<div id="transfer" class="note">{message}</div>
		</div>
		<div class="panel">
			<div class="toolbar">
				<span class="line" id="stock-info">{'Selected / ' + names[index%6] + ' ' + (index+1)}</span>
				<button id="first-stock" class="jump" onClick={()=>seek(0)}>First</button>
				<button id="last-stock" class="jump" onClick={()=>seek(9999)}>Last</button>
			</div>
			<VirtualGrid id="stock" label="Cargo" count={10000} columns={6} rowHeight={120} height={480}
				scrollToIndex={request.start} seekKey={request.key} exit={dir=>dir === 'left' || dir === 'up' ? 'first-stock' : undefined} onSelect={set} selected={index}
				itemLabel={i=>names[i%6] + ' ' + (i+1)}>
				{i=><div><svg class="gear-icon" src={icon(i)} aria-hidden="true"/><div class="cargo-id">{'#'+(i+1)}</div></div>}
			</VirtualGrid>
		</div>
	</Page>;
}

function Log({router}: {router:Router}) {
	const {request,seek} = useJump();
	const [index,select] = useState(0);
	const location = sites[index%4];
	return <Page entry="first" links={{
		first:{up:'tab-log',right:'last',down:'sites-0'}, last:{up:'tab-log',left:'first',down:'sites-9999'},
	}}>
		<Header router={router} title="SURVEY LOG" subtitle="ARCHIVE    /    10,000 SITES"/>
		<div class="aside">
			<div class="eyebrow">SITE   {index+1}</div>
			<div class="place">{location.label}</div>
			<MiniMap id="local" label="Survey area" {...chart} width={330} height={260}
				camera={{x:location.x,y:location.y,zoom:1.55}} pins={[]} heading={-32}/>
			<div class="note">{'Elevation / '+location.elevation+' m'}</div>
		</div>
		<div class="panel">
			<div class="toolbar">
				<span id="log-selection" class="line">{'Survey point ' + (index+1)}</span>
				<button id="first" class="jump" onClick={()=>seek(0)}>First</button>
				<button id="last" class="jump" onClick={()=>seek(9999)}>Last</button>
			</div>
			<VirtualList id="sites" label="Survey points" count={10000} rowHeight={60} height={480} scrollToIndex={request.start} seekKey={request.key}
				exit={dir=>dir === 'left' || dir === 'up' ? 'first' : undefined}
				onSelect={select} selected={index} itemLabel={i=>'Point ' + (i+1) + ', ' + sites[i%4].label}>
				{i=><div class="entry">
					<span class="serial">{String(i+1).padStart(5,'0')}</span>
					<span class="place-name">{sites[i%4].label}</span>
					<span class="altitude">{sites[i%4].elevation+' m'}</span>
				</div>}
			</VirtualList>
		</div>
	</Page>;
}

function Training({router,owned,unlock}: {router:Router;owned:string[];unlock:(ids:string[])=>void}) {
	const remaining = 8 - skills.filter(s=>owned.includes(s.id)).reduce((cost,s)=>cost+s.cost,0);
	const [note,say] = useState('Follow the branches. Unlock both paths to lead the team.');
	return <Page entry="tree-scout" links={{
		'tree-scout':{up:'tab-skills',left:'respec'}, 'tree-radio':{up:'tab-skills'},
		'tree-shield':{up:'tab-skills'}, 'tree-lead':{up:'tab-skills'}, respec:{right:'tree-scout',up:'tab-skills'},
	}}>
		<Header router={router} title="TRAINING" subtitle="FIELD SKILLS    /    ALPINE"/>
		<div class="aside">
			<div class="eyebrow">AVAILABLE POINTS</div>
			<div id="points">{remaining}</div>
			<div id="training-note" class="note">{note}</div>
			<button class="primary" id="respec" onClick={() => {unlock(['scout']);say('Training reset.');}}>Reset skills</button>
		</div>
		<div class="panel">
			<SkillTree id="tree" width={1000} height={510} owned={owned} skills={skills} points={remaining}
				onUnlock={id => {unlock([...owned,id]);say('Learned ' + skills.find(s=>s.id===id)!.label);}}
				onInspect={(id,state)=>say(skills.find(s=>s.id===id)!.label + ' / ' + state)}/>
		</div>
	</Page>;
}

function Operations({layout}:{layout:ViewLayout}) {
	const [selected, select] = useState(2);
	const [tracked, track] = useState('');
	const [burst, emit] = useState(0);
	const [slots,change] = useState(initial);
	const [owned,unlock] = useState(['scout']);
	const scale = Math.min(layout.width / 1600,layout.height / 900);
	const x = (layout.width - 1600*scale)/2, y = (layout.height - 900*scale)/2;
	return <div id="canvas" style={{transform:'translate('+x+'px, '+y+'px) scale('+scale+')'}}>
		<ScreenRouter id="router" initial="map" onChange={page=>{if(page!=='map') emit(0);}} screens={{
			map:{focus:'track',render:r=><Atlas router={r} scale={scale} selected={selected} select={select} tracked={tracked}/>},
			pack:{focus:'tab-pack',render:r=><Pack router={r} slots={slots} change={change}/>},
			log:{focus:'tab-log',render:r=><Log router={r}/>},
			skills:{focus:'tab-skills',render:r=><Training router={r} owned={owned} unlock={unlock}/>},
			confirm:{focus:'apply',modal:true,render:r=><div id="decision">
				<div class="eyebrow">NAVIGATION</div>
				<div class="place">{sites[selected].label}</div>
				<div id="question">Track this waypoint on your compass?</div>
				<FocusGroup id="answer" ids={['cancel','apply']} columns={2} wrap>
					<button id="cancel" onClick={r.back}>Cancel</button>
					<button id="apply" onClick={()=>{track(sites[selected].id);emit(burst+1);r.back();}}>Track</button>
				</FocusGroup>
			</div>},
		}} overlay={current => current === 'map' || current === 'confirm' ? <div id="overlay">
			<SharedElement id="shared-compass" bounds={current === 'confirm'
				? {left:707,top:238,width:186,height:186} : {left:136,top:388,width:225,height:225}}>
				<svg id="needle" src="../FieldKit/compass.svg" aria-hidden="true"/>
			</SharedElement>
			{current === 'map' && burst>0 && <div id="celebrate"><ParticleBurst id="stars" seed={burst}
				count={42} duration={900} power={420} gravity={700}/></div>}
		</div> : null}/>
	</div>;
}

const mount = document!.getElementById('mount')!;
render(<SafeArea id="workspace" tokens={{accent:'#72f5e1',focus:'#ffd739',border:'#436789',panel:'#0f2a4a',radius:'9px',gap:'12px'}}>
	{layout=><Operations layout={layout}/>}
</SafeArea>,mount);
vacuus.onUnload = () => render(null,mount);
