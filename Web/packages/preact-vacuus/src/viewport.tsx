// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useState } from './index.js';
import type { ComponentChildren } from 'preact';
import { usePlayerPreferences } from './preferences';

export type Insets = {left: number; top: number; right: number; bottom: number};
export type ViewSize = {width: number; height: number; safeArea?: Partial<Insets>};
export type ViewLayout = {
	left: number; top: number; width: number; height: number; aspect: number;
	compact: boolean; ultrawide: boolean;
};
type LayoutOptions = {insets?: Partial<Insets>; compactAt?: number; ultrawideAt?: number; maxAspect?: number};

function size(n?: number) { return Number.isFinite(n) ? Math.max(0, n!) : 0; }

export function safeLayout(view: ViewSize, {insets, compactAt = 900, ultrawideAt = 2, maxAspect}: LayoutOptions = {}): ViewLayout {
	const margins = {...view.safeArea, ...insets};
	const left = Math.min(size(margins.left), size(view.width));
	const top = Math.min(size(margins.top), size(view.height));
	const available = Math.max(0, size(view.width) - left - size(margins.right));
	const height = Math.max(0, size(view.height) - top - size(margins.bottom));
	const aspect = height > 0 ? available / height : 0;
	const width = size(maxAspect) ? Math.min(available, height * maxAspect!) : available;
	return {left:left + (available - width) / 2, top, width, height, aspect,
		compact:width < compactAt, ultrawide:aspect >= ultrawideAt};
}

function hostView(): ViewSize {
	return typeof vacuus === 'undefined' ? {width:0,height:0} : vacuus.view;
}
export function useViewport(override?: ViewSize) {
	const [view, set] = useState<ViewSize>(() => override ?? hostView());
	useLayoutEffect(() => {
		if (override || typeof document === 'undefined' || !document) return;
		const doc = document;
		const refresh = () => set(hostView());
		doc.addEventListener('resize', refresh);
		refresh();
		return () => doc.removeEventListener('resize', refresh);
	}, [!!override]);
	return override ?? view;
}

export type GameTokens = {panel: string; border: string; text: string; accent: string; focus: string; gap: string; radius: string};
export const defaultTokens: Readonly<GameTokens> = {
	panel:'#10243e', border:'#345674', text:'#ffffff', accent:'#72e5e9', focus:'#ffdc36', gap:'8dp', radius:'6dp',
};

export function SafeArea({id, view, tokens, children, ...options}: LayoutOptions & {
	id: string; view?: ViewSize; tokens?: Partial<GameTokens>;
	children: ComponentChildren | ((layout: ViewLayout) => ComponentChildren);
}) {
	const rect = safeLayout(useViewport(view), options);
	const {highContrast} = usePlayerPreferences();
	const palette = {...defaultTokens, ...tokens};
	if (highContrast) Object.assign(palette, {panel:'#000',border:'#fff',text:'#fff',accent:'#ff0',focus:'#0ff'});
	const style: Record<string,string> = {
		left:rect.left + 'px', top:rect.top + 'px', width:rect.width + 'px', height:rect.height + 'px',
	};
	for (const [name,value] of Object.entries(palette)) style['--vc-' + name] = value;
	const classes = 'vc-safe' + (rect.compact ? ' vc-compact' : '') + (rect.ultrawide ? ' vc-ultrawide' : '');
	return <div class={classes} id={id} style={style}>
		{typeof children === 'function' ? children(rect) : children}
	</div>;
}
