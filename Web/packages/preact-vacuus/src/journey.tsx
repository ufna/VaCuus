// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import {h, useLayoutEffect, useRef, useState} from './index.js';
import type {ComponentChildren} from 'preact';
import {usePlayerPreferences} from './preferences';
import {direction} from './focus';
import {Spring} from './motion';

export type SceneSample = {scene: string; cover: number};
export function advanceScene(state: SceneSample, target: string, milliseconds: number, duration: number): SceneSample {
	if (!(duration > 0) || !Number.isFinite(duration)) return {scene: target, cover: 0};
	const amount = (Math.max(0, Number.isFinite(milliseconds) ? milliseconds : 0) * 2) / duration;
	if (state.scene === target) return {scene: target, cover: Math.max(0, state.cover - amount)};
	const closed = state.cover + amount;
	return closed < 1 ? {scene: state.scene, cover: closed} : {scene: target, cover: Math.max(0, 2 - closed)};
}

export type SceneTransitionProps = {
	id: string;
	target: string;
	duration?: number;
	paused?: boolean;
	children: (visible: string) => ComponentChildren;
	curtain?: (cover: number) => ComponentChildren;
	onSwap?: (scene: string) => void;
	onInterrupt?: (abandoned: string) => void;
	onRest?: (scene: string) => void;
};

// The screen changes only at full cover. Reversing early reveals the outgoing
// screen again without unmounting it or starting a discarded route's effects.
export function SceneTransition(props: SceneTransitionProps) {
	const {id, target, paused, children, curtain, duration = 320} = props;
	const {reducedMotion} = usePlayerPreferences();
	const [frame, setFrame] = useState<SceneSample>({scene: target, cover: 0});
	const last = useRef(frame);
	const callbacks = useRef(props);
	callbacks.current = props;
	const pending = useRef<string | undefined>(undefined);
	useLayoutEffect(() => {
		if (pending.current && pending.current !== target) callbacks.current.onInterrupt?.(pending.current);
		if (last.current.scene === target && !last.current.cover && !pending.current) return;
		pending.current = target;
		if (paused) return;
		let active = true;
		let request = 0;
		let start: number | undefined;
		const ms = reducedMotion ? 0 : duration;
		function advance(now: number) {
			if (!active) return;
			const prev = last.current;
			const next = advanceScene(prev, target, now - (start ?? now), ms);
			start = now;
			last.current = next;
			setFrame(next);
			if (next.scene !== prev.scene) callbacks.current.onSwap?.(next.scene);
			if (next.scene === target && !next.cover) {
				pending.current = undefined;
				callbacks.current.onRest?.(target);
			} else request = requestAnimationFrame(advance);
		}
		if (ms > 0 && Number.isFinite(ms)) request = requestAnimationFrame(advance);
		else advance(0);
		return () => {
			active = false;
			cancelAnimationFrame(request);
		};
	}, [target, paused, reducedMotion, duration]);
	const alpha = frame.cover * frame.cover * (3 - 2 * frame.cover);
	return (
		<div id={id} class="vc-scenes">
			<div key={frame.scene} class="vc-scene">
				{children(frame.scene)}
			</div>
			{!!alpha && (
				<div id={id + '-curtain'} class="vc-curtain" aria-hidden="true">
					{curtain ? curtain(alpha) : <div class="vc-veil" style={{opacity: String(alpha)}} />}
				</div>
			)}
		</div>
	);
}

export function railDestination(index: number, count: number, spacing: number, pixels: number, speed: number) {
	const max = Math.floor(count) - 1;
	if (!Number.isSafeInteger(max) || max < 0) return -1;
	if (!Number.isFinite(index + spacing + pixels + speed) || !(spacing > 0)) return 0;
	const momentum = Math.min(1.75, Math.max(-1.75, (speed * 0.15) / spacing));
	return Math.max(0, Math.min(max, Math.round(index - pixels / spacing - momentum)));
}

export type RailItem = {id: string; label: string; icon?: string};
export type MomentumRailProps = {
	id: string;
	label: string;
	width: number;
	height: number;
	spacing: number;
	items: readonly RailItem[];
	index: number;
	onChange: (index: number) => void;
	render?: (item: RailItem, index: number) => ComponentChildren;
};
type Gesture = {start: number; last: number; sample: number; clock?: number; speed: number; moved: boolean};

export function MomentumRail({id, label, width, height, spacing, items, index, onChange, render}: MomentumRailProps) {
	if (![width, height, spacing].every((value) => Number.isFinite(value) && value > 0))
		throw new Error('Rail dimensions must be positive');
	const {reducedMotion} = usePlayerPreferences();
	const selected = Math.max(0, railDestination(index, items.length, spacing, 0, 0));
	const drag = useRef<Gesture | null>(null);
	const handle = useRef(0);
	const block = useRef(false);
	const unblock = useRef(0);
	const detach = useRef<(() => void) | null>(null);
	const [offset, slide] = useState<number | null>(null);
	function stop() {
		cancelAnimationFrame(handle.current);
		drag.current = null;
		detach.current?.();
		detach.current = null;
	}
	useLayoutEffect(() => {
		slide(null);
		return stop;
	}, [selected, spacing, items.length]);
	useLayoutEffect(() => () => cancelAnimationFrame(unblock.current), []);
	function choose(i: number) {
		if (i >= 0 && i < items.length && i !== selected) onChange(i);
	}
	function begin(e: VaCuusEvent) {
		if (e.button !== 0 || e.mouseX === undefined) return;
		stop();
		// Event.cpp:123–151 projects pointer coordinates into this transformed rail.
		const x = e.mouseX;
		cancelAnimationFrame(unblock.current);
		block.current = false;
		const state: Gesture = {start: x, last: x, sample: x, speed: 0, moved: false};
		drag.current = state;
		if (typeof document !== 'undefined' && document) {
			const doc = document;
			doc.addEventListener('mouseup', release);
			detach.current = () => doc.removeEventListener('mouseup', release);
		}
		function sample(now: number) {
			if (drag.current !== state) return;
			const dt = now - (state.clock ?? now);
			if (dt > 0) {
				// A short exponential window lets a held drag lose its momentum.
				const delta = ((state.last - state.sample) * 1000) / dt;
				state.speed += (delta - state.speed) * (1 - Math.exp(-dt / 45));
			}
			state.sample = state.last;
			state.clock = now;
			handle.current = requestAnimationFrame(sample);
		}
		handle.current = requestAnimationFrame(sample);
	}
	function move(e: VaCuusEvent) {
		const d = drag.current;
		if (!d || e.mouseX === undefined) return;
		d.last = e.mouseX;
		const dx = d.last - d.start;
		d.moved ||= Math.abs(dx) > 5;
		if (d.moved)
			slide(Math.max((selected - items.length + 1 - 0.18) * spacing, Math.min((selected + 0.18) * spacing, dx)));
	}
	function release() {
		const d = drag.current;
		if (!d) return;
		stop();
		slide(null);
		if (!d.moved) return;
		block.current = true;
		unblock.current = requestAnimationFrame(() => {
			block.current = false;
		});
		choose(railDestination(selected, items.length, spacing, d.last - d.start, reducedMotion ? 0 : d.speed));
	}
	function key(e: VaCuusEvent) {
		const arrow = direction(e.keyIdentifier);
		if (arrow === 'left' || arrow === 'right') {
			e.preventDefault();
			choose(selected + (arrow === 'left' ? -1 : 1));
		}
	}
	function wheel(e: VaCuusEvent) {
		const delta = Number(e.params?.wheel_delta_y);
		if (delta) {
			e.preventDefault();
			choose(selected + Math.sign(delta));
		}
	}
	const px = (n: number) => n + 'px';
	const target = (width - spacing) / 2 - selected * spacing;
	return (
		<div
			class="vc-rail"
			id={id}
			role="group"
			data-vc-focus="true"
			aria-label={label}
			vacuus-interactive=""
			style={{width: px(width), height: px(height)}}
			onkeydown={key}
			onmousescroll={wheel}
			onmousedown={begin}
			onmousemove={move}
			onmouseup={release}
			onmouseout={(e) => {
				if (e.target === e.currentTarget) release();
			}}
		>
			<Spring to={target + (offset ?? 0)} frequency={offset == null ? 4 : 20} damping={0.86}>
				{(pos) => (
					<div
						class="vc-strip"
						style={{transform: 'translateX(' + px(offset == null ? pos : target + offset) + ')'}}
					>
						{items.map((item, i) => (
							<button
								id={id + '-' + item.id}
								key={item.id}
								aria-label={item.label}
								class={'vc-slide' + (i === selected ? ' vc-current' : '')}
								aria-pressed={i === selected}
								style={{left: px(i * spacing), width: px(spacing), height: px(height)}}
								onClick={() => {
									if (!block.current) choose(i);
								}}
							>
								{render ? render(item, i) : item.label}
							</button>
						))}
					</div>
				)}
			</Spring>
		</div>
	);
}
