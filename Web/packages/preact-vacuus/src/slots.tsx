// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import { FocusGroup } from './focus';

export type Stack = {item: string; label: string; count: number; max: number; icon?: string};
export type StackSlot = {id: string; label: string; accepts?: readonly string[]; locked?: boolean; stack?: Stack};
export type MoveRequest = {from: string; to: string; amount?: number};
export type MoveFailure = 'missing' | 'locked' | 'quantity' | 'type' | 'full' | 'stale';
export type MoveResult = {ok: true; slots: StackSlot[]; kind:'move'|'split'|'merge'|'swap'} |
	{ok:false; reason: MoveFailure};

function valid(stack: Stack) {
	return !!stack.item && Number.isSafeInteger(stack.count) && Number.isSafeInteger(stack.max)
		&& stack.count > 0 && stack.count <= stack.max;
}
function accepts(slot: StackSlot, stack: Stack) {
	return !slot.accepts || slot.accepts.includes(stack.item);
}

// One atomic edit. A rejected transfer leaves both counts and order unchanged.
export function moveStack(slots: readonly StackSlot[], request: MoveRequest): MoveResult {
	const source = slots.find(s => s.id === request.from);
	const target = slots.find(s => s.id === request.to);
	if (!source?.stack || !target || source === target || new Set(slots.map(s => s.id)).size !== slots.length)
		return {ok:false, reason:'missing'};
	if (source.locked || target.locked) return {ok:false, reason:'locked'};
	const item = source.stack;
	const other = target.stack;
	const amount = request.amount ?? item.count;
	if (!valid(item) || (other && !valid(other)) || !Number.isSafeInteger(amount) || amount <= 0 || amount > item.count)
		return {ok:false, reason:'quantity'};
	if (!accepts(target, item)) return {ok:false, reason:'type'};
	let remainder: Stack | undefined = amount === item.count ? undefined : {...item, count:item.count - amount};
	let received: Stack = {...item, count:amount};
	let kind: 'move'|'split'|'merge'|'swap' = remainder ? 'split' : 'move';
	if (other) {
		if (item.item === other.item) {
			if (amount > other.max - other.count) return {ok:false, reason:'full'};
			received = {...other, count:other.count + amount};
			kind = 'merge';
		} else {
			if (remainder || !accepts(source, other)) return {ok:false, reason:'type'};
			remainder = other;
			kind = 'swap';
		}
	}
	return {ok:true, kind, slots:slots.map(s => s === source ? {...s,stack:remainder} : s === target ? {...s,stack:received} : s)};
}

type Pick = {from: string; item: string; count: number; amount: number};
export function InventorySlots({id, slots, columns = 4, quantity = 'all', onChange, onReject, empty = 'Empty'}: {
	id: string; slots: readonly StackSlot[]; columns?: number; quantity?: 'all'|'half'|number; empty?: string;
	onChange: (slots: StackSlot[], request: MoveRequest) => void; onReject?: (reason: MoveFailure) => void;
}) {
	const [picked, setPicked] = useState<Pick | null>(null);
	const [hover, setHover] = useState('');
	const drag = useRef<{pick: Pick; target?: string} | null>(null);
	// Removing a native drag source can cancel the gesture before dragend.
	// Release the local selection as well, or later clicks stay blocked.
	useLayoutEffect(() => {
		if (!picked) return;
		const source = slots.find(s => s.id === picked.from);
		if (!source?.stack || source.locked) {
			drag.current = null;
			setPicked(null);
			setHover('');
			onReject?.('stale');
		}
	}, [slots, picked]);
	function cancel(e: VaCuusEvent) {
		if (!picked) return;
		drag.current = null;
		setPicked(null);
		setHover('');
		e.preventDefault();
	}
	function pick(slot: StackSlot) {
		if (!slot.stack || slot.locked) return null;
		const {item, count} = slot.stack;
		const amount = quantity === 'all' ? count : quantity === 'half' ? Math.ceil(count / 2) : quantity;
		return {from:slot.id, item, count, amount};
	}
	function result(source: Pick, to: string): MoveResult {
		const now = slots.find(s => s.id === source.from)?.stack;
		if (now?.item !== source.item || now.count !== source.count) return {ok:false, reason:'stale'};
		return moveStack(slots, {...source, to});
	}
	function commit(source: Pick, to?: string) {
		setPicked(null);
		setHover('');
		if (!to || to === source.from) return;
		const move = result(source, to);
		if (move.ok) onChange(move.slots, {from:source.from, amount:source.amount, to});
		else onReject?.(move.reason);
	}
	function activate(slot: StackSlot) {
		if (drag.current || slot.locked) return;
		if (picked) commit(picked, slot.id);
		else setPicked(pick(slot));
	}

	return <FocusGroup id={id} ids={slots.map(s => id + '-' + s.id)} columns={columns}>
		<div class="vc-slots" style={{gridTemplateColumns:'repeat(' + Math.max(1, Math.floor(columns) || 1) + ', 1fr)'}}
			onvacuusback={cancel} onkeydown={e => { if (e.keyIdentifier === 81) cancel(e); }}>
			{slots.map(slot => {
				const source = picked?.from === slot.id;
				const item = slot.stack;
				const info = item ? item.label + ' × ' + item.count : empty;
				const target = hover === slot.id && picked && !source;
				const classes = 'vc-slot' + (source ? ' vc-selected' : '') +
					(target ? result(picked!, slot.id).ok ? ' vc-drop' : ' vc-invalid' : '');
				return <button key={slot.id} id={id + '-' + slot.id} class={classes}
					aria-label={slot.label + ', ' + info} aria-pressed={source} disabled={slot.locked || undefined}
					onClick={() => activate(slot)}
					onDragOver={() => {if (drag.current) setHover(slot.id);}}
					ondragout={() => setHover(old => old === slot.id ? '' : old)}
					ondragdrop={() => { if (drag.current) drag.current.target = slot.id; }}>
					<div class="vc-slot-label">{slot.label}</div>
					{item ? <div class={slot.locked ? 'vc-stack' : 'vc-stack vc-draggable'}
						onDragStart={() => {
							const selection = pick(slot);
							if (selection) { drag.current = {pick:selection}; setPicked(selection); }
						}}
						onDragEnd={() => {
							// RmlUi releases dragdrop before dragend. Mutating the
							// source during dragdrop can suppress dragend altogether.
							const active = drag.current;
							drag.current = null;
							if (active) commit(active.pick, active.target);
						}}>
						{item.icon && <svg class="vc-stack-icon" src={item.icon} aria-hidden="true"/>}
						<div class="vc-stack-count">{source ? item.label + ' × ' + picked!.amount : info}</div>
					</div> : <div class="vc-stack">{empty}</div>}
				</button>;
			})}
		</div>
	</FocusGroup>;
}
