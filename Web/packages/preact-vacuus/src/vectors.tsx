// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h, useLayoutEffect, useRef } from './index.js';
import { usePlayerPreferences } from './preferences';

type Graphic = {id: string; label: string; color?: string; stroke?: number};
type Dial = Graphic & {value: number; min?: number; max: number; size?: number; start?: number; sweep?: number; unit?: string};
const cyan = '#59e5ff', yellow = '#ffdc33', navy = '#315272';
function bounded(n: number, min: number, max: number, fallback: number) {
	return Number.isFinite(n) ? Math.min(max, Math.max(min, n)) : fallback;
}
function dimension(n: number | undefined, fallback: number) {
	return Math.round(bounded(n ?? fallback, 8, 2048, fallback));
}
function ratio(n: number) { return bounded(n, 0, 1, 0); }
function num(n: number) { return Math.round(n * 100) / 100; }
function point(x: number, y: number) { return num(x) + ',' + num(y); }
function polar(center: number, r: number, degrees: number) {
	const angle = degrees * Math.PI / 180;
	return point(center + r * Math.cos(angle), center + r * Math.sin(angle));
}
function usePen({color, stroke}: Graphic) {
	const {highContrast} = usePlayerPreferences();
	const safe = color && /^#(?:[\da-f]{3}|[\da-f]{6})$/i.test(color) ? color : cyan;
	return {ink: highContrast ? '#ffff00' : safe, track: highContrast ? '#888888' : navy,
		width: bounded(stroke ?? 4, .5, 64, 4), bright: highContrast ? '#ffffff' : yellow};
}

// ElementSVG::SetInnerRML owns the SVG document. Set its content only after
// insertion and only when geometry changes. Labels remain DOM attributes.
// Every interpolated value is numeric, a validated colour, or a path token.
function GraphicView({id, label, width, height, xml}: {
	id: string; label: string; width: number; height: number; xml: string;
}) {
	const node = useRef<SVGSVGElement & {innerRML: string} | null>(null);
	useLayoutEffect(() => {
		if (node.current) node.current.innerRML = xml;
	}, [xml, width, height]);
	return <svg ref={node} class="vc-graphic" id={id} role="img" aria-label={label}
		width={width} height={height} viewBox={'0 0 ' + width + ' ' + height}/>;
}

function path(d: string, color: string, width: number, fill = 'none') {
	return d ? '<path d="' + d + '" fill="' + fill + '" stroke="' + color + '" stroke-width="' + width +
		'" stroke-linecap="round" stroke-linejoin="round"/>' : '';
}

function arc(c: number, r: number, start: number, sweep: number) {
	if (Math.abs(sweep) < .001) return '';
	let d = 'M' + polar(c, r, start);
	const steps = Math.ceil(Math.abs(sweep) / 180);
	// A full circle has coincident endpoints and needs two SVG arc commands.
	for (let i=1; i<=steps; i++) {
		d += ' A' + num(r) + ' ' + num(r) + ' 0 0 ' + (sweep > 0 ? 1 : 0) + ' ' + polar(c, r, start + sweep * i / steps);
	}
	return d;
}

function dial(props: Dial, start: number, sweep: number) {
	const size = dimension(props.size, 160);
	const low = Number.isFinite(props.min) ? props.min! : 0;
	const high = Number.isFinite(props.max) ? Math.max(low, props.max) : low;
	const value = bounded(props.value, low, high, low);
	const unit = props.unit ?? '';
	return {
		size, c: size / 2, fraction: high > low ? ratio((value - low) / (high - low)) : 0,
		start: bounded(props.start ?? start, -360, 360, start),
		sweep: bounded(props.sweep ?? sweep, -360, 360, sweep),
		label: props.label + ' ' + num(value) + ' / ' + num(high) + unit,
	};
}

export function ArcMeter(props: Dial) {
	const {ink, track, width} = usePen(props);
	const {size, c, fraction, start, sweep, label} = dial(props, -90, 360);
	const w = Math.min(width, c / 2);
	const r = c - w / 2 - 1;
	const xml = path(arc(c, r, start, sweep), track, w) + path(arc(c, r, start, sweep * fraction), ink, w);
	return <GraphicView id={props.id} label={label} width={size} height={size} xml={xml}/>;
}

export function DialGauge(props: Dial & {ticks?: number; warningAt?: number}) {
	const {ink, track, bright, width} = usePen(props);
	const {size, c, fraction, start, sweep, label} = dial(props, 135, 270);
	const count = Math.floor(bounded(props.ticks ?? 10, 2, 60, 10));
	const w = Math.min(c * .2, width);
	const r = c - w;
	let xml = path(arc(c, r, start, sweep), track, w);
	if (props.warningAt !== undefined) {
		const warning = ratio(props.warningAt);
		xml += path(arc(c, r, start + warning * sweep, (1 - warning) * sweep), '#ff665f', w);
	}
	let ticks = '';
	for (let i=0; i<=count; i++) {
		const angle = start + i * sweep / count;
		ticks += 'M' + polar(c, r * .9, angle) + 'L' + polar(c, r * (i % 5 ? .82 : .74), angle);
	}
	xml += path(ticks, ink, Math.min(3, w));
	xml += path('M' + point(c, c) + 'L' + polar(c, .72 * r, start + sweep * fraction), bright, w);
	xml += '<circle cx="' + c + '" cy="' + c + '" r="' + w * 1.4 + '" fill="' + bright + '"/>';
	return <GraphicView id={props.id} label={label} width={size} height={size} xml={xml}/>;
}

export function VectorPath(props: Graphic & {d: string; width: number; height: number; fill?: string}) {
	const {ink, width: stroke} = usePen(props);
	const width = dimension(props.width, 200), height = dimension(props.height, 100);
	// Accept only path data. Reject attributes, entities, links and arbitrary XML.
	const d = props.d.length <= 16384 && /^\s*[Mm][MmZzLlHhVvCcSsQqTtAa0-9eE.,+\s-]*$/.test(props.d) ? props.d : '';
	const fill = props.fill && /^#(?:[\da-f]{3}|[\da-f]{6})$/i.test(props.fill) ? props.fill : 'none';
	return <GraphicView id={props.id} label={props.label} width={width} height={height} xml={path(d, ink, stroke, fill)}/>;
}

export function LineGraph(props: Graphic & {
	values: readonly (number | null)[]; min?: number; max?: number; width?: number; height?: number;
}) {
	const {ink, track, width: stroke} = usePen(props);
	const width = dimension(props.width, 320), height = dimension(props.height, 100);
	const values = props.values.slice(-512);
	const valid = values.filter((v): v is number => v !== null && Number.isFinite(v));
	const low = Number.isFinite(props.min) ? props.min! : valid.length ? Math.min(...valid) : 0;
	const high = Number.isFinite(props.max) ? props.max! : valid.length ? Math.max(...valid) : 0;
	const pad = Math.min(stroke, width / 4, height / 4);
	const y = (v: number) => height - pad - (height - 2 * pad) * (high > low ? ratio((v - low) / (high - low)) : .5);
	let xml = path('M' + point(pad, y(0)) + 'L' + point(width - pad, y(0)), track, 1);
	let d = '', connected = false;
	values.forEach((v, i) => {
		if (v === null || !Number.isFinite(v)) { connected = false; return; }
		const x = values.length > 1 ? pad + (width - 2 * pad) * i / (values.length - 1) : width / 2;
		d += (connected ? 'L' : 'M') + point(x, y(v));
		if (!connected && !Number.isFinite(values[i + 1])) {
			xml += '<circle cx="' + num(x) + '" cy="' + num(y(v)) + '" r="' + pad + '" fill="' + ink + '"/>';
		}
		connected = true;
	});
	const label = valid.length ? props.label + ', ' + valid[valid.length - 1] : props.label;
	return <GraphicView id={props.id} label={label} width={width} height={height} xml={xml + path(d, ink, stroke)}/>;
}

export function RadarChart(props: Graphic & {axes: readonly {label: string; value: number; max: number}[]; size?: number}) {
	const {ink, track, width} = usePen(props);
	const axes = props.axes.slice(0, 16);
	const size = dimension(props.size, 180);
	const c = size / 2, r = c - Math.min(width, c / 2);
	const axis = (i: number, amount: number) => polar(c, r * amount, -90 + i * 360 / axes.length);
	function polygon(level?: number) {
		return 'M' + axes.map((a,i) => axis(i, level ?? (a.max > 0 ? ratio(a.value / a.max) : 0))).join('L') + 'Z';
	}
	let xml = '';
	if (axes.length >= 3) {
		xml = path([.333, .666, 1].map(polygon).join(''), track, 1);
		xml += path(axes.map((_,i) => 'M' + point(c,c) + 'L' + axis(i, 1)).join(''), track, 1);
		xml += '<g fill-opacity=".26">' + path(polygon(), ink, width, ink) + '</g>';
	}
	const label = [props.label, ...axes.map(a => a.label + ' ' + (Number.isFinite(a.value) ? a.value : '-'))].join(', ');
	return <GraphicView id={props.id} label={label} width={size} height={size} xml={xml}/>;
}
