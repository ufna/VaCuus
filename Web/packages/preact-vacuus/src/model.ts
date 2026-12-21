// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { useLayoutEffect, useMemo, useState } from './index.js';

type Model = ReturnType<typeof vacuus.model>;
export function count(model: Model, key: string, limit: number) {
	const size = Number(model.get(key + '.size'));
	return Number.isFinite(size) ? Math.min(limit, Math.max(0, Math.floor(size))) : 0;
}

// A static model (including a Preview fixture) needs no animation-frame polling.
export function useSnapshot<T>(name: string | undefined, read: (model: Model) => T): T | undefined {
	const [revision, update] = useState(0);
	useLayoutEffect(() => {
		if (!name || typeof vacuus === 'undefined') return;
		return vacuus.onModelChange?.(name, () => update(n => n + 1));
	}, [name]);
	return useMemo(() => {
		if (!name || typeof vacuus === 'undefined' || !vacuus.model) return;
		return read(vacuus.model(name));
	}, [name, read, revision]);
}

function readBindings(model: Model) {
	const result = [];
	const size = count(model, 'Bindings', 4096);
	for (let i=0; i<size; i++) {
		const path = 'Bindings[' + i + '].';
		result.push({
			action: String(model.get(path + 'Action') ?? ''),
			device: String(model.get(path + 'Device') ?? ''),
			hardware: String(model.get(path + 'Hardware') ?? ''),
			slot: Number(model.get(path + 'Slot')),
			key: String(model.get(path + 'Key') ?? ''),
			profile: String(model.get(path + 'ProfileId') ?? ''),
			defaultKey: String(model.get(path + 'DefaultKey') ?? ''),
		});
	}
	return result.sort((a, b) => a.slot - b.slot);
}

export function useBinding(action: string | undefined, device: string, model = 'controls', hardware?: string, slot?: number) {
	const bindings = useSnapshot(action ? model : undefined, readBindings);
	// The spelling of an FName may differ between editor and cooked builds.
	const name = action?.toLowerCase();
	const identifier = hardware?.toLowerCase();
	const matching = bindings?.filter(b => b.action.toLowerCase() === name && b.device === device &&
		(identifier === undefined || b.hardware.toLowerCase() === identifier) && (slot === undefined || b.slot === slot));
	if (!matching?.length) return undefined;
	return matching.find(b => b.key) ?? matching[0];
}

type MaterialValue = number | readonly [number, number, number, number];

/** Push the initial value and subsequent changes. Return the unsubscribe function for effect cleanup. */
export function bindMaterialParameter(
	modelName: string, key: string, parameter: string, read: (model: Model) => MaterialValue | null | undefined,
): () => void {
	const model = vacuus.model(modelName);
	let previous: MaterialValue | undefined;
	function apply() {
		const value = read(model);
		if (typeof value === 'number') {
			if (Number.isFinite(value) && value !== previous && vacuus.setMaterialScalar(key, parameter, value)) {
				previous = value;
			}
			return;
		}
		if (!value || value.length !== 4 || !value.every(Number.isFinite)) return;
		const last = previous;
		if (last && typeof last !== 'number' && value.every((v, i) => last[i] === v)) return;
		if (vacuus.setMaterialVector(key, parameter, ...value)) previous = [...value];
	}
	apply();
	return vacuus.onModelChange(modelName, apply);
}
