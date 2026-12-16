// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h } from './index.js';
import { graphemeEnds } from './graphemes';

export type TextRun = string | {
	text: string;
	tone?: 'accent' | 'warning' | 'muted';
	emphasis?: boolean;
};
export type DialogueText = string | readonly TextRun[];

function content(run: TextRun) {
	return typeof run === 'string' ? run : run.text;
}
export function plainText(value: DialogueText): string {
	return typeof value === 'string' ? value : value.map(content).join('');
}

// Assign a whole cluster to the style of its first code point, even when the
// source data changes colour between a base letter and its combining marks.
export function styledRuns(value: DialogueText, text: string, ends: number[]) {
	const runs: {start: number; end: number; classes: string}[] = [];
	let offset = 0, start = 0, cursor = 0;
	if (typeof value !== 'string') for (const run of value) {
		offset += content(run).length;
		while (cursor < ends.length && ends[cursor] <= offset) cursor++;
		const end = !offset ? 0 : ends[cursor - 1] === offset ? offset : ends[cursor] ?? text.length;
		if (end <= start) continue;
		let classes = 'vc-run';
		if (typeof run !== 'string') {
			if (run.tone === 'accent' || run.tone === 'warning' || run.tone === 'muted') classes += ' vc-' + run.tone;
			if (run.emphasis) classes += ' vc-emphasis';
		}
		runs.push({start, end, classes});
		start = end;
	}
	return runs;
}

export function renderRuns(text: string, runs: ReturnType<typeof styledRuns>, limit = text.length) {
	if (!runs.length) return text.slice(0, limit);
	const result = [];
	for (const {start, end, classes} of runs) {
		if (start >= limit) break;
		result.push(<span key={start} class={classes}>{text.slice(start, Math.min(end, limit))}</span>);
	}
	return result;
}

export function RichText({id, text}: {id?: string; text: DialogueText}) {
	const label = plainText(text);
	const runs = typeof text === 'string' ? [] : styledRuns(text, label, graphemeEnds(label));
	return <span id={id} class="vc-rich" aria-label={label}>{renderRuns(label, runs)}</span>;
}
