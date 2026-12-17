// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { h } from './index.js';
import { count, useSnapshot } from './model';

export type WorldMarker = {
	id: string; label: string; x: number; y: number; distance: number;
	visible: boolean; offscreen: boolean; behind: boolean; angle: number;
};
export type MarkerFrame = {width: number; height: number; markers: readonly WorldMarker[]};

function readMarkers(model: ReturnType<typeof vacuus.model>): MarkerFrame {
	const markers = [];
	const size = count(model, 'Markers', 1024);
	for (let i=0; i<size; i++) {
		const path = 'Markers[' + i + '].';
		const get = (field: string) => model.get(path + field);
		if (!get('Visible')) continue;
		markers.push({
			id: String(get('Id') ?? i), label: String(get('Label') ?? ''),
			x: Number(get('X')), y: Number(get('Y')), distance: Number(get('Distance')),
			angle: Number(get('Angle')), visible: true, offscreen: !!get('Offscreen'), behind: !!get('Behind'),
		});
	}
	return {width: Number(model.get('Width')), height: Number(model.get('Height')), markers};
}

function percent(v: number, size: number) {
	return Math.min(100, Math.max(0, 100 * v / size)) + '%';
}

export function WorldMarkers({id, model = 'markers', frame, showBehind = true, formatDistance = d => Math.round(d) + ' m'}: {
	id: string; model?: string; frame?: MarkerFrame; showBehind?: boolean; formatDistance?: (metres: number) => string;
}) {
	const snapshot = useSnapshot(frame ? undefined : model, readMarkers);
	const data = frame ?? snapshot;
	if (!data || !Number.isFinite(data.width) || !Number.isFinite(data.height) || data.width <= 0 || data.height <= 0) return null;
	return <div id={id} class="vc-markers">
		{data.markers.map(m => {
			if (!m.visible || (!showBehind && m.behind) || !Number.isFinite(m.x) || !Number.isFinite(m.y)) return null;
			const distance = Number.isFinite(m.distance) && m.distance >= 0 ? formatDistance(m.distance) : '';
			const edge = m.offscreen || m.behind;
			return <div key={m.id} id={id + '-' + m.id} class={'vc-marker' + (edge ? ' vc-edge' : '')}
				style={{left: percent(m.x, data.width), top: percent(m.y, data.height)}}
				aria-label={[m.label, distance].filter(Boolean).join(', ')}>
				<span class="vc-bearing" aria-hidden="true"
					style={{transform: 'rotate(' + (edge && Number.isFinite(m.angle) ? m.angle : 0) + 'deg)'}}>{edge ? '>' : '+'}</span>
				<span>{[m.label, distance].filter(Boolean).join(' / ')}</span>
			</div>;
		})}
	</div>;
}
