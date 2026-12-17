// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, render, useLayoutEffect, useState } from '@vacuus/preact';
import {
	ArcMeter, DialGauge, Dialogue, Hotbar, Leaderboard, LineGraph, PlayerSettings, PlayerUI,
	InputPrompt, PromptButton, RebindButton, RadarChart, RichText, SegmentedMeter, Spring, StateMachine, Subtitles,
	TabBar, Timeline, VectorPath, WorldMarkers, defaultPreferences, usePlayerPreferences,
	type PlayerPreferences, type TimelineStep,
} from '@vacuus/preact/game';

const navigation = [
	{id:'route', label:'Route'}, {id:'crew', label:'Crew'}, {id:'radio', label:'Radio'}, {id:'settings', label:'Settings'},
];
const destinations = {route: 'route', crew: 'crew', radio: 'radio', settings: 'settings'};
const pages = {route: destinations, crew: destinations, radio: destinations, settings: destinations};
const ascent: TimelineStep[] = [
	{id:'East ridge', to: .4, duration: 2300, easing: 'smooth'},
	{id:'Glacier', to: .72, delay: 220, duration: 1900},
	{id:'Summit', to: 1, duration: 2400, easing: 'out'},
];
const profile = [1050,1240,1210,1330,1560,1690,1610,1790,2090,2160,2250,2130,2280,2440,2540,2460,2760,2970,3120];
function waypoint(t: number) {
	return {x:Math.round(82 + 466 * t), y:Math.round(358 - 202 * t - 16 * Math.sin(t * Math.PI * 3))};
}
const course = Array.from({length:64}, (_, i) => {
	const {x,y} = waypoint(i/63);
	return (i ? 'L' : 'M') + x + ' ' + y;
}).join('');
const bindings = {keyboard:'Enter', gamepad:'Gamepad_FaceButton_Bottom', touch:'Touch1'};

function Route({progress, started, toggle}: {progress: number; started: boolean; toggle: () => void}) {
	const large = usePlayerPreferences().textScale > 1.25;
	const diameter = large ? 130 : 172;
	const altitude = Math.round(1050 + progress * 2070);
	const energy = Math.round(84 - progress * 53);
	const i = Math.floor(progress * (profile.length - 1));
	const elevation = [910, 975, 1100, 1010, ...profile.slice(0, i), altitude];
	const {x, y} = waypoint(progress);
	// The engine checks computed tab-index after the first layout pass.
	useLayoutEffect(() => {
		let frame = requestAnimationFrame(() => {
			frame = requestAnimationFrame(() => document!.getElementById('climb')?.focus());
		});
		return () => cancelAnimationFrame(frame);
	}, []);
	return <div id="route" class={large ? 'large' : ''}>
		<div id="nav">
			<VectorPath id="course" label="East ridge to summit" color="#f0fcff" stroke={5}
				d={course} width={660} height={500}/>
			<WorldMarkers id="stations" frame={{width:660, height:500, markers:[
				{id:'flag', label:'Summit', x:large ? 499 : 545, y:102, distance:Math.round((1-progress)*4140),
					visible:true, behind:false, offscreen:false, angle:0},
			]}}/>
			<svg id="beacon" src="beacon.svg" aria-hidden="true" style={{left:x + 'px', top:y + 'px'}}/>
		</div>
		<div id="telemetry">
			<div id="route-label">ASCENT PROFILE</div>
			<div id="station">{!started ? 'Base camp' : progress >= 1 ? 'Summit' : progress < .4 ? 'East ridge' : 'Glacier'}</div>
			<div id="sensors">
				<div class="sensor">
					<ArcMeter id="height" label="Altitude" size={diameter} stroke={15} value={altitude} max={3120}
						unit=" m" start={135} sweep={270}/>
					<div class="readout">{altitude}</div><div class="legend">Altitude (m)</div>
				</div>
				<div class="sensor">
					<Spring from={0} to={energy} damping={.68}>{v =>
						<DialGauge id="power" label="Power" size={diameter} value={Math.round(v)} max={100}
							stroke={7} warningAt={.9} ticks={20} unit="%"/>}
					</Spring>
					<div class="legend">Power {energy}%</div>
				</div>
				<div class="sensor">
					<RadarChart id="terrain" label="Terrain" size={diameter - 10} stroke={3}
						axes={['Ice', 'Wind', 'Fog', 'Snow', 'Slope', 'Rock'].map((label, index) =>
							({label, value:Math.round([90,65,58,86,74,45][index] - progress * (index % 2 ? -25 : 31)), max:100}))}/>
					<div class="legend">Terrain</div>
				</div>
			</div>
			<div id="plot">
				<LineGraph id="elevation" label="Elevation history" width={594} height={large ? 63 : 108}
					stroke={5} values={elevation} color="#ffda38"/>
			</div>
			<SegmentedMeter id="energy" label="BATTERY" value={energy} max={100} segments={18} unit="%"/>
			<PromptButton id="climb" label={started ? 'Reset route' : 'Begin climb'} bindings={bindings} onPress={toggle}/>
		</div>
	</div>;
}

function Crew() {
	const [used, mark] = useState<string[]>([]);
	return <div class="page">
		<div class="headline">Trial times</div>
		<Leaderboard id="rankings" ascending local="scout" format={t => t.toFixed(2) + ' s'} entries={[
			{id:'mira', name:'Mira', value:86.45}, {id:'kai', name:'Kai', value:92.21},
			{id:'scout', name:'Scout', value:89.75}, {id:'ori', name:'Ori', value:89.75},
		]}/>
		<div class="heading">Shared supplies</div>
		<Hotbar id="share" onActivate={item => mark([...used, item])} items={[
			{id:'tea', label:'Tea', charges:used.includes('tea') ? 0 : 1, bindings:{keyboard:'1', gamepad:'Gamepad_FaceButton_Left'}},
			{id:'map', label:'Map', charges:used.includes('map') ? 0 : 1, bindings:{keyboard:'2', gamepad:'Gamepad_FaceButton_Top'}},
		]}/>
		{!!used.length && <div class="heading">{'Shared ' + used.join(' and ') + ' with the team.'}</div>}
	</div>;
}

function Radio() {
	const [reply, setReply] = useState('');
	return <div class="page">
		<div class="headline">Camp radio</div>
		<Dialogue id="call" speaker="Mira" lineId={reply || 'first'}
			text={reply ? reply === 'go' ? 'Copy. See you at the summit!' : 'Copy. Meet us at the shelter.'
				: ['The ', {text:'glacier', tone:'accent'}, ' is clear. Can you reach the ', {text:'east ridge', emphasis:true}, ' before sunset?']}
			choices={reply ? undefined : [{id:'go', label:'On my way'}, {id:'stay', label:'Wait for me'}]}
			nextLabel="Replay" onSelect={id => setReply(id ?? '')}/>
		<Timeline key={reply} steps={[{id:'audio', duration:6000, to:6000}]}>{({value}) =>
			<Subtitles id="captions" time={value} cues={[
				{id:'radio', start:0, end:2600, sound:true, text:'Radio crackles'},
				{id:'wind', start:2300, end:6001, sound:true, text:'Wind gusts'},
			]}/>}
		</Timeline>
	</div>;
}

function App() {
	const [preferences, change] = useState<PlayerPreferences>(defaultPreferences);
	const [started, setStarted] = useState(false);
	return <PlayerUI id="console" settings={preferences}>
		<StateMachine initial="route" states={pages}>{(page, send) =>
			<div id="panel">
				<TabBar id="pages" items={navigation} selected={page} onSelect={next => { setStarted(false); send(next); }}/>
				{page === 'route' ?
					<Timeline paused={!started} key={String(started)} steps={started ? ascent : []}>
						{({value}) => <Route progress={value} started={started} toggle={() => setStarted(!started)}/>}
					</Timeline>
				: page === 'crew' ? <Crew/> : page === 'radio' ? <Radio/> :
				<div class="page">
					<div class="headline">Player setup</div>
					<PlayerSettings id="prefs" value={preferences} onChange={change}/>
					<div class="heading"><RichText text={['Preview ', {text:'warning', tone:'warning'}, ' and ', {text:'accent', tone:'accent'}, ' colours.']}/></div>
				</div>}
			</div>}
		</StateMachine>
	</PlayerUI>;
}

function Profile() {
	return <PlayerUI id="console" settings={{textScale:1.25}}>
		<WorldMarkers id="targets"/>
		<div id="profile">
			<div class="headline">Field controls</div>
			<InputPrompt id="interact" label="Interact" action="Interact"/>
			<RebindButton id="reset-key" label="Restore default key" action="Interact"/>
		</div>
	</PlayerUI>;
}

const mount = document!.getElementById('mount')!;
render(mount.getAttribute('class') === 'bindings' ? <Profile/> : <App/>, mount);
vacuus.onUnload = () => render(null, mount);
