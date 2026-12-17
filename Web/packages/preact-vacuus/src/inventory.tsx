// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import { FocusGroup, focusId, type Direction } from './focus';
import { StatComparison } from './comparison';
import { compareItems, inspectGrid, placeItem, rotateShape } from './packing';
import type { GridItem, GridLayout, GridPlacement, GridRotation, PlacementFailure } from './packing';

export type GridInventoryProps = GridLayout & {
	id: string; cellSize?: number; emptyLabel?: string; rotateLabel?: string; cancelLabel?: string;
	onChange: (placements: GridPlacement[], destination: GridPlacement) => void;
	onReject?: (reason: PlacementFailure) => void;
	onCompare?: (candidate: GridItem, equipped?: GridItem) => void;
};

type Target = number | string;
type Picked = {origin: Target; item: GridItem; placement: GridPlacement; anchor: number; rotation: GridRotation};

function sameLocation(a: GridPlacement, b: GridPlacement) {
	return a.id === b.id && (a.rotation ?? 0) === (b.rotation ?? 0) &&
		('slot' in a ? 'slot' in b && a.slot === b.slot : 'x' in b && a.x === b.x && a.y === b.y);
}

export function GridInventory(props: GridInventoryProps) {
	const {id, columns, rows, slots = [], cellSize = 58, emptyLabel = 'Empty',
		rotateLabel = 'Rotate', cancelLabel = 'Cancel', onChange, onReject, onCompare} = props;
	const board = inspectGrid(props);
	const [picked, setPicked] = useState<Picked | null>(null);
	const [hover, setHover] = useState<Target | undefined>(undefined);
	const drag = useRef<{target?: Target} | null>(null);
	const current = useRef<Picked | null>(null);
	function select(next: Picked | null) {
		current.current = next;
		setPicked(next);
	}
	function clear() {
		drag.current = null;
		select(null);
		setHover(undefined);
	}
	function stale(pick: Picked) {
		const now = props.placements.find(p => p.id === pick.item.id);
		const item = props.items.find(i => i.id === pick.item.id);
		return !board.ok || !now || !sameLocation(now, pick.placement) || !item ||
			item.slot !== pick.item.slot || JSON.stringify(item.shape) !== JSON.stringify(pick.item.shape);
	}
	useLayoutEffect(() => {
		// Deleting a native drag source can suppress dragend completely.
		if (picked && stale(picked)) { clear(); onReject?.('stale'); }
	}, [picked, props.items, props.placements, board.ok]);
	if (!board.ok) throw new Error('Invalid inventory '+id+' ('+board.reason+')');
	const {cells, equipped} = board;
	const size = Number.isFinite(cellSize) && cellSize > 0 ? cellSize : 58;
	const key = (target: Target) => id + (typeof target === 'string' ? '-slot-' : '-cell-') + target;
	const targets = Array.from({length:columns*rows}, (_, i) => i);
	function occupant(target: Target) {
		return typeof target === 'string' ? equipped.get(target) : cells.get(target);
	}
	function pick(target: Target, dragging: boolean) {
		const source = occupant(target);
		if (!source) return;
		const {item,placement} = source;
		const held = current.current;
		const rotation = dragging && held?.item.id === item.id && !stale(held)
			? held.rotation : placement.rotation ?? 0;
		select({...source, origin:target, rotation, placement:{...placement},
			item:{...item,shape:item.shape.map(([x,y])=>[x,y])}});
		setHover(target);
		if (dragging) drag.current = {};
		onCompare?.(item, item.slot ? equipped.get(item.slot)?.item : undefined);
	}
	function destination(pick: Picked, target: Target): GridPlacement {
		const {item,rotation,anchor} = pick;
		if (typeof target === 'string') return {id:item.id, rotation, slot:target};
		const [dx,dy] = rotateShape(item.shape,rotation)[anchor];
		return {id:item.id, rotation, x:target%columns-dx, y:Math.floor(target/columns)-dy};
	}
	function drop(target?: Target) {
		const source = current.current;
		clear();
		if (!source || target === undefined) return;
		if (stale(source)) { onReject?.('stale'); return; }
		const next = destination(source,target);
		if (sameLocation(source.placement,next)) return;
		const result = placeItem(props,next);
		if (result.ok) onChange(result.placements,next);
		else onReject?.(result.reason);
	}
	function rotate() {
		const source = current.current;
		if (source) select({...source,rotation:((source.rotation+90)%360) as GridRotation});
	}
	function returnToSource() {
		const source = current.current;
		clear();
		if (source) focusId(key(source.origin));
	}
	function cancel(event: VaCuusEvent) {
		if (current.current) { event.preventDefault(); returnToSource(); }
	}
	function keyboard(event: VaCuusEvent) {
		if (event.keyIdentifier === 81) cancel(event);
		if (current.current && event.keyIdentifier === 29) { event.preventDefault(); rotate(); }
	}
	const preview = picked && hover !== undefined ? destination(picked,hover) : undefined;
	const highlight = new Set<Target>();
	let valid = false;
	if (preview && picked) {
		valid = placeItem(props,preview).ok;
		if ('slot' in preview) highlight.add(preview.slot);
		else for (const [dx,dy] of rotateShape(picked.item.shape,picked.rotation)) {
			const x = preview.x+dx, y = preview.y+dy;
			if (x >= 0 && x < columns && y >= 0 && y < rows) highlight.add(y*columns+x);
		}
	}
	function tile(target: Target, description: string) {
		const source = occupant(target);
		const item = source?.item;
		const active = !!item && item.id === picked?.item.id;
		const gear = typeof target === 'string';
		const classes = 'vc-pack-tile' + (gear ? ' vc-gear' : '') + (item ? ' vc-filled' : '') +
			(active ? ' vc-selected' : '') + (highlight.has(target) ? valid ? ' vc-drop' : ' vc-invalid' : '');
		function aim() { if (current.current) setHover(target); }
		return <button id={key(target)} key={key(target)} class={classes} data-vc-item={item?.id} aria-pressed={active}
			aria-label={description+', '+(item?.label ?? emptyLabel)}
			onClick={() => {
				if (drag.current) return;
				if (current.current) drop(target);
				else pick(target,false);
			}}
			onFocus={aim} onmousemove={aim} onDragOver={aim}
			ondragout={() => setHover(old => old === target ? undefined : old)}
			ondragdrop={() => { if (drag.current) drag.current.target = target; }}>
			{item ? <div class="vc-pack-piece" onDragStart={() => pick(target,true)}
				onDragEnd={() => {
					// Keep the source mounted through dragdrop. Commit at dragend.
					if (drag.current) drop(drag.current.target);
				}}>
				{gear && <span class="vc-gear-label">{description}</span>}
				{source.anchor === 0 && item.icon && <svg class="vc-piece-icon" src={item.icon} aria-hidden="true"
					style={{transform:'rotate('+(gear ? 0 : source.placement.rotation ?? 0)+'deg)'}}/>}
				{(gear || (!item.icon && source.anchor === 0)) && <span>{item.label}</span>}
			</div> : gear && <span>{description}</span>}
		</button>;
	}
	const candidate = picked && props.items.find(item => item.id === picked.item.id);
	const stats = picked && candidate?.slot && !('slot' in picked.placement)
		? compareItems(candidate,equipped.get(candidate.slot)?.item) : [];

	// The equipment and action rows can be narrower than the bag. Link the
	// nearest control explicitly so every column can reach them with a pad.
	const grid = targets.map(key);
	const gear = slots.map(slot => key(slot.id));
	const tools = picked ? [id+'-rotate', id+'-cancel'] : [];
	const links: Record<string,Partial<Record<Direction,string>>> = {};
	let above = grid.slice(-columns);
	for (const row of [gear,tools]) {
		if (!row.length) continue;
		above.forEach((name,i) => {
			links[name] = {...links[name],down:row[Math.min(i,row.length-1)]};
		});
		row.forEach((name,i) => {
			links[name] = {up:above[Math.min(i,above.length-1)],left:row[i-1] ?? name,right:row[i+1] ?? name,down:name};
		});
		above = row;
	}
	return <FocusGroup id={id} ids={[...grid,...gear,...tools]} columns={columns} links={links}>
		<div class="vc-pack" onkeydown={keyboard} onvacuusback={cancel}>
			<div class="vc-pack-grid" style={{gridTemplateColumns:'repeat('+columns+', '+size+'px)',gridAutoRows:size+'px'}}>
				{targets.map(i => tile(i,(i%columns+1)+', '+(Math.floor(i/columns)+1)))}
			</div>
			{!!slots.length && <div class="vc-gear-slots">{slots.map(slot => tile(slot.id,slot.label))}</div>}
			{picked && <div class="vc-pack-tools">
				<span aria-live="polite">{picked.item.label+' '+picked.rotation+'°'}</span>
				<button id={id+'-rotate'} class="vc-action" onClick={rotate}>{rotateLabel}</button>
				<button id={id+'-cancel'} class="vc-action" onClick={returnToSource}>{cancelLabel}</button>
			</div>}
			{!!stats.length && <StatComparison id={id+'-compare'} rows={stats}/>}
		</div>
	</FocusGroup>;
}
