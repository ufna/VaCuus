// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { strict as assert } from 'node:assert';
import { test } from 'node:test';
import { existsSync } from 'node:fs';
import { cargoAt, cargoColumns, cargoLabel, gearIcon } from './src/cargo.ts';

test('any four visible cargo rows have distinct icons, including after scrolling', () => {
	const icons = Array.from({length: 10000}, (_, i) => gearIcon(cargoAt(i)));
	const size = 4 * cargoColumns;
	for (let start = 0; start < icons.length; start += cargoColumns) {
		const window = icons.slice(start, start + size);
		assert.equal(new Set(window).size, window.length, 'first visible item ' + (start + 1));
	}
	for (const src of new Set(icons)) {
		assert.ok(existsSync(new URL('../../../Content/DevUI/SummitOps/' + src, import.meta.url)), src);
	}
});

test('jumping through the cargo keeps item identities and changes column order', () => {
	assert.equal(cargoLabel(0), 'Cell 1');
	assert.equal(cargoLabel(9999), 'Compass 10000');
	for (let i = 9999; i >= 4 * cargoColumns; --i) {
		assert.notEqual(cargoAt(i), cargoAt(i - 4 * cargoColumns));
	}
	assert.equal(cargoLabel(0), 'Cell 1');
});
