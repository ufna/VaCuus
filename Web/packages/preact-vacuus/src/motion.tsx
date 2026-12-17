// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import type { ComponentChildren } from 'preact';
import { usePlayerPreferences } from './preferences';

type Transition = string | {to: string; when?: () => boolean};
export type States = Readonly<Record<string, Readonly<Record<string, Transition>>>>;
const has = (obj: object, key: string) => Object.prototype.hasOwnProperty.call(obj, key);

export function StateMachine({initial, states, onTransition, children}: {
	initial: string; states: States;
	onTransition?: (from: string, event: string, to: string) => void;
	children: (state: string, send: (event: string) => boolean) => ComponentChildren;
}) {
	const [state, set] = useState(initial);
	if (!has(states, state)) throw new Error('Undefined state ' + state);
	// A second input may arrive before Preact commits the first transition.
	const current = useRef(state);
	function send(event: string) {
		const from = current.current;
		if (!has(states, from) || !has(states[from], event)) return false;
		const rule = states[from][event];
		const to = typeof rule === 'string' ? rule : rule.to;
		if (!has(states, to) || (typeof rule === 'object' && rule.when && !rule.when())) return false;
		current.current = to;
		set(to);
		onTransition?.(from, event, to);
		return true;
	}
	return children(state, send);
}

function finite(n: number, fallback = 0) { return Number.isFinite(n) ? n : fallback; }
function positive(n: number, fallback: number) { return Number.isFinite(n) && n > 0 ? n : fallback; }

type Motion = {value: number; velocity: number};
// Solve the damped harmonic oscillator for this exact time interval. No
// substeps or frame-rate-dependent Euler drift, including after a long stall.
function advance(state: Motion, target: number, dt: number, w: number, ratio: number): Motion {
	const x = state.value - target;
	const v = state.velocity;
	const decay = ratio * w;
	const d = Math.exp(-decay * dt);
	if (Math.abs(ratio - 1) < 1e-5) {
		const b = v + w * x;
		return {value: target + (x + b * dt) * d, velocity: (v - w * b * dt) * d};
	}
	const k = w * Math.sqrt(Math.abs(ratio * ratio - 1));
	if (ratio < 1) {
		const sin = Math.sin(k * dt);
		const cos = Math.cos(k * dt);
		return {
			value: target + d * (x * cos + (v + decay * x) * sin / k),
			velocity: d * (v * cos - (decay * v + w * w * x) * sin / k),
		};
	}
	const slow = -decay + k, fast = -decay - k;
	const a = (v - fast * x) / (slow - fast);
	const p = a * Math.exp(slow * dt), q = (x - a) * Math.exp(fast * dt);
	return {value: target + p + q, velocity: slow * p + fast * q};
}

export type SpringProps = {
	from?: number; to: number; frequency?: number; damping?: number; precision?: number;
	onRest?: (target: number) => void; children: (value: number) => ComponentChildren;
	paused?: boolean; initialVelocity?: number;
};

export function Spring({from, to, frequency = 3, damping = .8, precision = .001, paused,
	initialVelocity = 0, onRest, children}: SpringProps) {
	const {reducedMotion} = usePlayerPreferences();
	const target = finite(to);
	const [value, set] = useState(() => finite(from ?? target, target));
	const motion = useRef({value, velocity:finite(initialVelocity)});
	// A target updated on every animation frame must retain the previous
	// timestamp. Starting a new clock on every retarget would freeze the spring.
	const clock = useRef<number | undefined>(undefined);
	const callback = useRef(onRest);
	callback.current = onRest;
	const completed = useRef<number | null>(null);
	useLayoutEffect(() => {
		const w = Math.PI * 2 * Math.min(60, positive(frequency, 3));
		const ratio = Math.min(10, positive(damping, .8));
		const epsilon = positive(precision, .001);
		let active = true;
		let frame: number;
		const settle = () => {
			clock.current = undefined;
			motion.current = {value: target, velocity: 0};
			set(target);
			if (completed.current !== target) {
				completed.current = target;
				callback.current?.(target);
			}
		};
		const resting = () => Math.abs(motion.current.value - target) <= epsilon && Math.abs(motion.current.velocity) <= epsilon * w;
		if (reducedMotion || resting()) { settle(); return; }
		completed.current = null;
		if (paused) { clock.current = undefined; return; }
		function tick(now: number) {
			if (!active) return;
			const dt = clock.current === undefined ? 0 : Math.max(0, now - clock.current) / 1000;
			clock.current = now;
			motion.current = advance(motion.current, target, dt, w, ratio);
			if (resting() || !Number.isFinite(motion.current.value)) { settle(); return; }
			set(motion.current.value);
			frame = requestAnimationFrame(tick);
		}
		frame = requestAnimationFrame(tick);
		return () => { active = false; cancelAnimationFrame(frame); };
	}, [target, frequency, damping, precision, reducedMotion, paused]);
	return children(reducedMotion ? target : value);
}

export type TimelineStep = {
	id: string; to: number; duration: number; delay?: number;
	easing?: 'linear' | 'smooth' | 'out' | 'spring'; channel?: string;
};
export type TimelineGroup = {id: string; delay?: number; parallel: readonly TimelineStep[]};
export type TimelineSample = {
	id: string; index: number; progress: number; value: number; elapsed: number; done: boolean;
	values: Readonly<Record<string, number>>; interrupted: boolean;
};
export type TimelineProps = {
	from?: number; initialValues?: Readonly<Record<string,number>>; steps: readonly (TimelineStep | TimelineGroup)[];
	paused?: boolean; skip?: boolean; reverse?: boolean; interrupt?: boolean;
	onStep?: (id: string) => void; onComplete?: () => void; onInterrupt?: (sample: TimelineSample) => void;
	children: (sample: TimelineSample) => ComponentChildren;
};

type Track = {
	channel: string; start: number; duration: number; from: number; to: number; easing: TimelineStep['easing'];
};

function sequence({from, initialValues, steps}: TimelineProps) {
	const initial: Record<string,number> = Object.create(null);
	for (const [name,n] of Object.entries(initialValues ?? {})) initial[name] = finite(n);
	initial.value = finite(from ?? initial.value);
	const targets: Record<string,number> = Object.assign(Object.create(null),initial);
	const tracks: Track[] = [];
	let t = 0;
	const plan = steps.map(step => {
		const start = t + Math.max(0, finite(step.delay ?? 0));
		const group = 'parallel' in step;
		const channels = new Set<string>();
		t = start;
		for (const part of group ? step.parallel : [step]) {
			const channel = part.channel ?? (group ? part.id : 'value');
			if (channels.has(channel)) throw new Error('Duplicate timeline channel '+channel);
			channels.add(channel);
			if (!has(initial,channel)) initial[channel] = 0;
			const previous = has(targets,channel) ? targets[channel] : 0;
			const to = finite(part.to,previous);
			const duration = Math.max(0,finite(part.duration));
			const begin = start + (group ? Math.max(0,finite(part.delay ?? 0)) : 0);
			t = Math.max(t,begin+duration);
			tracks.push({channel,start:begin,duration,from:previous,to,easing:part.easing});
			targets[channel] = to;
		}
		return {id:step.id, start, end:t};
	});
	return {initial, plan, tracks, total:t};
}

function ease(p: number, easing: TimelineStep['easing']) {
	if (p <= 0 || p >= 1) return p;
	if (easing === 'smooth') return p * p * (3 - 2 * p);
	if (easing === 'out') return 1 - (1 - p) ** 3;
	// A fixed-duration spring must have the same pose on both passes.
	if (easing === 'spring') {
		const response = (t: number) => advance({value:0,velocity:0},1,t,Math.PI*4,.6).value;
		return response(p) / response(1);
	}
	return p;
}

function sampleAt(compiled: ReturnType<typeof sequence>, elapsed: number, reverse: boolean, interrupted: boolean): TimelineSample {
	const {plan, tracks, total, initial} = compiled;
	const done = !interrupted && (reverse ? elapsed <= 0 : elapsed >= total);
	const values = {...initial};
	for (const track of tracks) {
		const dt = elapsed-track.start;
		if (dt < 0 || (reverse && elapsed === 0)) continue;
		const p = track.duration ? Math.min(1,dt/track.duration) : 1;
		values[track.channel] = p === 1 ? track.to : track.from + (track.to-track.from)*ease(p,track.easing);
	}
	let index = plan.findIndex(s => reverse ? s.end >= elapsed : s.end > elapsed);
	if (index < 0) index = plan.length - 1;
	const step = plan[index];
	const progress = !step || done ? (reverse ? 0 : 1) :
		step.end === step.start ? 0 : Math.max(0, (elapsed-step.start)/(step.end-step.start));
	return {id:step?.id ?? '',index,progress,value:values.value,values,elapsed,done,interrupted};
}

function Play(props: TimelineProps) {
	const {paused, skip, reverse = false, interrupt, onStep, onComplete, children} = props;
	const {reducedMotion} = usePlayerPreferences();
	const [compiled] = useState(() => sequence(props));
	const {plan, total} = compiled;
	const [time, set] = useState(reverse ? total : 0);
	const cancelled = useRef<TimelineSample | undefined>(undefined);
	const previous = useRef<TimelineSample | undefined>(undefined);
	const onInterrupt = useRef(props.onInterrupt);
	onInterrupt.current = props.onInterrupt;
	const endpoint = reverse ? 0 : total;
	const interrupted = !!interrupt && time !== endpoint;
	const elapsed = !interrupted && (skip || reducedMotion) ? endpoint : time;
	const sample = cancelled.current ?? sampleAt(compiled,elapsed,reverse,interrupted);
	const stopped = sample.done || sample.interrupted;

	function cancel(last: TimelineSample) {
		if (!cancelled.current && !last.done) {
			cancelled.current = {...last,interrupted:true};
			onInterrupt.current?.(cancelled.current);
		}
	}
	useLayoutEffect(() => () => {
		if (previous.current) cancel(previous.current);
	}, []);

	useLayoutEffect(() => {
		if (cancelled.current) return;
		const last = previous.current;
		previous.current = sample;
		if (interrupted) { cancel(sample); return; }
		// Traverse only the boundaries crossed since the previous committed
		// frame. Flipping direction inside a group does not re-enter it.
		const boundary = last?.done && last.elapsed !== endpoint ? undefined : last?.elapsed;
		if (reverse) {
			for (let i=plan.length-1; i>=0; i--) {
				const step = plan[i];
				if (step.end >= elapsed && (boundary === undefined || step.end < boundary)) onStep?.(step.id);
			}
		} else {
			for (const step of plan) {
				if (step.start <= elapsed && (boundary === undefined || step.start > boundary)) onStep?.(step.id);
			}
		}
		if (sample.done) {
			set(endpoint);
			if (!last?.done || last.elapsed !== elapsed) onComplete?.();
		}
	}, [elapsed, reverse, interrupted]);

	useLayoutEffect(() => {
		if (stopped || paused) return;
		let active = true;
		let frame: number;
		let start: number | undefined;
		function tick(now: number) {
			if (!active) return;
			start ??= now;
			const dt = Math.max(0,now-start);
			const position = reverse ? Math.max(0,time-dt) : Math.min(total,time+dt);
			set(position);
			if (position !== endpoint) frame = requestAnimationFrame(tick);
		}
		frame = requestAnimationFrame(tick);
		return () => { active = false; cancelAnimationFrame(frame); };
	}, [paused, stopped, reverse]);

	return children(sample);
}

export function Timeline(props: TimelineProps) {
	// Inline arrays rebuilt by a parent on each render must not restart playback.
	return <Play key={JSON.stringify([props.from,props.initialValues,props.steps])} {...props}/>;
}
