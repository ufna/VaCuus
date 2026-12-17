// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useMemo, useRef, useState } from './index.js';
import type { ComponentChildren } from 'preact';
import { usePlayerPreferences } from './preferences';
import { Timeline } from './motion';

export type Bounds = {left: number; top: number; width: number; height: number};
function finite(value: number, fallback = 0) { return Number.isFinite(value) ? value : fallback; }
function clean(rect: Bounds): Bounds {
	return {left:finite(rect.left), top:finite(rect.top), width:Math.max(0, finite(rect.width)), height:Math.max(0, finite(rect.height))};
}

// Keep one live subtree while the active route changes. Supplying layout boxes
// explicitly avoids mixing transformed screen coordinates and local offsets.
export function SharedElement({id, bounds, duration = 300, children}: {
	id: string; bounds: Bounds; duration?: number; children: ComponentChildren;
}) {
	const {reducedMotion} = usePlayerPreferences();
	const target = clean(bounds);
	const [box, set] = useState(() => target);
	const current = useRef(box);
	const snap = reducedMotion || !Number.isFinite(duration) || duration <= 0;
	useLayoutEffect(() => {
		const from = current.current;
		if (snap) { current.current = target; set(target); return; }
		if (from.left === target.left && from.top === target.top && from.width === target.width && from.height === target.height) return;
		let handle: number, start: number | undefined, active = true;
		function frame(now: number) {
			if (!active) return;
			start ??= now;
			const t = Math.min(1, Math.max(0,(now - start) / duration));
			const ease = t * t * (3 - 2 * t);
			const mix = (key: keyof Bounds) => from[key] + (target[key] - from[key]) * ease;
			const next = t === 1 ? target : {left:mix('left'),top:mix('top'),width:mix('width'),height:mix('height')};
			current.current = next;
			set(next);
			if (t < 1) handle = requestAnimationFrame(frame);
		}
		handle = requestAnimationFrame(frame);
		return () => {active = false; cancelAnimationFrame(handle);};
	}, [target.left, target.top, target.width, target.height, duration, snap]);
	const rect = snap ? target : box;
	return <div id={id} class="vc-shared" aria-hidden="true" style={{
		left:rect.left + 'px', top:rect.top + 'px', width:rect.width + 'px', height:rect.height + 'px',
	}}>{children}</div>;
}

export function ParticleBurst({id, seed = 1, count = 24, duration = 750, power = 250, gravity = 480,
	colors = ['#fae445','#85ffea','#ffffff'], onComplete}: {
	id: string; seed?: number; count?: number; duration?: number; power?: number; gravity?: number;
	colors?: readonly string[]; onComplete?: () => void;
}) {
	const particles = useMemo(() => {
		let state = seed >>> 0;
		function random() { state = (Math.imul(state,1664525) + 1013904223) >>> 0; return state / 4294967296; }
		return Array.from({length:Math.min(96,Math.max(0,Math.floor(finite(count))))}, () => {
			const angle = Math.PI * (1.1 + .8 * random());
			const speed = finite(power) * (.4 + .6 * random());
			return {vx:Math.cos(angle)*speed, vy:Math.sin(angle)*speed, size:3+5*random(), turn:random()*360};
		});
	}, [seed,count,power]);
	return <Timeline key={seed} steps={[{id:'burst',duration,to:1}]} onComplete={onComplete}>{({elapsed, progress, done}) => {
		if (done || !particles.length) return null;
		const t = elapsed / 1000;
		return <div id={id} class="vc-burst" aria-hidden="true" style={{opacity:String(1-progress*progress)}}>
			{particles.map(({vx,vy,size,turn},i) => <span key={i} class="vc-particle" style={{
				left:vx*t+'px', top:(vy*t+.5*finite(gravity)*t*t)+'px', width:size+'px', height:1.55*size+'px',
				backgroundColor:colors[i%colors.length] ?? '#fff', transform:'rotate('+(turn+540*t)+'deg)',
			}}/>)}
		</div>;
	}}</Timeline>;
}
