// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useState } from './index.js';
import type { ComponentChildren } from 'preact';
import { graphemeEnds } from './graphemes';
import { usePlayerPreferences } from './preferences';

type StyledText = {
	tone?: 'accent' | 'warning' | 'muted';
	emphasis?: boolean;
	link?: string;
	tooltip?: string;
	effect?: 'wave' | 'pulse';
} & ({text: string; icon?: string} | {icon: string; alt: string; text?: never});
export type TextRun = string | StyledText;
export type DialogueText = string | readonly TextRun[];
export type RichTextProps = {id?: string; text: DialogueText; onLink?: (id: string) => void};

// Object replacement characters keep a standalone icon to one reveal tick
// even when its accessible name spans many graphemes.
function content(run: TextRun) {
	return typeof run === 'string' ? run : run.text ?? '\ufffc';
}
export function displayText(value: DialogueText): string {
	return typeof value === 'string' ? value : value.map(content).join('');
}
export function plainText(value: DialogueText): string {
	return typeof value === 'string' ? value : value.map(run =>
		typeof run === 'string' ? run : run.text ?? run.alt).join('');
}

// Assign a whole cluster to the style of its first code point, even when the
// source data changes colour between a base letter and its combining marks.
export function styledRuns(value: DialogueText, text: string, ends: number[]) {
	const runs: {start:number; end:number; classes:string; style?:StyledText; glyphs?:number[]; index:number}[] = [];
	let offset = 0, start = 0, cursor = 0, index = 0;
	if (typeof value !== 'string') for (const run of value) {
		const source = index++;
		offset += content(run).length;
		if (offset <= start) continue;
		const first = cursor;
		while (cursor < ends.length && ends[cursor] < offset) cursor++;
		const end = ends[cursor] ?? text.length;
		let classes = 'vc-run';
		const style = typeof run === 'string' ? undefined : run;
		if (style?.tone === 'accent' || style?.tone === 'warning' || style?.tone === 'muted') classes += ' vc-' + style.tone;
		if (style?.emphasis) classes += ' vc-emphasis';
		cursor++;
		runs.push({start, end, classes, style, index:source, glyphs:style?.effect ? ends.slice(first,cursor) : undefined});
		start = end;
	}
	return runs;
}

function ActionRun({id, style, label, classes, onLink, children}: {
	id?:string; style:StyledText; label:string; classes:string; onLink?:RichTextProps['onLink']; children:ComponentChildren;
}) {
	const [hover, setHover] = useState(false);
	const [focus, setFocus] = useState(false);
	const visible = !!style.tooltip && (hover || focus);
	const tip = id && id+'-tip';
	function dismiss(e: VaCuusEvent) {
		if (visible) { setFocus(false); setHover(false); e.preventDefault(); }
	}
	return <button class={classes+' vc-inline-action'} id={id} role={style.link ? 'link' : 'button'}
		aria-label={label} aria-describedby={visible ? tip : undefined}
		onMouseOver={() => setHover(true)} onmouseout={() => setHover(false)}
		onFocus={() => setFocus(true)} onBlur={() => setFocus(false)}
		onkeydown={e => { if (e.keyIdentifier === 81) dismiss(e); }} onvacuusback={dismiss}
		onClick={() => { if (style.link) onLink?.(style.link); else setFocus(true); }}>
		{children}
		{visible && <span class="vc-inline-tip" id={tip} role="tooltip">{style.tooltip}</span>}
	</button>;
}

export function renderRuns(text: string, runs: ReturnType<typeof styledRuns>, limit = text.length,
	reducedMotion = false, actions?: RichTextProps) {
	if (!runs.length) return text.slice(0, limit);
	const result = [];
	for (const {start, end, classes, style, glyphs, index} of runs) {
		if (start >= limit) break;
		const stop = Math.min(end,limit);
		const label = style && style.text === undefined ? style.alt : text.slice(start,stop);
		const children: ComponentChildren[] = [];
		if (style?.icon) children.push(<svg class="vc-inline-icon" src={style.icon} aria-hidden="true"/>);
		if (style && style.text === undefined) {
			if (!style.icon) children.push(label);
		} else if (!reducedMotion && glyphs && (style?.effect === 'wave' || style?.effect === 'pulse')) {
			let from = start;
			for (let i=0; i<glyphs.length && glyphs[i]<=stop; i++) {
				const glyph = text.slice(from,glyphs[i]);
				const animation = '.55s '+(i%12*.08).toFixed(2)+'s sine-in-out infinite alternate vc-'+style.effect;
				children.push(/^\s+$/.test(glyph) ? glyph :
					<span class="vc-glyph" key={from} style={{animation}}>{glyph}</span>);
				from = glyphs[i];
			}
		} else children.push(label);
		const id = actions?.id && actions.id+'-run-'+index;
		result.push(actions && style && (style.tooltip || (style.link && actions.onLink)) ?
			<ActionRun key={start} id={id} style={style} classes={classes} label={label} onLink={actions.onLink}>
				{children}
			</ActionRun> : <span key={start} id={id} class={classes}>{children}</span>);
	}
	return result;
}

export function RichText(props: RichTextProps) {
	const {reducedMotion} = usePlayerPreferences();
	const text = displayText(props.text);
	const runs = typeof props.text === 'string' ? [] : styledRuns(props.text, text, graphemeEnds(text));
	return <span id={props.id} class="vc-rich" aria-label={plainText(props.text)}>
		{renderRuns(text, runs, text.length, reducedMotion, props)}
	</span>;
}
