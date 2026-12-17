// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import type { ComponentChildren } from 'preact';
import { adjacent, afterLayout, direction, focusId } from './focus';

export type VirtualRange = {
	/** Zero-based item offsets. end is exclusive and includes overscan. */
	start: number; end: number; firstVisible: number; lastVisible: number;
};
export type VirtualListProps = {
	id: string; label: string; count: number; rowHeight: number; height: number; overscan?: number;
	scrollToIndex?: number; seekKey?: number | string; selected?: number;
	exit?: (dir: 'up'|'down'|'left'|'right', index: number) => string | undefined;
	itemKey?: (index: number) => string | number;
	itemLabel?: (index: number) => string;
	onSelect?: (index: number) => void; onRange?: (range: VirtualRange) => void;
	children: (index: number) => ComponentChildren;
};
export type VirtualGridProps = VirtualListProps & {columns: number};

function integer(n: number, min: number, max: number) {
	return Number.isFinite(n) ? Math.min(max, Math.max(min, Math.floor(n))) : min;
}

// Bound work by visible geometry. No slice, map or filter over the full dataset.
export function virtualRange({count, columns, height, rowHeight, overscan = 2}: Pick<VirtualGridProps,
	'count' | 'columns' | 'height' | 'rowHeight' | 'overscan'>, scrollTop: number) {
	const n = integer(count, 0, Number.MAX_SAFE_INTEGER);
	const width = integer(columns, 1, 128);
	const step = integer(rowHeight, 1, 16384);
	const viewport = integer(height, 1, 16384);
	const extra = integer(overscan, 0, 32);
	const total = step * Math.ceil(n / width);
	const max = Math.max(0, total - viewport);
	const offset = integer(scrollTop, 0, max);
	const first = Math.floor(offset / step);
	const after = Math.ceil((offset + viewport) / step);
	const range: VirtualRange = {
		start: Math.max(0, first - extra) * width, end: Math.min(n, (after + extra) * width),
		firstVisible: first * width, lastVisible: Math.min(n, after * width) - 1,
	};
	return {n, width, step, viewport, total, max, offset, range};
}

export function VirtualGrid(props: VirtualGridProps) {
	const {id, label, onSelect, onRange, selected, scrollToIndex, itemLabel, itemKey, children} = props;
	const node = useRef<HTMLDivElement | null>(null);
	const [scroll, setScroll] = useState(0);
	const {n, width, step, viewport, total, max, offset, range} = virtualRange(props, scroll);
	const pending = useRef<(() => void) | null>(null);
	const requested = useRef<number | null>(null);
	const target = scrollToIndex === undefined || !n ? undefined : integer(scrollToIndex, 0, n - 1);
	function cancel() {
		pending.current?.();
		pending.current = null;
		requested.current = null;
	}

	function sync() {
		const actual = node.current?.scrollTop;
		if (typeof actual === 'number' && Number.isFinite(actual)) setScroll(Math.floor(actual));
	}
	function scrollTo(next: number) {
		const desired = integer(next, 0, max);
		setScroll(desired);
		if (node.current) node.current.scrollTop = desired;
	}

	useLayoutEffect(() => {
		// Native scrollTop clamps against the last committed layout. Retry the
		// initial seek after layout when mounting or replacing a shorter dataset.
		const desired = target === undefined ? offset : Math.min(max, Math.floor(target / width) * step);
		scrollTo(desired);
		const dispose = afterLayout(() => {
			if (node.current && node.current.scrollTop !== desired && requested.current === null) {
				if (target !== undefined) scrollTo(desired);
				else sync();
			}
		});
		return () => { dispose(); cancel(); };
	}, [target, width, n, viewport, step, props.seekKey]);

	useLayoutEffect(() => {
		onRange?.(range);
	}, [range.start, range.end, range.firstVisible, range.lastVisible]);

	function navigate(e: VaCuusEvent) {
		if (!onSelect || !n) return;
		const key = e.keyIdentifier;
		const dir = direction(key);
		const from = requested.current ?? Number(e.target?.getAttribute('data-vc-index') ?? -1);
		if (from < 0 || from >= n) return;
		const page = Math.max(1, Math.floor(viewport / step)) * width;
		const next = dir ? adjacent(from, n, width, dir, false) : key === 89 ? 0 : key === 88 ? n - 1 :
			key === 86 ? Math.max(0, from - page) : key === 87 ? Math.min(n - 1, from + page) : from;
		if (next === from) {
			const leave = dir && props.exit?.(dir,from);
			if (leave && focusId(leave)) e.preventDefault();
			return;
		}
		e.preventDefault();
		cancel();
		const top = Math.floor(next / width) * step;
		if (top < offset || top + step > offset + viewport) {
			scrollTo(top < offset ? top : top + step - viewport);
		}
		const focus = () => focusId(id + '-' + next);
		if (!focus()) {
			requested.current = next;
			pending.current = afterLayout(() => {
				requested.current = null;
				pending.current = null;
				focus();
			});
		}
	}

	const cells = [];
	for (let i=range.start; i<range.end; i++) {
		const index = i;
		const style = {
			top: Math.floor(i / width) * step + 'px', height: step + 'px',
			left: 100 * (i % width) / width + '%', width: 100 / width + '%',
		};
		const attributes = {
			key:itemKey?.(i) ?? i, id:id + '-' + i, style, 'data-vc-index':i,
			'aria-posinset':i + 1, 'aria-setsize':n, 'aria-label':itemLabel?.(i),
			class:'vc-virtual-cell' + (i === selected ? ' vc-selected' : ''),
		};
		cells.push(onSelect
			? <button {...attributes} aria-pressed={selected === undefined ? undefined : i === selected}
				onClick={() => onSelect(index)}>{children(i)}</button>
			: <div {...attributes} role="listitem">{children(i)}</div>);
	}
	return <div id={id} ref={node} role="list" class="vc-virtual" title={label}
		style={{height:viewport + 'px'}} onScroll={sync} onkeydown={navigate}>
		<div class="vc-virtual-space" style={{height:total + 'px'}}>{cells}</div>
	</div>;
}

export function VirtualList(props: VirtualListProps) {
	return <VirtualGrid {...props} columns={1}/>;
}
