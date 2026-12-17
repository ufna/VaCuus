// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

/** True means the host queued the event. Playback and player preferences belong to the game. */
export function cue(name: string): boolean {
	return !!name && typeof vacuus !== 'undefined' && vacuus.emit('cue', {name}) === true;
}

const triggers = {
	mouseover: 'hover', focus: 'focus', click: 'accept', change: 'change', vacuusback: 'back',
} as const;

/**
 * Install once per document or subtree. Capture also sees non-bubbling focus and clicks
 * whose handler removes its own button. An empty data-cue-* disables that trigger.
 */
export function installFeedback(root: VaCuusElement = document as unknown as VaCuusDocument): () => void {
	function dispatch(event: VaCuusEvent) {
		const trigger = triggers[event.type as keyof typeof triggers];
		let name: string | null = null;
		for (let node = event.target; node; node = node.parentNode) {
			if (node.getAttribute('disabled') != null || node.getAttribute('aria-disabled') === 'true') return;

			// RmlUi dispatches separately to each newly hovered or focused ancestor
			// (Context.cpp:1730,1838,2110-2119). Walking up for those would replay a
			// button's cue on entry to every icon and text child.
			if (name == null && (node === event.target || (trigger !== 'hover' && trigger !== 'focus'))) {
				name = node.getAttribute('data-cue-' + trigger);
				if (name == null && (node.tagName === 'button' || node.getAttribute('role') === 'button')
					&& (trigger === 'hover' || trigger === 'focus' || trigger === 'accept')) {
					name = trigger;
				}
			}
			if (node === root) break;
		}
		if (name) cue(name);
	}
	const events = Object.keys(triggers);
	for (const type of events) root.addEventListener(type, dispatch, true);
	return () => {
		for (const type of events) root.removeEventListener(type, dispatch, true);
	};
}
