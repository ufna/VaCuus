// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import { afterLayout, direction, focusId } from './focus';
import { usePlayerPreferences } from './preferences';

export type RadialItem = {id: string; label: string; icon?: string; disabled?: boolean};
export type RadialMenuProps = {
	id: string; label?: string; size?: number; items: readonly RadialItem[];
	onSelect: (id: string) => void; onCancel?: () => void;
	initial?: string; autoFocus?: boolean; pointerScale?: number;
	/** Optional analog input in screen coordinates. Up is (0, -1). */
	stick?: {x: number; y: number}; deadZone?: number;
};

const circle = Math.PI * 2;

// Keep the indices stable when an action is temporarily unavailable.
export function radialIndex(count: number, x: number, y: number, deadZone = .25) {
	if (!Number.isSafeInteger(count) || count < 1 || !Number.isFinite(x) || !Number.isFinite(y)
		|| Math.hypot(x, y) <= Math.max(0, Number.isFinite(deadZone) ? deadZone : .25)) return -1;
	return (Math.round(Math.atan2(x, -y) * count / circle) + count) % count;
}

function segments(items: readonly RadialItem[], active: number, contrast: boolean) {
	if (!items.length) return '';
	const step = circle / items.length;
	const half = step * .49;
	const point = (angle: number, r: number) =>
		(256 + Math.sin(angle)*r).toFixed(2) + ' ' + (256 - Math.cos(angle)*r).toFixed(2);
	const large = half > Math.PI / 2 ? 1 : 0;
	return items.map((item, index) => {
		const a = index * step - half, b = index * step + half;
		const fill = contrast ? '#000000' : item.disabled ? '#101d2a' : active === index ? '#174b5c' : '#13283e';
		const edge = active === index ? contrast ? '#ffff00' : '#73f2e3' : contrast ? '#ffffff' : '#365671';
		const d = 'M' + point(a,251) + ' A251 251 0 ' + large + ' 1 ' + point(b,251) +
			' L' + point(b,108) + ' A108 108 0 ' + large + ' 0 ' + point(a,108) + ' Z';
		return '<path d="' + d + '" fill="' + fill + '" stroke="' + edge + '" stroke-width="' +
			(active === index ? 4 : 1.5) + '"/>';
	}).join('');
}

export function RadialMenu({id, label = 'Actions', size = 400, items, onSelect, onCancel, initial,
	autoFocus = true, pointerScale = 1, stick, deadZone = .25}: RadialMenuProps) {
	const width = Number.isFinite(size) ? Math.min(2048, Math.max(1, Math.round(size))) : 400;
	const {highContrast} = usePlayerPreferences();
	const [selected, setSelected] = useState(initial);
	const cursor = useRef(selected);
	const find = (key?: string) => items.findIndex(item => !item.disabled && item.id === key);
	const first = items.findIndex(item => !item.disabled);
	const index = find(selected);
	const active = index < 0 ? first : index;
	const node = useRef<SVGSVGElement & {innerRML: string} | null>(null);
	const xml = segments(items, active, highContrast);
	useLayoutEffect(() => {
		if (node.current) node.current.innerRML = xml;
	}, [xml, width]);
	useLayoutEffect(() => {
		if (autoFocus) return afterLayout(() => focusId(id));
	}, [id, autoFocus]);

	function highlight(i: number) {
		if (!items[i] || items[i].disabled) return;
		cursor.current = items[i].id;
		setSelected(items[i].id);
	}
	const aimed = stick ? radialIndex(items.length, stick.x, stick.y, deadZone) : -1;
	useLayoutEffect(() => { highlight(aimed); }, [aimed, items[aimed]?.id, items[aimed]?.disabled]);
	function choose(i: number) {
		if (!items[i] || items[i].disabled) return;
		highlight(i);
		onSelect(items[i].id);
	}
	function cancel(e: VaCuusEvent) {
		if (onCancel) { e.preventDefault(); onCancel(); }
	}
	function keyboard(e: VaCuusEvent) {
		const key = e.keyIdentifier;
		if (key === 81) return cancel(e);
		const current = find(cursor.current);
		const start = current < 0 ? first : current;
		if (key === 72 || key === 61 || key === 1) {
			e.preventDefault();
			choose(start);
			return;
		}
		const dir = direction(key);
		if (!dir) return;
		e.preventDefault();
		const step = dir === 'left' || dir === 'up' ? -1 : 1;
		for (let n = 1; n <= items.length; n++) {
			const i = (start + n * step + items.length) % items.length;
			if (!items[i].disabled) { highlight(i); break; }
		}
	}
	function pointer(e: VaCuusEvent, commit: boolean) {
		if (e.target !== e.currentTarget || e.mouseX === undefined || e.mouseY === undefined) return;
		// Event.cpp:123-150 projects the pointer through ancestor transforms.
		// Both the pointer and the layout box are already in unscaled coordinates.
		const rect = e.currentTarget?.getBoundingClientRect?.();
		if (!rect) return;
		const x = e.mouseX - rect.left - rect.width / 2, y = e.mouseY - rect.top - rect.height / 2;
		const scale = Number.isFinite(pointerScale) && pointerScale > 0 ? pointerScale : 1;
		const radius = rect.width / 2;
		if (Math.hypot(x, y) > radius) return;
		const i = radialIndex(items.length, x, y, Math.max(radius * .42, 4 / scale));
		if (commit && i < 0) cancel(e);
		else if (commit) choose(i);
		else highlight(i);
	}

	return <div class="vc-radial" id={id} role="group" aria-label={label} data-vc-focus="true"
		style={{width:width+'px',height:width+'px'}} onkeydown={keyboard} onvacuusback={cancel}
		onmousemove={e => pointer(e, false)} onclick={e => pointer(e, true)}>
		<svg class="vc-radial-ring" aria-hidden="true" ref={node} width={width} height={width} viewBox="0 0 512 512"/>
		{items.map((item, i) => {
			const angle = i * circle / items.length;
			return <button key={item.id} id={id+'-'+item.id} aria-label={item.label} aria-pressed={i === active}
				class={'vc-radial-item' + (i === active ? ' vc-selected' : '')} disabled={item.disabled || undefined}
				style={{left:(50+35*Math.sin(angle))+'%',top:(50-35*Math.cos(angle))+'%'}}
				onFocus={() => highlight(i)} onmousemove={() => highlight(i)} onClick={() => choose(i)}>
				{item.icon && <svg class="vc-radial-icon" src={item.icon} aria-hidden="true"/>}
				<span class="vc-radial-label">{item.label}</span>
			</button>;
		})}
		<div class="vc-radial-center" aria-hidden="true">{items[active]?.label ?? label}</div>
	</div>;
}
