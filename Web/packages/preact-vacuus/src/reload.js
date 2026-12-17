// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

import { useLayoutEffect, useState } from 'preact/hooks';

/**
 * Call once per document. The returned hook works like useState with a stable
 * first argument identifying the slot across editor reloads. Changing the
 * schema version discards old slots. Only save non-sensitive JSON values.
 */
export function createReloadState(version) {
	const api = globalThis.vacuus;
	if (api?.saveReloadState === undefined) {
		return function useColdState(key, initial) { return useState(initial); };
	}
	if (api.saveReloadState != null) {
		throw new Error('Only one reload state provider can own a VaCuus view');
	}
	if (typeof version !== 'string' || !version) {
		throw new TypeError('Expected a non-empty reload schema version');
	}

	const previous = api.reloadState;
	const initialSlots = previous?.version === version && previous.slots && typeof previous.slots === 'object'
		? new Map(Object.entries(previous.slots)) : new Map();
	const mounted = new Map();
	api.saveReloadState = () => ({ version, slots: Object.fromEntries(mounted) });

	return function useReloadState(key, initial) {
		if (typeof key !== 'string' || !key) throw new TypeError('Expected a non-empty reload key');
		const [value, setValue] = useState(() => initialSlots.has(key) ? initialSlots.get(key)
			: typeof initial === 'function' ? initial() : initial);

		// Commit only after Preact has committed the render. Unmounting removes the
		// slot so a later remount in this document gets its normal initial state.
		useLayoutEffect(() => {
			if (mounted.has(key)) throw new Error('Duplicate VaCuus reload key: ' + key);
			initialSlots.delete(key);
			mounted.set(key, value);
			return () => { mounted.delete(key); };
		}, [key, value]);
		return [value, setValue];
	};
}
