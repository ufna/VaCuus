// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef, useState } from './index.js';
import type { ComponentChildren } from 'preact';

export type Direction = 'left' | 'right' | 'up' | 'down';
export type FocusLinks = Readonly<Record<string, Partial<Record<Direction, string>>>>;

// RmlUi/Core/Input.h:108–122. VaCuusInputMap.cpp:141–173 maps both the
// controller D-pad and the widget's stick repeats to these arrow identifiers.
export function direction(key: number | undefined): Direction | undefined {
	switch (key) {
		case 90: return 'left';
		case 91: return 'up';
		case 92: return 'right';
		case 93: return 'down';
	}
}

// Preact imports lib.dom. Use the actual host's boolean focus contract.
function hostDocument() { return document as unknown as VaCuusDocument | null; }

function enabled(node: VaCuusElement) {
	return node.getAttribute('disabled') == null && node.getAttribute('aria-disabled') !== 'true';
}

export function focusId(id: string) {
	const node = hostDocument()?.getElementById(id);
	if (!node || !enabled(node) || !node.focus({focusVisible:true})) return false;
	node.scrollIntoView?.({block:'nearest',inline:'nearest',behavior:'instant'});
	return true;
}

// The facade checks computed tab-index. A newly inserted child can fail that
// check until the next layout pass. Returning the disposer also handles a route
// being popped before the deferred focus request has run.
export function afterLayout(fn: () => void) {
	let active = true;
	let request = requestAnimationFrame(() => {
		if (active) request = requestAnimationFrame(() => { if (active) fn(); });
	});
	return () => { active = false; cancelAnimationFrame(request); };
}

export function adjacent(index: number, count: number, columns: number, dir: Direction, wrap: boolean) {
	const row = Math.floor(index / columns) * columns;
	const column = index % columns;
	const last = Math.min(row + columns, count) - 1;
	switch (dir) {
		case 'left': return column > 0 ? index - 1 : wrap ? last : index;
		case 'right': return index < last ? index + 1 : wrap ? row : index;
		case 'up': return row > 0 ? index - columns : wrap ? column + Math.floor((count - 1 - column) / columns) * columns : index;
		case 'down': return index + columns < count ? index + columns : wrap ? column : index;
	}
}

export function FocusGroup({id, ids, columns = 1, links, wrap = false, explicitOnly = false, initial, onMove, children}: {
	id: string; ids: readonly string[]; columns?: number; links?: FocusLinks; wrap?: boolean; explicitOnly?: boolean;
	initial?: string; onMove?: (id: string) => void; children: ComponentChildren;
}) {
	useLayoutEffect(() => {
		if (initial) return afterLayout(() => { if (!focusId(initial)) ids.some(focusId); });
	}, [initial]);
	function move(e: VaCuusEvent) {
		const dir = direction(e.keyIdentifier);
		if (!dir || !e.target) return;
		const from = e.target.id;
		const start = ids.indexOf(from);
		if (start < 0) return;
		const width = Number.isFinite(columns) ? Math.max(1, Math.floor(columns)) : 1;
		let current = start;
		const seen = new Set([start]);
		for (;;) {
			const explicit = links?.[ids[current]]?.[dir];
			if (explicitOnly && !explicit) return;
			current = explicit ? ids.indexOf(explicit) : adjacent(current, ids.length, width, dir, wrap);
			if (current < 0 || seen.has(current)) return;
			seen.add(current);
			if (focusId(ids[current])) {
				e.preventDefault();
				onMove?.(ids[current]);
				return;
			}
		}
	}
	return <div class="vc-focus-group" id={id} onkeydown={move}>{children}</div>;
}

export type Router = {
	current: string; depth: number;
	push: (name: string, originId?: string) => boolean;
	replace: (name: string) => boolean;
	back: () => boolean;
	reset: (name: string) => boolean;
};
export type Screen = {render: (router: Router) => ComponentChildren; focus?: string; modal?: boolean};
type Entry = {name: string; focus?: string};

function within(node: VaCuusElement | null | undefined, root: VaCuusElement) {
	while (node) {
		if (node === root) return true;
		node = node.parentNode;
	}
	return false;
}

const controls = 'button, input, select, textarea, [data-vc-focus]';

function focusedId(root: VaCuusElement | null | undefined) {
	// RmlUi marks the ancestors of the focus leaf as :focus as well.
	const path = root?.querySelectorAll(':focus') ?? [];
	return path[path.length - 1]?.id;
}

export function ScreenRouter({id, initial, screens, onChange, overlay}: {
	id: string; initial: string; screens: Readonly<Record<string, Screen>>;
	onChange?: (name: string) => void; overlay?: (name: string) => ComponentChildren;
}) {
	const [stack, set] = useState<Entry[]>(() => [{name:initial}]);
	const latest = useRef(stack);
	const top = stack.length - 1;
	const current = stack[top].name;
	function known(name: string) { return Object.prototype.hasOwnProperty.call(screens, name); }
	if (!stack.every(entry => known(entry.name))) throw new Error('Undefined route in ' + id);
	useLayoutEffect(() => afterLayout(() => {
		const panel = hostDocument()?.getElementById(id + '-' + current);
		if (!panel) return;
		const preferred = stack[top].focus;
		const fallback = screens[current].focus;
		for (const target of [preferred, fallback]) {
			if (target && within(hostDocument()?.getElementById(target),panel) && focusId(target)) return;
		}
		for (const el of panel.querySelectorAll(controls)) {
			if (enabled(el) && el.focus({focusVisible:true})) return;
		}
	}), [stack]);

	function commit(entries: Entry[]) {
		latest.current = entries;
		set(entries);
		onChange?.(entries[entries.length - 1].name);
		return true;
	}
	function back() {
		const entries = latest.current;
		return entries.length > 1 && commit(entries.slice(0, -1));
	}
	function push(name: string, originId?: string) {
		const entries = latest.current;
		if (!known(name) || entries.some(entry => entry.name === name)) return false;
		const prev = entries[entries.length - 1].name;
		const origin = originId ?? focusedId(hostDocument()?.getElementById(id + '-' + prev));
		return commit([...entries.slice(0,-1), {name:prev, focus:origin}, {name}]);
	}
	function replace(name: string) {
		const prefix = latest.current.slice(0, -1);
		return known(name) && !prefix.some(entry => entry.name === name) && commit([...prefix, {name}]);
	}
	const router = {current, depth:stack.length, push, replace, back,
		reset:(name: string) => known(name) && commit([{name}])};
	function handleBack(event: VaCuusEvent) {
		if (back()) event.preventDefault();
	}
	function keyboard(e: VaCuusEvent) {
		if (e.keyIdentifier === 81) handleBack(e);
		if (e.keyIdentifier !== 70 || !screens[current].modal) return;
		// Trap Tab even when the host document contains unrelated controls.
		e.preventDefault();
		const panel = hostDocument()?.getElementById(id + '-' + current);
		const nodes = panel?.querySelectorAll(controls).filter(enabled) ?? [];
		const cursor = nodes.findIndex(node => node === e.target);
		for (let i=1; i<=nodes.length; i++) {
			const index = (cursor + (e.shiftKey ? -i : i) + nodes.length) % nodes.length;
			if (nodes[index]?.focus({focusVisible:true})) break;
		}
	}
	let visible = top;
	while (visible > 0 && screens[stack[visible].name].modal) visible--;
	return <div class="vc-router" id={id} onkeydown={keyboard}
		onvacuusback={handleBack}>
		{stack.map(({name}, i) => {
			const screen = screens[name];
			const active = i === top;
			const classes = 'vc-screen' + (screen.modal ? ' vc-modal' : '') +
				(i < visible ? ' vc-suspended' : active ? '' : ' vc-underlay');
			return <div id={id + '-' + name} key={name} class={classes}
				role={screen.modal ? 'dialog' : undefined}
				aria-modal={screen.modal && active ? 'true' : undefined} aria-hidden={!active ? 'true' : undefined}>
				{screen.render(router)}
			</div>;
		})}
		{overlay?.(current)}
	</div>;
}
