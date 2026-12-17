// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h } from './index.js';
import { FocusGroup, type Direction } from './focus';
import { VectorPath } from './vectors';

export type Skill = {id:string; label:string; x:number; y:number; cost:number; requires?:readonly string[]; icon?:string};
export type SkillState = 'owned'|'locked'|'unaffordable'|'available';

export function skillState(skill:Skill, owned:readonly string[], points:number): SkillState {
	if (owned.includes(skill.id)) return 'owned';
	if (skill.requires?.some(required => !owned.includes(required))) return 'locked';
	if (!Number.isSafeInteger(skill.cost) || skill.cost < 0 || !Number.isFinite(points) || skill.cost > points)
		return 'unaffordable';
	return 'available';
}

function neighbours(id: string, skills: readonly Skill[]) {
	const links: Record<string,Partial<Record<Direction,string>>> = Object.create(null);
	for (const node of skills) {
		const edges: Partial<Record<Direction,string>> = {};
		const scores = {up:Infinity,down:Infinity,left:Infinity,right:Infinity};
		for (const other of skills) {
			const dx = other.x-node.x, dy = other.y-node.y;
			if (!dx && !dy) continue;
			const horizontal = Math.abs(dx) >= Math.abs(dy);
			const dir = horizontal ? dx < 0 ? 'left' : 'right' : dy < 0 ? 'up' : 'down';
			const score = Math.hypot(dx,dy) + Math.abs(horizontal ? dy : dx);
			if (score < scores[dir]) {
				edges[dir] = id + '-' + other.id;
				scores[dir] = score;
			}
		}
		links[id+'-'+node.id] = edges;
	}
	return links;
}

export function SkillTree({id, skills, owned, points, width, height, onUnlock, onInspect, format}: {
	id:string; skills:readonly Skill[]; owned:readonly string[]; points:number; width:number; height:number;
	onUnlock:(id:string,cost:number)=>void; onInspect?:(id:string,state:SkillState)=>void;
	format?:(skill:Skill,state:SkillState)=>string;
}) {
	const byId = new Map(skills.map(s => [s.id,s]));
	if (byId.size !== skills.length || skills.some(s => !s.id || !Number.isFinite(s.x) || !Number.isFinite(s.y)))
		throw new Error('Skills need unique ids and finite coordinates');
	const states = skills.map(s => s.requires?.some(k => !byId.has(k)) ? 'locked' : skillState(s,owned,points));
	let edges = '', active = '';
	for (const node of skills) for (const key of node.requires ?? []) {
		const previous = byId.get(key);
		if (!previous) continue;
		const line = 'M'+previous.x+' '+previous.y+'L'+node.x+' '+node.y;
		if (owned.includes(key)) active += line;
		else edges += line;
	}
	return <FocusGroup id={id} ids={skills.map(s => id+'-'+s.id)} links={neighbours(id,skills)} explicitOnly>
		<div class="vc-tree" style={{width:width+'px',height:height+'px'}}>
			<div class="vc-tree-links" aria-hidden="true">
				{edges && <VectorPath id={id+'-links'} label="Links" d={edges} width={width} height={height} color="#6480a6"/>}
				{active && <VectorPath id={id+'-active'} label="Unlocked links" d={active} width={width} height={height} color="#60e9ef"/>}
			</div>
			{skills.map((skill,i) => {
				const state = states[i];
				const label = format?.(skill,state) ?? skill.label + ', ' + state + ', ' + skill.cost;
				return <button key={skill.id} id={id+'-'+skill.id} class={'vc-skill vc-'+state} aria-label={label}
					style={{left:skill.x+'px',top:skill.y+'px'}}
					onClick={() => { if (state === 'available') onUnlock(skill.id,skill.cost); else onInspect?.(skill.id,state); }}>
					{skill.icon && <svg class="vc-skill-icon" src={skill.icon} aria-hidden="true"/>}
					<div>{skill.label}</div>
					<div class="vc-cost">{state === 'owned' ? '+' : skill.cost}</div>
				</button>;
			})}
		</div>
	</FocusGroup>;
}
