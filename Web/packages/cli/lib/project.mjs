// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
// Paths and diagnostics shared by the two project commands.
import { readFileSync, readdirSync, statSync } from 'node:fs';
import { dirname, join, resolve } from 'node:path';

export function readJson(path) {
	const text = readFileSync(path, 'utf8').replace(/^\uFEFF/, '');
	try {
		const value = JSON.parse(text);
		if (value && typeof value === 'object' && !Array.isArray(value)) return value;
		throw new Error('expected a JSON object');
	} catch (error) {
		throw new Error(path + ' — ' + error.message);
	}
}

export function projectFile(path) {
	let dir = resolve(path ?? '.');
	if (statSync(dir).isFile()) {
		if (!/\.uproject$/i.test(dir)) throw new Error('Expected a .uproject file or its directory');
		return dir;
	}
	for (;;) {
		const files = readdirSync(dir).filter(name => /\.uproject$/i.test(name));
		if (files.length === 1) return join(dir, files[0]);
		if (files.length > 1) throw new Error('Multiple projects in ' + dir + '. Pass --project <file.uproject>');
		if (path || dirname(dir) === dir) break;
		dir = dirname(dir);
	}
	throw new Error('No .uproject found. Pass --project <file.uproject>');
}

export function report(command, json, checks, exitCode) {
	if (json) {
		console.log(JSON.stringify({ format: 1, command, ok: exitCode === 0, checks }));
	} else {
		for (const { level, code, message, path } of checks) {
			const log = level === 'ok' ? console.log : console.error;
			log('[' + level + '] ' + code + '  ' + message + (path ? '  (' + path + ')' : ''));
		}
	}
	return exitCode;
}
