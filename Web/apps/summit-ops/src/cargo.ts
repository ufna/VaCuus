// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

// Each row has its own set of supplies, so any four complete rows have 24 distinct silhouettes.
const supplies = [
	['Cell', 'Backpack', 'Goggles', 'Map', 'Lantern', 'Boot'],
	['Tent', 'Camera', 'Crystal', 'Mittens', 'Radio', 'Carabiner'],
	['First aid', 'Binoculars', 'Thermos', 'Helmet', 'Rope', 'Compass'],
	['Watch', 'Ticket', 'Jacket', 'Headlamp', 'Flask', 'Rations'],
] as const;

export const cargoColumns = supplies[0].length;
export type Supply = typeof supplies[number][number];

const fieldKit = new Set<Supply>(['Cell', 'Crystal', 'Flask', 'Compass', 'Radio', 'Map']);

export function gearIcon(item: Supply) {
	const folder = fieldKit.has(item) ? '../FieldKit/' : 'gear/';
	return folder + item.toLowerCase().replace(' ', '-') + '.svg';
}

// Rotate alternate rows in opposite directions on each pass. Use the absolute index
// so recycled cells, controller focus and labels agree even after a jump to the end.
export function cargoAt(index: number): Supply {
	const row = Math.floor(index / cargoColumns);
	const pass = Math.floor(row / supplies.length) % cargoColumns;
	const shift = row % 2 === 0 ? pass : cargoColumns - pass;
	return supplies[row % supplies.length][(index + shift) % cargoColumns];
}

export function cargoLabel(index: number) {
	return cargoAt(index) + ' ' + (index + 1);
}
