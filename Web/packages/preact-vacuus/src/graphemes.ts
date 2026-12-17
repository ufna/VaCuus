// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { Consonant, Control, L, Linker, Prepend, SpacingMark, T, V } from './break-properties';

function category(c: string) {
	const code = c.codePointAt(0)!;
	if (code >= 0x20 && code <= 0x7e) return 'Other';
	if (c === '\r' || c === '\n' || Control.test(c)) return 'Control';
	if (c === '\u200d') return 'ZWJ';
	if (/[\p{Grapheme_Extend}\p{Emoji_Modifier}]/u.test(c)) return 'Extend';
	if (SpacingMark.test(c)) return 'SpacingMark';
	if (Prepend.test(c)) return 'Prepend';
	if (/\p{Regional_Indicator}/u.test(c)) return 'RI';
	if (/\p{Extended_Pictographic}/u.test(c)) return 'Pictograph';
	if (code >= 0xac00 && code <= 0xd7a3) return (code - 0xac00) % 28 ? 'LVT' : 'LV';
	if (L.test(c)) return 'L';
	if (V.test(c)) return 'V';
	if (T.test(c)) return 'T';
	if (Consonant.test(c)) return 'Consonant';
	return 'Other';
}

// UTF-16 end offsets for String.slice. The QuickJS host has no Intl.Segmenter.
// UAX #29 extended grapheme clusters, Unicode 17.0, section 3.1.1.
export function graphemeEnds(text: string): number[] {
	const ends: number[] = [];
	let offset = 0;
	let previous: ReturnType<typeof category> | undefined;
	let oddFlag = false;
	let pictograph = false, joined = false;
	let consonant = false, linked = false;

	for (const c of text) {
		const next = category(c);
		if (previous) {
			const control = previous === 'Control' || next === 'Control';
			const together = control ? c === '\n' && text[offset - 1] === '\r' :
				(previous === 'L' && (next === 'L' || next === 'V' || next === 'LV' || next === 'LVT')) ||
				((previous === 'LV' || previous === 'V') && (next === 'V' || next === 'T')) ||
				((previous === 'LVT' || previous === 'T') && next === 'T') ||
				next === 'Extend' || next === 'ZWJ' || next === 'SpacingMark' || previous === 'Prepend' ||
				(linked && next === 'Consonant') || (joined && next === 'Pictograph') || (oddFlag && next === 'RI');
			if (!together) ends.push(offset);
		}
		// Track the three look-behind sequences incrementally, including a long
		// chain of combining marks. There is no rescanning of the revealed prefix.
		oddFlag = next === 'RI' && !oddFlag;
		joined = next === 'ZWJ' && pictograph;
		if (next !== 'Extend') pictograph = next === 'Pictograph';
		if (consonant && Linker.test(c)) linked = true;
		else if ((next !== 'Extend' && next !== 'ZWJ') || c === '\u200c') {
			consonant = next === 'Consonant';
			linked = false;
		}
		previous = next;
		offset += c.length;
	}
	if (offset) ends.push(offset);
	return ends;
}
