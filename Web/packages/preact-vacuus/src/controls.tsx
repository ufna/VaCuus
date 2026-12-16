// Copyright 2026 Vladimir Alyamkin. All Rights Reserved.
import { h } from './index.js';
import { PromptButton, type InputPromptProps } from './input-prompt';
import { textScale, type PlayerPreferences } from './preferences';

type Control = {id: string; label: string; disabled?: boolean};
export function Toggle({id, label, disabled, checked, onChange}: Control & {
	checked: boolean; onChange: (checked: boolean) => void;
}) {
	return <button class={'vc-toggle' + (checked ? ' vc-on' : '')} id={id} role="switch"
		aria-label={label} aria-checked={String(checked)} disabled={disabled || undefined}
		onClick={disabled ? undefined : () => onChange(!checked)}>
		<span class="vc-switch" aria-hidden="true"><span class="vc-knob"/></span>
		<span>{label}</span>
	</button>;
}

function clamp(value: number, min: number, max: number) {
	return Math.max(min, Math.min(max, Number.isFinite(value) ? value : min));
}

export function Stepper({id, label, value, min, max, step = 1, disabled, onChange, format = String,
	decrease = 'Decrease', increase = 'Increase'}: Control & {
	value: number; min: number; max: number; step?: number; onChange: (value: number) => void;
	format?: (value: number) => string; decrease?: string; increase?: string;
}) {
	const low = Number.isFinite(min) ? min : 0;
	const high = Number.isFinite(max) && max > low ? max : low;
	const amount = clamp(value, low, high);
	const increment = Number.isFinite(step) && step > 0 ? step : 1;
	function adjust(direction: number) {
		const next = clamp(Number((amount + increment * direction).toPrecision(12)), low, high);
		const unavailable = disabled || next === amount;
		const action = direction > 0 ? increase : decrease;
		return <button id={id + (direction > 0 ? '-more' : '-less')} class="vc-adjust" disabled={unavailable || undefined}
			aria-label={action + ' ' + label} onClick={unavailable ? undefined : () => onChange(next)}>
			{direction > 0 ? '+' : '-'}
		</button>;
	}
	const displayed = format(amount);
	return <div class="vc-stepper" id={id}>
		<span class="vc-setting-name">{label}</span>{adjust(-1)}
		<span class="vc-step-value" aria-label={label + ' ' + displayed}>{displayed}</span>{adjust(1)}
	</div>;
}

export function PlayerSettings({id, value, onChange, labels = {}}: {
	id: string; value: PlayerPreferences; onChange: (value: PlayerPreferences) => void;
	labels?: Partial<Record<keyof PlayerPreferences | 'decrease' | 'increase', string>>;
}) {
	const switches = [
		['reducedMotion', 'Reduce motion'], ['instantText', 'Instant text'], ['highContrast', 'High contrast'],
	] as const;
	return <div id={id} class="vc-settings">
		{switches.map(([key, fallback]) => <Toggle key={key} id={id + '-' + key}
			label={labels[key] ?? fallback} checked={value[key]}
			onChange={v => onChange({...value, [key]: v})}/>)}
		<Stepper id={id + '-textScale'} label={labels.textScale ?? 'Text size'}
			value={textScale(value.textScale)} min={.75} max={2} step={.25} format={n => Math.round(n * 100) + '%'}
			decrease={labels.decrease} increase={labels.increase}
			onChange={textScale => onChange({...value, textScale})}/>
	</div>;
}

export type Tab = {id: string; label: string; disabled?: boolean};
export function TabBar({id, items, selected, onSelect}: {
	id: string; items: readonly Tab[]; selected: string; onSelect: (id: string) => void;
}) {
	return <div class="vc-tabs" id={id} role="group">
		{items.map(item => <button key={item.id} id={id + '-' + item.id}
			class={item.id === selected ? 'vc-tab vc-selected' : 'vc-tab'}
			aria-label={item.label} aria-pressed={String(item.id === selected)}
			disabled={item.disabled || undefined}
			onClick={item.disabled || item.id === selected ? undefined : () => onSelect(item.id)}>
			{item.label}
		</button>)}
	</div>;
}

export type HotbarItem = InputPromptProps & {
	disabled?: boolean; remainingMs?: number; charges?: number;
};

export function Hotbar({id, items, onActivate, seconds = 's'}: {
	id: string; items: readonly HotbarItem[]; onActivate: (id: string) => void; seconds?: string;
}) {
	return <div class="vc-hotbar" id={id}>
		{items.map(item => {
			const {charges, remainingMs, disabled, ...props} = item;
			const cooldown = Number.isFinite(remainingMs) ? Math.ceil(Math.max(0, remainingMs!) / 1000) : 0;
			const count = Number.isFinite(charges) ? Math.max(0, Math.floor(charges!)) : undefined;
			const suffix = cooldown ? ' · ' + cooldown + seconds : count === undefined ? '' : ' × ' + count;
			return <PromptButton {...props} key={item.id} id={id + '-' + item.id} label={item.label + suffix}
				disabled={!!disabled || !!cooldown || count === 0} onPress={() => onActivate(item.id)}/>;
		})}
	</div>;
}

export type Score = {id: string; name: string; value: number};
export function Leaderboard({id, entries, local, ascending = false, limit = 10, format = String}: {
	id: string; entries: readonly Score[]; local?: string; ascending?: boolean; limit?: number; format?: (score: number) => string;
}) {
	const sorted = entries.filter(row => Number.isFinite(row.value))
		.sort((a,b) => ascending ? a.value - b.value : b.value - a.value);
	const shown = Math.max(0, Math.floor(limit));
	let rank = 0;
	return <div class="vc-leaderboard" id={id}>
		{sorted.map((row, i) => {
			if (!i || row.value !== sorted[i-1].value) rank = i + 1;
			if (i >= shown && row.id !== local) return null;
			const score = format(row.value);
			return <div key={row.id} class={'vc-score' + (row.id === local ? ' vc-local' : '')}
				id={id + '-' + row.id} aria-label={[rank, row.name, score].join(', ')}>
				<span class="vc-rank">{rank}</span>{row.name}<span class="vc-score-value">{score}</span>
			</div>;
		})}
	</div>;
}

export function SegmentedMeter({id, label, value, max, segments, unit = ''}: {
	id: string; label: string; value: number; max: number; segments: number; unit?: string;
}) {
	const total = Number.isFinite(max) && max > 0 ? max : 0;
	const amount = clamp(value, 0, total);
	const count = Math.floor(clamp(segments, 1, 100));
	const filled = total ? amount / total * count : 0;
	const caption = amount + ' / ' + total + unit;
	return <div id={id} class="vc-segmented" role="meter" aria-label={label + ' ' + caption}
		aria-valuemin="0" aria-valuenow={amount} aria-valuemax={total}>
		<div class="vc-caption">{label}<span class="vc-value">{caption}</span></div>
		<div class="vc-segments" aria-hidden="true">
			{Array.from({length: count}, (_, i) =>
				<div key={i} class="vc-segment"><div class="vc-fill" style={{width: 100 * clamp(filled - i, 0, 1) + '%'}}/></div>)}
		</div>
	</div>;
}
