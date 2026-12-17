// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h } from './index.js';

export type StatRow = {
	id: string; label: string; value: number; base: number; max: number;
	min?: number; unit?: string; lowerIsBetter?: boolean;
};
export type StatComparisonProps = {id: string; rows: readonly StatRow[]; label?: string};

export function StatComparison({id, rows, label = 'Comparison'}: StatComparisonProps) {
	return <div id={id} class="vc-comparison" role="group" aria-label={label}>
		{rows.map(({id:key, label:name, value, base, min = 0, max, unit = '', lowerIsBetter}) => {
			const range = max - min;
			const valid = Number.isFinite(value - base) && Number.isFinite(range) && range > 0;
			const percent = (n: number) => valid ? Math.min(100, Math.max(0, (n-min) / range * 100)) : 0;
			const before = percent(base), after = percent(value);
			const delta = valid ? Number((value-base).toFixed(3)) : 0;
			const change = !delta ? '' : (delta > 0) !== !!lowerIsBetter ? ' vc-gain' : ' vc-loss';
			const amount = valid ? value + unit : '—';
			const diff = valid ? (delta > 0 ? '+' : '') + delta + unit : '';
			return <div id={id+'-'+key} key={key} class={'vc-stat'+change}
				aria-label={name+' '+amount+(valid ? ', '+diff : '')}>
				<div class="vc-stat-caption">{name}<span class="vc-stat-number">{amount}
					<span class="vc-stat-delta">{diff}</span></span></div>
				<div class="vc-stat-track" aria-hidden="true">
					<div class="vc-stat-fill" style={{width:Math.min(before,after)+'%'}}/>
					<div class="vc-stat-change" style={{left:Math.min(before,after)+'%',width:Math.abs(after-before)+'%'}}/>
				</div>
			</div>;
		})}
	</div>;
}
