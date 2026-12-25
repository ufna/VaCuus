// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { spawnSync } from 'node:child_process';
import { lstatSync, mkdirSync, mkdtempSync, readdirSync, readFileSync, realpathSync,
	renameSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { basename, dirname, extname, isAbsolute, join, posix, relative, resolve, sep } from 'node:path';
import { parseArgs } from 'node:util';
import * as zlib from 'node:zlib';
import { DEVUI_ROOT, PLUGIN_ROOT } from './paths.mjs';

const usage = `vacuus assets pack <art-dir> --out <dir> [--name atlas] [--max-size 4096] [--padding 2] [--check]
vacuus assets optimize <svg-or-dir> --out <dir> [--check]
vacuus assets audit <document.rml|DevUI> [--root <DevUI>] [--plugin <other-DevUI>] [--pack-plugin-demos]
vacuus verify-stage <document.rml|DevUI> --staged <dir> [--mode auto|loose|manifest|bundle]
All commands accept --json. pack uses standalone Preview (VACUUS_PREVIEW_CLI or Intermediate/Preview).
See docs/buyer/assets-and-tokens.md for asset and cook rules.`;

export function finishReport(report, json, errorCode) {
	report.ok = !report.checks.some(c => c.level === 'error');
	if (json) console.log(JSON.stringify(report));
	else {
		for (const { level, code, message, path } of report.checks) {
			const log = level === 'ok' ? console.log : console.error;
			log(`[${level}] ${code}  ${message}${path ? '  (' + path + ')' : ''}`);
		}
	}
	return report.ok ? 0 : errorCode;
}

// Skip unchanged outputs so the live watcher never sees an unnecessary reload.
// Stage every changed file before replacing any, including the TypeScript output.
export function emitGenerated(files, check, report) {
	const pending = [];
	try {
		for (const [path, data] of files) {
			const stat = lstatSync(path, { throwIfNoEntry: false });
			if (stat && !stat.isFile()) throw new Error(`Expected a regular output file at ${path}`);
			const current = stat && (typeof data === 'string' ? readFileSync(path, 'utf8').replaceAll('\r\n', '\n') === data
				: stat.size === data.length && readFileSync(path).equals(data));
			if (!current && check) {
				report.checks.push({ level: 'error', code: report.command + '.stale', path, message: 'Output missing or stale' });
			} else if (!current) {
				mkdirSync(dirname(path), { recursive: true });
				const dir = mkdtempSync(join(dirname(path), '.vacuus-'));
				const temp = join(dir, 'output.tmp');
				pending.push({ dir, temp, path });
				writeFileSync(temp, data);
			}
		}
		for (const { temp, path } of pending) renameSync(temp, path);
		if (!report.checks.some(c => c.level === 'error')) {
			report.checks.push({ level: 'ok', code: report.command + '.current',
				message: `${files.length} files current, ${pending.length} written` });
		}
	} finally {
		for (const { dir } of pending) rmSync(dir, { recursive: true, force: true });
	}
}

function inside(base, path) {
	const rel = relative(base, path);
	return rel !== '..' && !rel.startsWith('..' + sep) && !isAbsolute(rel);
}

// Resolve existing ancestors too. A symlinked destination must never turn an
// out-of-tree optimization into an in-place rewrite of the artist's original.
function outputPath(path) {
	let parent = path;
	while (!lstatSync(parent, { throwIfNoEntry: false }) && parent !== dirname(parent)) parent = dirname(parent);
	return resolve(realpathSync(parent), relative(parent, path));
}

function walk(root, file = '') {
	const paths = [];
	for (const entry of readdirSync(join(root, file), { withFileTypes: true })) {
		const path = posix.join(file, entry.name);
		if (entry.isSymbolicLink()) throw new Error(`Symlink in asset tree: ${path}`);
		if (entry.isDirectory()) paths.push(...walk(root, path));
		else if (entry.isFile()) paths.push(path);
	}
	return paths.sort();
}

function sourceFiles(input, out, pack) {
	const dir = statSync(input).isDirectory();
	if (pack && !dir) throw new Error('pack expects an art directory');
	const root = realpathSync(input), destination = outputPath(out);
	if (dir ? inside(root, destination) : outputPath(resolve(out, basename(input))) === root) {
		throw new Error('Keep generated files outside the source tree');
	}
	const paths = (dir ? walk(input) : [basename(input)]).filter(p => pack ? /\.(svg|png)$/i.test(p) : /\.svg$/i.test(p));
	if (!paths.length) throw new Error(`No ${pack ? 'PNG or SVG' : 'SVG'} inputs found`);
	return paths.map(path => {
		if (!pack && dir) {
			const target = outputPath(join(out, path));
			if (inside(root, target) || !inside(destination, target)) throw new Error(`Unsafe SVG output path: ${path}`);
		}
		return { path, file: dir ? join(input, path) : input };
	});
}

const tagPattern = /<([\w:-]+)((?:"[^"]*"|'[^']*'|[^"'<>])*)>/g;
const attributePattern = /([\w:.-]+)\s*=\s*(?:"([^"]*)"|'([^']*)')/g;
const attributes = text => Object.fromEntries([...text.matchAll(attributePattern)].map(([, key, a, b]) => [key.toLowerCase(), a ?? b]));

// Only shorten markup. Text nodes, CSS, CDATA, IDs, numeric precision, attribute
// contents and legal notices must survive unchanged. Never expand XML entities.
function optimizeSvg(bytes) {
	const text = new TextDecoder('utf-8', { fatal: true }).decode(bytes);
	const stack = [];
	const ids = new Set(), references = new Set();
	let root;
	let output = '';
	let at = 0;
	const token = /<!--[\s\S]*?-->|<!\[CDATA\[[\s\S]*?\]\]>|<\?xml\s[^?]*\?>|<\/([\w:.-]+)\s*>|<([\w:.-]+)((?:"[^"<]*"|'[^'<]*'|[^<>"'])*)>/gy;
	while (at < text.length) {
		const next = text.indexOf('<', at);
		const plain = text.slice(at, next < 0 ? text.length : next);
		if (!stack.length && plain.trim()) throw new Error('Unexpected text outside SVG');
		const indentation = !plain.trim() && /^(svg|defs|g|symbol|linearGradient|radialGradient)$/.test(stack.at(-1));
		if (stack.length && !indentation) output += plain;
		if (next < 0) break;
		token.lastIndex = next;
		const match = token.exec(text);
		if (!match) throw new Error('Malformed SVG or unsupported XML declaration');
		const [raw, end, tag, body] = match;
		at = token.lastIndex;
		if (end) {
			if (stack.pop() !== end) throw new Error(`Mismatched SVG close tag ${end}`);
			output += raw;
		} else if (tag) {
			if (!stack.length && (root || tag !== 'svg')) throw new Error('Expected one svg root');
			if (/^(?:script|foreignObject|image|animate\w*|set)$/i.test(tag.split(':').at(-1))) {
				throw new Error(`Unsupported active or embedded SVG element ${tag}`);
			}
			const attrs = Object.create(null);
			let offset = 0;
			output += '<' + tag;
			for (const attr of body.matchAll(attributePattern)) {
				const [, name, a, b] = attr;
				if (!/^\s+$/.test(body.slice(offset, attr.index)) || Object.hasOwn(attrs, name)) {
					throw new Error(`Invalid or duplicate SVG attribute ${name}`);
				}
				offset = attr.index + attr[0].length;
				const value = a ?? b;
				if (/(?:^|:)on|^xml:base$/i.test(name) || (/(^|:)href$/i.test(name) && !/^#[\w:.-]+$/.test(value))) {
					throw new Error(`Unsafe or external SVG attribute ${name}`);
				}
				if (name === 'id') {
					if (ids.has(value)) throw new Error(`Duplicate SVG id ${value}`);
					ids.add(value);
				}
				if (/(^|:)href$/i.test(name)) references.add(value.slice(1));
				attrs[name] = value;
				const q = a === undefined ? "'" : '"';
				output += ` ${name}=${q}${value}${q}`;
			}
			root ??= attrs;
			const tail = body.slice(offset).trim();
			if (tail && tail !== '/') throw new Error(`Malformed SVG tag ${tag}`);
			if (!tail) stack.push(tag);
			output += tail + '>';
		} else if (raw.startsWith('<!--')) {
			if (/^<!--!|copyright|license|spdx|©/i.test(raw) || stack.some(name => /^(text|tspan|style|metadata)$/.test(name))) {
				output += raw;
			}
		} else if (raw.startsWith('<![CDATA[') && stack.length) output += raw;
		else if (!raw.startsWith('<?xml') || root || /encoding\s*=\s*['"](?!utf-8['"])/i.test(raw)) {
			throw new Error('Expected UTF-8 SVG');
		}
	}
	if (!root || stack.length) throw new Error('Incomplete SVG');
	const markup = output.replace(/<!--[\s\S]*?-->/g, '');
	if (/@import|url\s*\(\s*(?!\s*['"]?#)/i.test(markup)) throw new Error('External SVG styles or resources are unsupported');
	for (const [, id] of markup.matchAll(/url\s*\(\s*['"]?#([\w:.-]+)/gi)) references.add(id);
	for (const id of references) if (!ids.has(id)) throw new Error(`Missing SVG id ${id}`);
	return { output, root };
}

function svgSize(root) {
	const view = root.viewBox?.trim().split(/[\s,]+/).map(Number);
	if (view && (view.length !== 4 || !view.every(Number.isFinite) || view[2] <= 0 || view[3] <= 0)) {
		throw new Error('Invalid SVG viewBox');
	}
	const dimensions = ['width', 'height'].map((key, index) => {
		const value = root[key];
		if (value === undefined && view) return Math.ceil(view[index + 2]);
		if (!/^(?:\d+(?:\.\d+)?|\.\d+)(?:px)?$/.test(value)) throw new Error('Supply SVG pixel dimensions or a viewBox');
		return Math.ceil(parseFloat(value));
	});
	return { width: dimensions[0], height: dimensions[1] };
}

function optimize(sources, out, options, report) {
	const files = [];
	const seen = new Set();
	report.images = [];
	for (const { path, file } of sources) {
		try {
			if (seen.has(path.toLowerCase())) throw new Error('Duplicate case-insensitive output path');
			seen.add(path.toLowerCase());
			const bytes = readFileSync(file);
			const { output } = optimizeSvg(bytes);
			report.images.push({ path, before: bytes.length, after: Buffer.byteLength(output) });
			files.push([join(out, path), output]);
		} catch (error) {
			report.checks.push({ level: 'error', code: 'svg.invalid', path, message: error.message });
		}
	}
	if (!report.checks.length) emitGenerated(files, options.check, report);
}

const signature = Buffer.from('89504e470d0a1a0a', 'hex');

function pngInfo(bytes) {
	if (!zlib.crc32) throw new Error('PNG checks require Node.js 22 or newer');
	if (!bytes.subarray(0, 8).equals(signature) || bytes.length < 45 || bytes.readUInt32BE(8) !== 13
		|| bytes.toString('latin1', 12, 16) !== 'IHDR') throw new Error('Invalid PNG header');
	const data = [];
	for (let i = 8; i + 12 <= bytes.length;) {
		const end = i + 8 + bytes.readUInt32BE(i);
		if (end + 4 > bytes.length || zlib.crc32(bytes.subarray(i + 4, end)) !== bytes.readUInt32BE(end)) {
			throw new Error('Truncated or corrupt PNG');
		}
		const type = bytes.toString('latin1', i + 4, i + 8);
		if (type === 'acTL') throw new Error('Animated PNG is unsupported');
		if (type === 'IDAT') data.push(bytes.subarray(i + 8, end));
		if (type === 'IEND' && data.length && end + 4 === bytes.length) {
			return { width: bytes.readUInt32BE(16), height: bytes.readUInt32BE(20), data };
		}
		i = end + 4;
	}
	throw new Error('Incomplete PNG');
}

// Preview's Save emits straight-alpha, non-interlaced RGBA8 (preview.cpp:168-187).
// SDL_image handles the source PNG variants. Only unfilter the renderer's own output.
function pixels(bytes, width, height) {
	const info = pngInfo(bytes);
	if (info.width !== width || info.height !== height || bytes[24] !== 8 || bytes[25] !== 6 || bytes[28] !== 0) {
		throw new Error('Unexpected Preview PNG format');
	}
	const stride = width * 4;
	const size = height * (stride + 1);
	const raw = zlib.inflateSync(Buffer.concat(info.data), { maxOutputLength: size });
	if (raw.length !== size) throw new Error('Incomplete Preview frame');
	const image = Buffer.alloc(stride * height);
	let i = 0;
	for (let y = 0; y < height; y++) {
		const filter = raw[i++];
		if (filter > 4) throw new Error('Invalid PNG filter');
		for (let x = 0; x < stride; x++) {
			const p = y * stride + x;
			const a = x >= 4 ? image[p - 4] : 0;
			const b = y ? image[p - stride] : 0;
			const c = y && x >= 4 ? image[p - stride - 4] : 0;
			let v = raw[i++];
			if (filter === 1) v += a;
			if (filter === 2) v += b;
			if (filter === 3) v += (a + b) >> 1;
			if (filter === 4) {
				const da = Math.abs(b - c), db = Math.abs(a - c), dc = Math.abs(a + b - 2 * c);
				v += da <= db && da <= dc ? a : db <= dc ? b : c;
			}
			image[p] = v;
		}
	}
	return image;
}

function encode(image, width, height) {
	function chunk(name, data) {
		const result = Buffer.alloc(12 + data.length);
		result.writeUInt32BE(data.length);
		result.write(name, 4);
		data.copy(result, 8);
		result.writeUInt32BE(zlib.crc32(result.subarray(4, -4)), 8 + data.length);
		return result;
	}
	const header = Buffer.alloc(13);
	header.writeUInt32BE(width);
	header.writeUInt32BE(height, 4);
	header[8] = 8;
	header[9] = 6;
	const stride = 4 * width;
	const raw = Buffer.alloc(height * (stride + 1));
	for (let y = 0; y < height; y++) image.copy(raw, y * (stride + 1) + 1, y * stride, (y + 1) * stride);
	return Buffer.concat([signature, chunk('IHDR', header), chunk('IDAT', zlib.deflateSync(raw, { level: 9 })),
		chunk('IEND', Buffer.alloc(0))]);
}

function layout(sprites, padding, limit) {
	// Stable height order and the lowest available skyline position. Try both a
	// square target and a wide one so a long sprite needn't force a huge square.
	const order = [...sprites].sort((a, b) => b.height - a.height || b.width - a.width);
	const area = order.reduce((sum, s) => sum + (s.width + 2 * padding) * (s.height + 2 * padding), 0);
	if (area > limit * limit) return;
	let best;
	const widest = order.reduce((max, s) => Math.max(max, s.width + padding * 2), 0);
	for (const target of new Set([Math.max(widest, Math.ceil(Math.sqrt(area))), limit])) {
		const heights = new Uint16Array(target);
		const placed = [];
		let width = 0, height = 0;
		for (const sprite of order) {
			const w = sprite.width + padding * 2, h = sprite.height + padding * 2;
			let x = 0, y = limit;
			for (let left = 0; left + w <= target; left++) {
				if (left && heights[left] >= heights[left - 1]) continue;
				let top = heights[left];
				for (let i = left + 1; i < left + w && top < y; i++) top = Math.max(top, heights[i]);
				if (top < y) { x = left; y = top; }
				if (!y) break;
			}
			if (y + h > limit) break;
			heights.fill(y + h, x, x + w);
			width = Math.max(width, x + w);
			height = Math.max(height, y + h);
			placed.push({ ...sprite, x: x + padding, y: y + padding });
		}
		if (placed.length === order.length && (!best || width * height < best.width * best.height)) {
			best = { width, height, sprites: placed };
		}
	}
	return best;
}

function render(dir, { sprites, width, height }) {
	const body = sprites.map(({ x, y, width, height, src }) => {
		const tag = src.endsWith('.svg') ? 'svg' : 'img';
		return `<${tag} src="${src}" style="position:absolute; left:${x}px; top:${y}px; width:${width}px; height:${height}px;"/>`;
	});
	const doc = join(dir, 'sprites.rml');
	const out = join(dir, 'frame.png');
	writeFileSync(doc, `<rml><head><title>Sprites</title></head><body>${body.join('')}</body></rml>`);
	const cli = process.env.VACUUS_PREVIEW_CLI ?? join(PLUGIN_ROOT, 'Intermediate', 'Preview',
		process.platform === 'win32' ? 'vacuus.exe' : 'vacuus');
	const result = spawnSync(cli, ['preview', doc, '--root', dir, '--out', out, '--strict', '--size', `${width}x${height}`],
		{ encoding: 'utf8', timeout: 60000, windowsHide: true });
	if (result.error) throw new Error(`Cannot run Preview. Check VACUUS_PREVIEW_CLI. ${result.error.message}`);
	if (result.status !== 0) throw new Error(`Preview failed: ${result.stderr || result.stdout || result.signal}`);
	return pixels(readFileSync(out), width, height);
}

function extrude(image, { sprites, width: stride }, padding) {
	for (const { path, x, y, width, height } of sprites) {
		let visible = false;
		for (let row = y; row < y + height; row++) {
			const left = 4 * (row * stride + x);
			const end = left + 4 * width;
			for (let i = left + 3; !visible && i < end; i += 4) visible = image[i] !== 0;
			for (let i = 0; i < padding; i++) {
				image.copy(image, left - 4 * (i + 1), left, left + 4);
				image.copy(image, end + 4 * i, end - 4, end);
			}
		}
		if (!visible) throw new Error(`${path} rendered fully transparent`);
		// Copy full padded rows last so both corners receive the nearest texel too.
		const top = 4 * (y * stride + x - padding);
		const bottom = top + 4 * (height - 1) * stride;
		const length = 4 * (width + 2 * padding);
		for (let i = 1; i <= padding; i++) {
			image.copy(image, top - 4 * i * stride, top, top + length);
			image.copy(image, bottom + 4 * i * stride, bottom, bottom + length);
		}
	}
}

function pack(sources, out, options, report, dir) {
	const name = options.name ?? 'atlas';
	const padding = Number(options.padding ?? 2);
	const limit = Number(options['max-size'] ?? 4096);
	const sprites = [];
	const names = new Set();
	for (const { path, file } of sources) {
		try {
			const slug = path.slice(0, -4).toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '');
			const id = name + '-' + slug;
			if (!slug || names.has(id)) throw new Error(`Empty or duplicate sprite name ${id}`);
			names.add(id);
			const ext = extname(path).toLowerCase();
			const src = sprites.length + ext;
			const bytes = readFileSync(file);
			const svg = ext === '.svg' && optimizeSvg(bytes);
			const { width, height } = svg ? svgSize(svg.root) : pngInfo(bytes);
			if (!(width > 0 && height > 0 && Math.max(width, height) + 2 * padding <= limit)) {
				throw new Error(`${width}x${height} with padding ${padding} does not fit ${limit}px`);
			}
			// Inputs never become executable markup or filesystem paths in the Preview document.
			writeFileSync(join(dir, src), svg ? svg.output : bytes);
			sprites.push({ id, path, width, height, src });
		} catch (error) {
			report.checks.push({ level: 'error', code: 'atlas.input', path, message: error.message });
		}
	}
	if (report.checks.length) return;
	const atlas = layout(sprites, padding, limit);
	if (!atlas) throw new Error(`Cannot fit ${sprites.length} padded sprites into ${limit}x${limit}. Split the inputs or raise --max-size`);
	const image = render(dir, atlas);
	extrude(image, atlas, padding);
	const sheet = [`@spritesheet ${name}`, '{', `\tsrc: ${name}.png;`];
	const classes = [];
	for (const { id, x, y, width, height } of atlas.sprites) {
		sheet.push(`\t${id}: ${x}px ${y}px ${width}px ${height}px;`);
		classes.push(`.${id} { display: inline-block; width: ${width}dp; height: ${height}dp; decorator: image(${id}); }`);
	}
	const rcss = [...sheet, '}', '', ...classes].join('\n') + '\n';
	const { width, height } = atlas;
	const manifest = { format: 1, name, width, height, padding,
		sprites: atlas.sprites.map(({ src, ...entry }) => entry) };
	report.atlas = manifest;
	emitGenerated([
		[join(out, name + '.png'), encode(image, width, height)],
		[join(out, name + '.rcss'), rcss],
		[join(out, name + '.json'), JSON.stringify(manifest, null, 2) + '\n'],
	], options.check, report);
}

export function runAssets(argv) {
	if (argv[0] === 'verify-stage') return import('./verify-stage.mjs').then(m => m.runVerifyStage(argv.slice(1)));
	const report = { format: 1, command: 'assets', checks: [] };
	let code = 2;
	try {
		const { values, positionals: [action, source, extra] } = parseArgs({ args: argv, allowPositionals: true, options: {
			out: { type: 'string' }, name: { type: 'string' }, 'max-size': { type: 'string' }, padding: { type: 'string' },
			check: { type: 'boolean' }, json: { type: 'boolean' }, help: { type: 'boolean', short: 'h' },
			root: { type: 'string' }, plugin: { type: 'string', multiple: true }, 'pack-plugin-demos': { type: 'boolean' },
		} });
		if (values.help) { console.log(usage); return 0; }
		if (!['pack', 'optimize', 'audit'].includes(action) || !source || extra !== undefined) throw new Error(usage);
		report.action = action;
		const input = resolve(source);
		if (action === 'audit') {
			if (values.out || values.check || values.name || values.padding || values['max-size']) throw new Error(usage);
			code = 1;
			audit(input, values, report);
		} else {
			if (!values.out || values.root || values.plugin || values['pack-plugin-demos']) throw new Error(usage);
			if (action === 'pack') {
				const limit = Number(values['max-size'] ?? 4096), padding = Number(values.padding ?? 2);
				if (!/^[a-z][a-z0-9]*(?:-[a-z0-9]+)*$/.test(values.name ?? 'atlas')) throw new Error('Use lowercase kebab-case for --name');
				if (!Number.isInteger(limit) || limit < 3 || limit > 4096) throw new Error('--max-size must be 3..4096');
				if (!Number.isInteger(padding) || padding < 1 || padding > 64) throw new Error('--padding must be 1..64');
			} else if (values.name || values.padding || values['max-size']) throw new Error(usage);
			code = 1;
			const out = resolve(values.out);
			const sources = sourceFiles(input, out, action === 'pack');
			if (action === 'optimize') optimize(sources, out, values, report);
			else {
				const dir = mkdtempSync(join(tmpdir(), 'vacuus-atlas-'));
				try { pack(sources, out, values, report, dir); }
				finally { rmSync(dir, { recursive: true, force: true }); }
			}
		}
	} catch (error) {
		report.checks.push({ level: 'error', code: code === 2 ? 'usage' : 'assets.' + report.action, message: error.message });
	}
	return finishReport(report, argv.includes('--json'), code);
}

// Mirror VaCuusBundle.cpp:49-71. Files in other enabled plugins have the
// project's extension rules, even when VaCuus itself excludes its demo art.
const packed = /\.(rml|rcss|css|m?js|png|jpe?g|svg|json|ttf|otf)$/i;
const runtime = /\.(rcss|css|ttf|otf)$/i;
const tests = /(^|\/)tests\//i;
const unquote = text => text.trim().replace(/^(["'])(.*)\1$/, '$2');
const imageTypes = /\.(png|jpe?g)$/i;
const roles = { image: imageTypes, 'svg-image': imageTypes, 'lottie-image': imageTypes, font: /\.(ttf|otf)$/i, svg: /\.svg$/i,
	lottie: /\.json$/i, script: /\.m?js$/i, link: /\.(rcss|css|rml)$/i };

function inventory(root, options, fail) {
	const builtin = realpathSync(DEVUI_ROOT);
	const roots = [...new Set([builtin, ...(options.plugin ?? []).map(path => realpathSync(path)), root])];
	const loose = new Map(), bundle = new Map();
	let bytes = 0;
	for (const dir of roots) {
		for (const path of walk(dir)) {
			const key = path.toLowerCase();
			const entry = { path, file: join(dir, path), dir };
			if (!loose.has(path)) loose.set(path, entry);
			if (!packed.test(path) || tests.test(path)) continue;
			if (dir === builtin && !options['pack-plugin-demos'] && !runtime.test(path)) continue;
			if (bundle.has(key)) {
				const first = bundle.get(key);
				fail('bundle.shadowed', path, `${first.file} shadows ${entry.file} under the cooked key ${key}`);
				continue;
			}
			bundle.set(key, entry);
			bytes += statSync(entry.file).size;
		}
	}
	if (bundle.size > 65536) fail('bundle.limit', root, 'The cooked index exceeds 65536 files');
	return { loose, bundle, bytes };
}

function assetRoot(input) {
	let dir = dirname(input);
	while (dir !== dirname(dir)) {
		if (basename(dir).toLowerCase() === 'devui') return dir;
		dir = dirname(dir);
	}
	return dirname(input);
}

export function audit(input, options, report) {
	const directory = statSync(input).isDirectory();
	const root = realpathSync(options.root ?? (directory ? input : assetRoot(input)));
	const source = realpathSync(input);
	if (!inside(root, source) || (!directory && !/\.rml$/i.test(input))) throw new Error('Expected an RML file or directory under the root');
	const fail = (code, path, message) => report.checks.push({ level: 'error', code, path, message });
	const { loose, bundle, bytes } = inventory(root, options, fail);
	report.bundle = { files: bundle.size, bytes };
	const documents = directory ? [...bundle.values()].filter(e => e.dir === root && inside(source, e.file)
		&& /\.rml$/i.test(e.path)).map(e => e.path) : [relative(root, source).split(sep).join('/')];
	if (!documents.length) throw new Error('No shipped RML documents found. Pass a document explicitly to diagnose exclusions');
	report.documents = documents;
	report.dependencies = [];
	const checked = new Set();
	for (const doc of documents) {
		const visited = new Set(), defined = new Set(), used = [];
		function visit(path, kind, owner, base = owner) {
			if (!path) return fail('asset.empty', owner, `Missing ${kind} reference`);
			if (/^(?:unreal:\/\/)|\{\{|^var\(/i.test(path)) {
				report.dependencies.push({ doc, owner, kind, path, runtime: true });
				return;
			}
			// SystemInterface.cpp:52-83 handles a leading slash as a DevUI path.
			let src = path.replaceAll('\\', '/');
			// Match VaCuusImageSource.h even for paths that posix.normalize would silently repair.
			if (kind === 'image' && path.startsWith('mask://')) {
				const key = path.slice('mask://'.length);
				if (key.includes('\\') || key.split('/').some(part => !part || part === '.' || part === '..')) {
					return fail('asset.path', owner, `Invalid mask path ${path}`);
				}
				src = '/' + key;
			}
			const target = src.startsWith('/') ? posix.normalize(src.slice(1)) : posix.join(posix.dirname(base), src);
			report.dependencies.push({ doc, owner, kind, path, target });
			if (/^(?:\/|\.\.(?:\/|$))|[:\0]/.test(target) || (kind === 'lottie-image' && /^(?:\/|\.\.(?:\/|$))/.test(posix.normalize(src)))) {
				return fail('asset.path', owner, `Invalid or escaping path ${path}`);
			}
			const entry = loose.get(target);
			const shipped = bundle.get(target.toLowerCase());
			if (!packed.test(target)) return fail('bundle.extension', owner, `Unsupported file extension in ${target}`);
			if (tests.test(target)) return fail('bundle.tests', owner, `Tests directories are excluded: ${target}`);
			if (!entry) {
				if (shipped) return fail('asset.case', owner, `Use ${shipped.path} instead of ${target}`);
				return fail('asset.missing', owner, `Missing ${target}`);
			}
			if (!shipped) return fail('bundle.demo', owner, `VaCuus demo excluded from the bundle: ${target}`);
			if (entry !== shipped) return fail('bundle.mismatch', owner, `Loose and cooked paths select different files for ${target}`);
			if (roles[kind] && !roles[kind].test(target)) return fail('asset.type', owner, `Invalid ${kind} source ${target}`);
			if (visited.has(target)) return entry;
			visited.add(target);
			try {
				const textFile = /\.(rml|rcss|css|svg|json)$/i.test(target);
				if (!textFile && checked.has(target)) return entry;
				const data = readFileSync(entry.file);
				if (!data.length || data.toString('utf8', 0, 42).startsWith('version https://git-lfs.github.com/spec/')) {
					throw new Error('Empty file or Git LFS pointer');
				}
				if (/\.png$/i.test(target)) {
					const { width, height } = pngInfo(data);
					Object.assign(entry, { width, height });
				}
				checked.add(target);
				if (textFile) {
					const text = data.toString('utf8').replace(/^\uFEFF/, '');
					if (/\.(rcss|css)$/i.test(target)) styles(text, target);
					else if (kind === 'lottie') {
						for (const asset of JSON.parse(text).assets ?? []) {
							if (asset.p && !/^data:image\//i.test(asset.p)) visit((asset.u ?? '') + asset.p, 'lottie-image', target);
						}
					} else if (/\.(rml|svg)$/i.test(target)) markup(text, target);
				}
				return entry;
			} catch (error) {
				fail('asset.invalid', target, error.message);
			}
		}

		function markup(text, path) {
			const clean = text.replace(/<!--[\s\S]*?-->/g, '')
				.replace(/(<script\b[^>]*?)(?<!\/)>([\s\S]*?)<\/script\s*>/gi, '$1>')
				.replace(/<style\b[^>]*>([\s\S]*?)<\/style\s*>/gi, (_, css) => { styles(css, path); return ''; });
			for (const [, rawTag, body] of clean.matchAll(tagPattern)) {
				const tag = rawTag.toLowerCase();
				const attrs = attributes(body);
				if (attrs.style) styles(attrs.style, path);
				if (tag === 'link') visit(attrs.href, 'link', path);
				if (tag === 'img' && attrs.sprite) used.push({ id: attrs.sprite, path });
				else if (['script', 'img', 'svg', 'lottie'].includes(tag) && attrs.src !== undefined) {
					visit(attrs.src, tag === 'img' ? 'image' : tag, path);
				}
				if (tag === 'image') {
					const href = attrs.href ?? attrs['xlink:href'];
					if (href && !/^data:image\//i.test(href)) visit(href, 'svg-image', path);
				}
			}
		}

		function styles(text, path) {
			const css = text.replace(/\/\*[\s\S]*?\*\//g, '');
			for (const [, type, block] of css.matchAll(/@(font-face|spritesheet)\b[^{]*\{([^}]*)\}/gi)) {
				const source = /(?:^|;)\s*src\s*:\s*([^;]+)/i.exec(block)?.[1];
				if (!source) { fail('asset.empty', path, `Missing @${type} src`); continue; }
				if (type.toLowerCase() === 'font-face') {
					for (const src of source.split(',')) {
						if (/^['"/]|^url\(/i.test(src.trim())) fail('font.path', path, `Use a bare root-relative font path: ${src}`);
						else visit(src.trim(), 'font', path, '');
					}
					continue;
				}
				const sheet = visit(unquote(source), 'image', path);
				for (const line of block.split(';')) {
					const [name, value] = line.split(':').map(s => s.trim());
					if (!name || /^(src|resolution)$/i.test(name)) continue;
					if (defined.has(name)) fail('sprite.duplicate', path, `Duplicate sprite ${name} in ${doc}`);
					defined.add(name);
					const parts = value?.split(/\s+/) ?? [];
					const [x, y, w, h] = parts.map(parseFloat);
					if (parts.length !== 4 || parts.some(p => !/^(?:0|(?:\d+(?:\.\d+)?|\.\d+)(?:px|dp))$/.test(p))
						|| w <= 0 || h <= 0 || (sheet?.width && (x + w > sheet.width || y + h > sheet.height))) {
						fail('sprite.bounds', path, `Invalid or out-of-bounds rectangle for ${name}`);
					}
				}
			}
			for (const [, rawFn, args] of css.matchAll(/\b(image|svg|url|tiled-box|tiled-horizontal|tiled-vertical|ninepatch)\(([^)]*)\)/gi)) {
				const fn = rawFn.toLowerCase();
				const tiles = fn.startsWith('tiled-') ? args.split(',') : fn === 'ninepatch' ? args.split(',', 2) : [args];
				for (const tile of tiles) {
					const src = unquote(/^\s*("[^"]*"|'[^']*'|[^\s,]+)/.exec(tile)?.[1] ?? '');
					if (!src || src.startsWith('#') || src === 'auto') continue;
					// SVGCache.cpp:386-393 uses the document even for an external RCSS decorator.
					if (fn === 'svg') visit(src, 'svg', path, doc);
					else if (fn === 'url') visit(src, 'url', path);
					else if (fn === 'ninepatch' || !/[./:]/.test(src)) used.push({ id: src, path });
					else visit(src, 'image', path);
				}
			}
		}

		visit(doc, 'document', '', '');
		for (const { id, path } of used) {
			if (!defined.has(id) && !/\{\{|^var\(/.test(id)) fail('sprite.missing', path, `Unknown sprite ${id} in ${doc}`);
		}
	}
	report.checks.push({ level: 'ok', code: 'assets.scanned',
		message: `Scanned ${documents.length} documents and ${report.dependencies.length} references, ${bundle.size} files in the bundle` });
	return { root, loose, bundle };
}
