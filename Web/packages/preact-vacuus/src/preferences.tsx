// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { createContext, h, useContext, useMemo } from './index.js';
import type { ComponentChildren } from 'preact';

export type PlayerPreferences = {
	reducedMotion: boolean;
	instantText: boolean;
	highContrast: boolean;
	textScale: number;
};

export const defaultPreferences: Readonly<PlayerPreferences> = {
	reducedMotion: false, instantText: false, highContrast: false, textScale: 1,
};
const PlayerContext = /* @__PURE__ */ createContext(defaultPreferences);

export function usePlayerPreferences() {
	return useContext(PlayerContext);
}

export function textScale(value: number) {
	return Number.isFinite(value) ? Math.min(2, Math.max(.75, value)) : 1;
}

// A nested view inherits unset preferences and applies its own scale only once.
export function PlayerUI({ id, settings, children }: {
	id: string; settings: Partial<PlayerPreferences>; children: ComponentChildren;
}) {
	const base = usePlayerPreferences();
	const value = useMemo(() => ({
		reducedMotion: settings.reducedMotion ?? base.reducedMotion,
		instantText: settings.instantText ?? base.instantText,
		highContrast: settings.highContrast ?? base.highContrast,
		textScale: textScale(settings.textScale ?? base.textScale),
	}), [base, settings.reducedMotion, settings.instantText, settings.highContrast, settings.textScale]);
	return <PlayerContext.Provider value={value}>
		<div id={id} class={'vc-player' + (value.highContrast ? ' vc-contrast' : '')}
			style={{fontSize: (16 * value.textScale) + 'dp'}}>{children}</div>
	</PlayerContext.Provider>;
}

// Keep Unreal substitution tokens intact. Transform only user-facing copy.
export function pseudoLocalize(text: string): string {
	const alphabet = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz';
	const accents = 'ÅBÇÐËFĞĦÏĴĶĿMÑÖPQŔŠŤÜVŴXŸŽåbçðëfğħïĵķŀmñöpqŕšţüvŵxÿž';
	const body = text.replace(/\{\{[^{}]*\}\}|\{[^{}]*\}|[a-z]/gi, token => {
		if (token.length > 1) return token;
		const index = alphabet.indexOf(token);
		const letter = index < 0 ? token : accents[index];
		return /[aeiou]/i.test(token) ? letter + letter : letter;
	});
	return body ? '[' + body + ']' : '';
}
