// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
// Static checks for loose DevUI files. Follow the VFS precedence used by
// VaCuusContentPaths.cpp:92-127, including plugin documents that shadow project files.
import { existsSync, readFileSync, readdirSync, statSync } from 'node:fs';
import { join, posix } from 'node:path';

function* documents(root, dir = '') {
	if (!existsSync(join(root, dir))) return;
	for (const entry of readdirSync(join(root, dir), { withFileTypes: true })) {
		const path = posix.join(dir, entry.name);
		if (entry.isDirectory()) yield* documents(root, path);
		else if (/\.(rml|rcss)$/i.test(path)) yield path;
	}
}

// Catch common packaging errors such as a Git LFS pointer or a truncated font.
// This is a structural check only. Glyph coverage still requires the renderer.
function validFont(data) {
	if (data.length < 12) return false;
	const signature = data.toString('latin1', 0, 4);
	if (signature === 'ttcf') return data.length >= 16 && data.readUInt32BE(12) < data.length;
	if (signature === 'wOFF' || signature === 'wOF2') return data.readUInt32BE(8) === data.length;
	if (data.readUInt32BE(0) !== 0x10000 && !['OTTO', 'true', 'typ1'].includes(signature)) return false;
	const count = data.readUInt16BE(4);
	if (!count || 12 + count * 16 > data.length) return false;
	for (let i = 12; i < 12 + count * 16; i += 16) {
		if (data.readUInt32BE(i + 8) + data.readUInt32BE(i + 12) > data.length) return false;
	}
	return true;
}

function unquote(value) {
	return value.trim().replace(/^(['"])(.*)\1$/, '$2');
}

export function inspectAssets(roots, options, add) {
	const project = roots.at(-1);
	const queue = new Map();
	const families = new Set(['latolatin']);
	const requested = new Map();
	const fonts = new Set();

	function reference(src, owner = '', font = false) {
		if (!font && owner && (!src || /\{\{/.test(src) || /^(unreal|data):/i.test(src))) return;
		// JoinPath strips a leading slash (SystemInterface.cpp:52-83). Font sources go
		// straight to LoadFontFace instead (StyleSheetParser.cpp:558-561).
		const name = src.replaceAll('\\', '/');
		const path = name.startsWith('/') ? posix.normalize(name.slice(1))
			: posix.join(font ? '' : posix.dirname(owner), name);
		if (posix.isAbsolute(path) || path === '..' || path.startsWith('../') || path.includes(':')) {
			add('error', 'asset.path', `Invalid DevUI path ${src}`, owner);
			return;
		}
		const file = roots.map(root => join(root, path)).find(p => statSync(p, { throwIfNoEntry: false })?.isFile());
		if (!file) {
			add('error', font ? 'font.missing' : 'asset.missing', `Missing ${path} under the DevUI roots`, owner || project);
			return;
		}
		if (file !== join(project, path) && existsSync(join(project, path))) {
			add('warning', 'asset.shadowed', `A plugin shadows the project copy of ${path}`, file);
		}
		if (font && !fonts.has(file)) {
			fonts.add(file);
			if (!validFont(readFileSync(file))) add('error', 'font.invalid', 'Invalid or truncated font file', file);
		} else if (/\.(rml|rcss)$/i.test(path)) {
			queue.set(path, file);
		} else if (!statSync(file).size) {
			add('error', 'asset.empty', 'Empty asset', file);
		}
	}

	function styles(text, owner) {
		const css = text.replace(/\/\*[\s\S]*?\*\//g, '').replace(/@font-face\s*\{([^}]*)\}/gi, (_, block) => {
			const name = /(?:^|;)\s*font-family\s*:\s*([^;]+)/i.exec(block)?.[1];
			const src = /(?:^|;)\s*src\s*:\s*([^;]+)/i.exec(block)?.[1];
			if (!name?.trim() || !src?.trim()) add('error', 'font.face', '@font-face needs font-family and src', owner);
			if (name) families.add(unquote(name).toLowerCase());
			for (const value of src?.split(',') ?? []) {
				const path = value.trim();
				if (!path || /^(url\s*\(|['"/])/i.test(path)) {
					add('error', 'font.path', `Use a bare DevUI-relative font src instead of ${path}`, owner);
				} else reference(path, owner, true);
			}
			return '';
		});
		for (const [, value] of css.matchAll(/\bfont-family\s*:\s*([^;}]+)/gi)) {
			const name = unquote(value.split(',')[0]);
			if (name && !/^(inherit|initial|var\()/i.test(name)) requested.set(name, owner);
		}
		for (const [, src] of css.matchAll(/(?:\burl\(\s*|@import\s+(?!url\()|@spritesheet\b[^{]*\{[^}]*?\bsrc\s*:\s*)("[^"]+"|'[^']+'|[^)\s;]+)/gi)) {
			reference(unquote(src), owner);
		}
		for (const [, src] of css.matchAll(/\bimage\(\s*("[^"]+"|'[^']+'|[^\s,)]+)/gi)) {
			// Sprite names also use image(...).
			if (src.includes('.')) reference(unquote(src), owner);
		}
	}

	reference('fonts/LatoLatin-Regular.ttf', '', true);
	for (const path of options.font ?? []) reference(path, '', true);
	for (const path of options.document ?? documents(project)) reference(path);
	for (const [path, file] of queue) {
		// New links append to this map during iteration. Assigning an existing key
		// keeps its position, including on an import cycle.
		const text = readFileSync(file, 'utf8').replace(/<!--[\s\S]*?-->/g, '');
		if (!text.trim()) add('error', 'asset.empty', 'Empty UI file', file);
		if (/\.rcss$/i.test(path)) {
			styles(text, path);
			continue;
		}
		for (const [, css] of text.matchAll(/<style\b[^>]*>([\s\S]*?)<\/style\s*>/gi)) styles(css, path);
		const markup = text.replace(/<(script|style)\b([^>]*?)(\/\s*>|>[\s\S]*?<\/\1\s*>)/gi, '<$1$2>');
		for (const [, tag, attrs] of markup.matchAll(/<([\w-]+)\b((?:"[^"]*"|'[^']*'|[^'">])*)>/g)) {
			for (const [, key, value] of attrs.matchAll(/\s(src|href|style)\s*=\s*("[^"]*"|'[^']*'|[^\s>]+)/gi)) {
				const attr = key.toLowerCase();
				if (attr === 'style') styles(unquote(value), path);
				if (attr === 'src' || (attr === 'href' && tag.toLowerCase() === 'link')) reference(unquote(value), path);
			}
		}
	}
	for (const [name, path] of requested) {
		if (!families.has(name.toLowerCase())) add('warning', 'font.family', `No @font-face found for ${name}. Check runtime font registration`, path);
	}
	add('ok', 'assets.scanned', `Inspected ${queue.size} UI files and ${fonts.size} fonts`, project);
}
