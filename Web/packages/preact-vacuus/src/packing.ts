// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import type { StatRow } from './comparison';

export type GridCell = readonly [number, number];
export type GridRotation = 0 | 90 | 180 | 270;
export type GridItem = {
	id: string; label: string; shape: readonly GridCell[]; icon?: string; slot?: string;
	stats?: readonly Omit<StatRow, 'base'>[];
};
export type EquipmentSlot = {id: string; label: string};
export type GridPlacement = {id: string; rotation?: GridRotation} & ({x: number; y: number} | {slot: string});
export type GridLayout = {
	columns: number; rows: number; items: readonly GridItem[];
	placements: readonly GridPlacement[]; slots?: readonly EquipmentSlot[];
};
export type PlacementFailure = 'duplicate' | 'missing' | 'shape' | 'bounds' | 'occupied' | 'slot' | 'stale';
export type PlacementResult = {ok: true; placements: GridPlacement[]} | {ok: false; reason: PlacementFailure};

// Preserve cell order through a turn so a drag can keep the grabbed square
// under the pointer even if the top-left corner of the bounding box is empty.
export function rotateShape(shape: readonly GridCell[], rotation: GridRotation = 0): GridCell[] {
	if (![0,90,180,270].includes(rotation)) return [];
	let left = Infinity, top = Infinity;
	const seen = new Set<string>();
	const cells: GridCell[] = [];
	for (const [x, y] of shape) {
		const key = x+','+y;
		if (!Number.isSafeInteger(x) || !Number.isSafeInteger(y) || seen.has(key)) return [];
		seen.add(key);
		const [u, v] = rotation === 90 ? [-y, x] : rotation === 180 ? [-x, -y] : rotation === 270 ? [y, -x] : [x, y];
		cells.push([u,v]);
		left = Math.min(left,u);
		top = Math.min(top,v);
	}
	return cells.map(([x,y]) => [x-left,y-top]);
}

type Occupant = {item: GridItem; placement: GridPlacement; anchor: number};
type Board = {ok: true; cells: Map<number, Occupant>; equipped: Map<string, Occupant>};

export function inspectGrid({columns, rows, items, slots = [], placements}: GridLayout):
	Board | {ok:false; reason: PlacementFailure} {
	if (columns < 1 || rows < 1 || !Number.isSafeInteger(columns) || !Number.isSafeInteger(rows) ||
		!Number.isSafeInteger(columns*rows)) return {ok:false, reason:'bounds'};
	const catalog = new Map(items.map(item => [item.id, item]));
	const equipment = new Set(slots.map(slot => slot.id));
	const used = new Set<string>();
	if (catalog.size !== items.length || equipment.size !== slots.length) return {ok:false, reason:'duplicate'};
	const cells = new Map<number, Occupant>();
	const equipped = new Map<string, Occupant>();
	for (const placement of placements) {
		const item = catalog.get(placement.id);
		if (!item) return {ok:false, reason:'missing'};
		if (used.has(item.id)) return {ok:false, reason:'duplicate'};
		used.add(item.id);
		const shape = rotateShape(item.shape, placement.rotation);
		if (!shape.length) return {ok:false, reason:'shape'};
		if ('slot' in placement) {
			if (!equipment.has(placement.slot) || item.slot !== placement.slot) return {ok:false, reason:'slot'};
			if (equipped.has(placement.slot)) return {ok:false, reason:'occupied'};
			equipped.set(placement.slot, {item,placement,anchor:0});
		} else {
			for (let anchor = 0; anchor < shape.length; anchor++) {
				const x = placement.x + shape[anchor][0], y = placement.y + shape[anchor][1];
				if (!Number.isSafeInteger(x) || !Number.isSafeInteger(y) || x < 0 || y < 0 || x >= columns || y >= rows)
					return {ok:false, reason:'bounds'};
				const key = y * columns + x;
				if (cells.has(key)) return {ok:false, reason:'occupied'};
				cells.set(key, {item,placement,anchor});
			}
		}
	}
	return {ok:true, cells, equipped};
}

// Equipping over an occupied slot returns the previous item to the
// candidate's origin. Validate the complete result before publishing either.
export function placeItem(layout: GridLayout, destination: GridPlacement): PlacementResult {
	const source = layout.placements.find(p => p.id === destination.id);
	const replaced = 'slot' in destination && source && !('slot' in source)
		? layout.placements.find(p => 'slot' in p && p.slot === destination.slot) : undefined;
	const placements = layout.placements.map(p => {
		if (p === source) return destination;
		if (p === replaced && source && !('slot' in source))
			return {id:p.id, x:source.x, y:source.y, rotation:p.rotation};
		return p;
	});
	if (!source) placements.push(destination);
	const result = inspectGrid({...layout, placements});
	return result.ok ? {ok:true, placements} : result;
}

export function compareItems(item: GridItem, equipped?: GridItem): StatRow[] {
	const base = new Map(equipped?.stats?.map(stat => [stat.id,stat.value]));
	return (item.stats ?? []).map(stat => ({...stat, base:base.get(stat.id) ?? 0}));
}
