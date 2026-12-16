// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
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

export function Spring({from, to, frequency = 3, damping = .8, precision = .001, onRest, children}: {
	from?: number; to: number; frequency?: number; damping?: number; precision?: number;
	onRest?: (target: number) => void; children: (value: number) => ComponentChildren;
}) {
	const {reducedMotion} = usePlayerPreferences();
	const target = finite(to);
	const [value, set] = useState(() => finite(from ?? target, target));
	const motion = useRef({value, velocity: 0});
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
	}, [target, frequency, damping, precision, reducedMotion]);
	return children(reducedMotion ? target : value);
}

export type TimelineStep = {id: string; to: number; duration: number; delay?: number; easing?: 'linear' | 'smooth' | 'out'};
export type TimelineSample = {id: string; index: number; progress: number; value: number; elapsed: number; done: boolean};
type TimelineProps = {
	from?: number; steps: readonly TimelineStep[]; paused?: boolean; skip?: boolean;
	onStep?: (id: string) => void; onComplete?: () => void;
	children: (sample: TimelineSample) => ComponentChildren;
};

function sequence(from: number, steps: readonly TimelineStep[]) {
	let t = 0, value = finite(from);
	return steps.map(step => {
		const start = t + Math.max(0, finite(step.delay ?? 0));
		const duration = Math.max(0, finite(step.duration));
		t = start + duration;
		const previous = value;
		value = finite(step.to, previous);
		return {id: step.id, start, end: t, duration, easing: step.easing, from: previous, to: value};
	});
}

function Play({from = 0, steps, paused, skip, onStep, onComplete, children}: TimelineProps) {
	const {reducedMotion} = usePlayerPreferences();
	const [plan] = useState(() => sequence(from, steps));
	const total = plan[plan.length - 1]?.end ?? 0;
	const [time, set] = useState(0);
	const elapsed = skip || reducedMotion ? total : time;
	const done = elapsed >= total;
	const next = useRef(0);
	const notified = useRef(false);

	useLayoutEffect(() => {
		// Emit all starts crossed by a long frame or an explicit skip, in order.
		while (next.current < plan.length && plan[next.current].start <= elapsed) {
			const step = plan[next.current++];
			onStep?.(step.id);
		}
		if (done && !notified.current) {
			notified.current = true;
			set(total);
			onComplete?.();
		}
	}, [elapsed]);

	useLayoutEffect(() => {
		if (done || paused) return;
		let active = true;
		let frame: number;
		let start: number | undefined;
		function tick(now: number) {
			if (!active) return;
			start ??= now;
			const position = Math.min(total, time + Math.max(0, now - start));
			set(position);
			if (position < total) frame = requestAnimationFrame(tick);
		}
		frame = requestAnimationFrame(tick);
		return () => { active = false; cancelAnimationFrame(frame); };
	}, [paused, done]);

	let index = plan.findIndex(s => s.end > elapsed);
	if (index < 0) index = plan.length - 1;
	const step = plan[index];
	const p = !step || done ? 1 : Math.max(0, (elapsed - step.start) / step.duration);
	const eased = step?.easing === 'smooth' ? p * p * (3 - 2 * p) : step?.easing === 'out' ? 1 - (1 - p) ** 3 : p;
	const value = step ? step.from + (step.to - step.from) * eased : finite(from);
	return children({id: step?.id ?? '', index, progress: p, value, elapsed, done});
}

export function Timeline(props: TimelineProps) {
	// Inline arrays rebuilt by a parent on each render must not restart playback.
	return <Play key={JSON.stringify([props.from, props.steps])} {...props}/>;
}
