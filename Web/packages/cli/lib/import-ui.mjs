// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { readFileSync, statSync } from 'node:fs';
import { resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { emitGenerated, finishReport } from './assets.mjs';

const usage = 'vacuus import-ui umg|figma <input.json> --out <directory> [--node <figma-id>] [--variables <local.json>] [--check] [--json]';
const escaped = s => String(s ?? '').replaceAll('&', '&amp;').replaceAll('<', '&lt;').replaceAll('>', '&gt;').replaceAll('"', '&quot;');
const json = object => JSON.stringify(object, null, 2) + '\n';
function load(path) {
	if (statSync(path).size > 64 * 1024 * 1024) throw new Error('Export exceeds 64 MiB. Select a smaller frame.');
	return JSON.parse(readFileSync(path, 'utf8').replace(/^\uFEFF/, ''));
}
function uniqueName(names, label, prefix = 'node') {
	const clean = String(label ?? '').toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 96).replace(/-$/, '');
	const base = !clean ? prefix : /^[a-z]/.test(clean) ? clean : prefix + '-' + clean;
	let i = 1, name = base;
	while (names.has(name)) name = base + '-' + (++i);
	names.add(name);
	return name;
}
function scalar(x) {
	if (!Number.isFinite(x) || Math.abs(x) > 1e7) throw new Error('Invalid numeric value');
	return Math.round(x * 1000) / 1000;
}
const px = x => scalar(x) + 'px';
function rgba(c, opacity = 1) {
	return '#' + [c.r, c.g, c.b, (c.a ?? 1) * scalar(opacity)].map(x => {
		if (scalar(x) < 0 || x > 1) throw new Error('Invalid RGBA color');
		return Math.round(x * 255).toString(16).padStart(2, '0');
	}).join('');
}
function hex(s) {
	if (typeof s !== 'string' || !/^#[0-9a-f]{6}([0-9a-f]{2})?$/i.test(s)) throw new Error('Invalid exported color');
	return s;
}
function variables(doc, warn) {
	const { variables: vars, variableCollections: collections } = doc.meta ?? doc;
	if (!vars || !collections || Object.keys(vars).length > 4096) throw new Error('Expected up to 4096 Figma local variables with collections');
	const seen = new Set(), variants = new Map(), palette = { colors: {}, metrics: {}, fonts: {}, variants: {} };
	const entries = Object.entries(vars).sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0);
	for (const c of Object.values(collections)) {
		for (const mode of c.modes) {
			if (mode.modeId === c.defaultModeId) continue;
			if (!variants.has(mode.name)) variants.set(mode.name, new Map());
			variants.get(mode.name).set(c, mode.modeId);
		}
	}
	if (variants.size > 64 || variants.size * entries.length > 65536) throw new Error('Too many variable modes');
	const names = new Map();
	for (const [id, v] of entries) {
		const group = { COLOR: 'colors', FLOAT: 'metrics', STRING: 'fonts' }[v.resolvedType];
		if (!['metrics','colors','fonts'].includes(group) || (group === 'fonts' && !v.scopes?.includes('FONT_FAMILY'))) {
			warn('figma.variable', 'Skipped a non-design variable', v.name);
			continue;
		}
		names.set(id, [group, uniqueName(seen, v.name, 'token')]);
	}
	if (!names.size) throw new Error('No supported design variables');
	function populate(target, modes) {
		const cache = new Map(), active = new Set();
		function value(id) {
			if (active.has(id)) throw new Error('Variable alias cycle at ' + id);
			if (cache.has(id)) return cache.get(id);
			if (!Object.hasOwn(vars, id) || active.size > 128) throw new Error('Missing or too deeply nested variable ' + id);
			active.add(id);
			const v = vars[id], c = collections[v.variableCollectionId];
			const raw = v.valuesByMode[modes.get(c) ?? c.defaultModeId];
			const resolved = raw?.type === 'VARIABLE_ALIAS' ? value(raw.id) : raw;
			cache.set(id, resolved);
			active.delete(id);
			return resolved;
		}
		for (const [id, [group, key]] of names) {
			const raw = value(id);
			const token = group === 'colors' ? rgba(raw) : group === 'metrics' ? px(raw) : raw;
			if (group === 'fonts' && (typeof raw !== 'string' || !/^[\p{L}\d][\p{L}\p{M}\d _-]*$/u.test(raw) || raw.trim() !== raw))
				throw new Error('Invalid font family in ' + key);
			if (target === palette || palette[group][key] !== token) (target[group] ??= {})[key] = token;
		}
	}
	populate(palette, new Map());
	const modeNames = new Set(['default']);
	for (const [name, modes] of variants) {
		const target = {};
		populate(target, modes);
		if (Object.keys(target).length) palette.variants[uniqueName(modeNames, name, 'mode')] = target;
	}
	return palette;
}

function frame(doc, requested) {
	const top = doc.document ?? doc;
	if (doc.nodes && requested && Object.hasOwn(doc.nodes, requested)) return doc.nodes[requested].document;
	if (!requested && ['DOCUMENT', 'CANVAS'].includes(top.type)) throw new Error('Select a frame or component with --node');
	if (!requested && top.type) return top;
	const stack = [top];
	while (stack.length) {
		const n = stack.pop();
		if (requested && n.id === requested) return n;
		for (const child of n.children ?? []) stack.push(child);
	}
	throw new Error('Figma node not found. Specify --node with a frame or component ID.');
}

function anchor(p, offset) {
	const percent = scalar(p * 100);
	if (!percent) return px(offset);
	if (!offset) return percent + '%';
	return 'calc(' + percent + '% ' + (offset > 0 ? '+ ' : '- ') + px(Math.abs(offset)) + ')';
}
function umg(n, parent, s, warn) {
	const flow = ['HorizontalBox', 'VerticalBox', 'ScrollBox'].includes(n.type);
	if (flow) {
		s.display = 'flex';
		s['flex-direction'] = n.type === 'HorizontalBox' || n.horizontal ? 'row' : 'column';
		if (n.type === 'ScrollBox') s.overflow = 'auto';
	} else if (!['CanvasPanel', 'Overlay', 'SizeBox', 'Border', 'Button', 'Image', 'TextBlock', 'Spacer'].includes(n.type)) {
		warn('node.unsupported', 'Preserved children of ' + n.type, n.name);
	}
	if (n.type === 'Image') warn('image.asset', 'Supply a DevUI image for ' + (n.asset ?? n.name), n.name);
	if (n.background) s['background-color'] = hex(n.background);
	if (n.color) s.color = hex(n.color);
	if (n.fontSize) s['font-size'] = px(n.fontSize);
	if (n.grow !== undefined) s['flex-grow'] = scalar(n.grow);
	for (const f of ['width','height']) if (n[f] != null) s[f] = px(n[f]);
	for (const f of ['padding','margin']) if (n[f]) s[f] = n[f].map(px).join(' ');
	if (parent?.type === 'Overlay') Object.assign(s, { position:'absolute', left:'0px', top:'0px' });
	if (n.canvas) {
		const c = n.canvas;
		const [y, w, h, x] = c.offsets.map(scalar);
		s.position = 'absolute';
		s['z-index'] = scalar(c.z ?? 0);
		const axis = (min, max, align, delta, size, start, end, dim) => {
			if (min !== max) {
				s[start] = anchor(scalar(min), delta);
				s[end] = anchor(1 - scalar(max), size);
				delete s[dim];
			} else {
				s[start] = anchor(scalar(min), delta - (c.autoSize ? 0 : size * scalar(align)));
				if (!c.autoSize) s[dim] = px(size);
			}
		};
		axis(c.minX, c.maxX, c.alignX, x, w, 'left', 'right', 'width');
		axis(c.minY, c.maxY, c.alignY, y, h, 'top', 'bottom', 'height');
		if (c.autoSize && (c.alignX || c.alignY)) warn('umg.autoSize', 'Review auto-sized pivot', n.name);
	}
	if (n.visibility === 'Collapsed') s.display = 'none';
	if (n.visibility === 'Hidden') s.visibility = 'hidden';
	if (n.visibility === 'HitTestInvisible') s['pointer-events'] = 'none';
}
function figma(n, parent, s, warn) {
	const box = n.absoluteBoundingBox, origin = parent?.absoluteBoundingBox;
	const auto = ['HORIZONTAL', 'VERTICAL'].includes(parent?.layoutMode) && n.layoutPositioning !== 'ABSOLUTE';
	if (box) {
		s.width = px(box.width);
		s.height = px(box.height);
		if (origin && !auto) {
			s.position = 'absolute';
			s.left = px(scalar(box.x) - scalar(origin.x));
			s.top = px(scalar(box.y) - scalar(origin.y));
		}
	}
	if (auto && n.layoutGrow) s['flex-grow'] = scalar(n.layoutGrow);
	if (auto && n.layoutAlign === 'STRETCH') s['align-self'] = 'stretch';
	if (n.layoutMode === 'HORIZONTAL' || n.layoutMode === 'VERTICAL') {
		s.display = 'flex';
		s['flex-direction'] = n.layoutMode === 'HORIZONTAL' ? 'row' : 'column';
		if (n.layoutWrap === 'WRAP') s['flex-wrap'] = 'wrap';
		if (n.itemSpacing > 0) s.gap = px(n.itemSpacing);
		s.padding = ['Top','Right','Bottom','Left'].map(edge => px(n['padding' + edge] ?? 0)).join(' ');
		const align = new Map([['MIN','flex-start'],['MAX','flex-end'],['CENTER','center']]);
		s['align-items'] = align.get(n.counterAxisAlignItems) ?? 'flex-start';
		s['justify-content'] = n.primaryAxisAlignItems === 'SPACE_BETWEEN' ? 'space-between' : align.get(n.primaryAxisAlignItems) ?? 'flex-start';
	}
	if (n.type === 'TEXT' && n.style?.fontSize) s['font-size'] = px(n.style.fontSize);
	if (n.cornerRadius) s['border-radius'] = px(n.cornerRadius);
	if (n.type === 'ELLIPSE') s['border-radius'] = '50%';
	if (n.clipsContent) s.overflow = 'hidden';
	const fills = (n.fills ?? []).filter(f => f.visible !== false);
	const paint = fills.find(f => f.type === 'SOLID');
	if (paint) s[n.type === 'TEXT' ? 'color' : 'background-color'] = rgba(paint.color, paint.opacity);
	if (fills.some(f => f.type === 'IMAGE')) warn('image.asset', 'Supply an exported image', n.name);
	if (fills.length > 1 || fills.some(f => !['IMAGE','SOLID'].includes(f.type)) || n.effects?.length)
		warn('figma.paint', 'Review non-solid layers or effects', n.name);
	if (!['FRAME','GROUP','COMPONENT','COMPONENT_SET','INSTANCE','TEXT','ELLIPSE','RECTANGLE','SECTION'].includes(n.type))
		warn('node.unsupported', 'Preserved bounds and children of ' + n.type, n.name);
	if (n.visible === false) s.display = 'none';
}

function render(source, root, warn) {
	const names = new Set(), components = [], index = [], rules = [
		'body { display: block; margin: 0px; width: 100%; height: 100%; font-family: LatoLatin; font-size: 16px; }',
		'div, button { display: block; position: relative; box-sizing: border-box; }',
	];
	function walk(n, parent, depth) {
		if (!n || typeof n.type !== 'string' || (n.children != null && !Array.isArray(n.children)))
			throw new Error('Invalid layer or widget');
		if (depth > 96 || names.size >= 4096) throw new Error('Select at most 4096 nodes and 96 levels');
		const id = uniqueName(names, n.name);
		const s = {};
		if (!depth) Object.assign(s, { width: '100%', height: '100%' });
		if (n.opacity !== undefined && n.opacity !== 1) s.opacity = scalar(n.opacity);
		(source === 'umg' ? umg : figma)(n, parent, s, warn);
		const attrs = { id, name:n.name, type:n.type, sourceId:n.id ?? n.name };
		index.push(attrs);
		if (source === 'figma' && ['COMPONENT','COMPONENT_SET','INSTANCE'].includes(n.type))
			components.push({ ...attrs, componentId:n.componentId ?? n.id, properties:n.componentProperties ?? {} });
		const button = source === 'umg' && n.type === 'Button';
		const tag = button ? 'button' : 'div';
		if (button) s['tab-index'] = 'auto';
		if (Object.keys(s).length) rules.push('#' + id + ' { ' + Object.entries(s).map(([k, v]) => k + ': ' + v + ';').join(' ') + ' }');
		const indent = '  '.repeat(depth);
		const kids = (n.children ?? []).map(child => walk(child, n, depth + 1));
		const inner = kids.length ? '\n' + kids.join('\n') + '\n' + indent : escaped(source === 'umg' ? n.text : n.characters);
		return indent + '<' + tag + ' id="' + id + '"' + (n.enabled === false ? ' disabled="disabled"' : '') + '>' + inner + '</' + tag + '>';
	}
	const body = walk(root, null, 0);
	const rml = '<rml>\n<head><link type="text/rcss" href="screen.rcss"/></head>\n<body>\n' + body + '\n</body>\n</rml>\n';
	return new Map([['screen.rml', rml], ['screen.rcss', rules.join('\n') + '\n'], ['components.json', json(components)], ['nodes.json', json(index)]]);
}

export function runImportUI(argv) {
	const report = { format: 1, command: 'import-ui', checks: [] };
	const warn = (code, message, path) => report.checks.push({ level: 'warning', code, message, path });
	let status = 2;
	try {
		const { values: opts, positionals: args } = parseArgs({ args: argv, allowPositionals: true, options: {
			out: { type:'string' }, node: { type:'string' }, variables: { type:'string' },
			check: { type:'boolean' }, json: { type:'boolean' }, help: { type:'boolean', short:'h' },
		} });
		if (opts.help) { console.log(usage); return 0; }
		const [kind, path] = args;
		if (args.length !== 2 || !['umg','figma'].includes(kind) || !opts.out || kind === 'umg' && (opts.node || opts.variables))
			throw new Error(usage);
		status = 1;
		const doc = load(path);
		let files;
		if (kind === 'umg') {
			if (doc.format !== 'vacuus-umg-1') throw new Error('Use vacuus.ExportWidget to export the widget tree');
			for (const b of doc.bindings ?? []) warn('umg.binding', 'Recreate binding in the model', b);
			if (doc.animations) warn('umg.animation', 'Recreate ' + doc.animations + ' widget animations', doc.source);
			files = render(kind, doc.root, warn);
		} else {
			const onlyTokens = !!(doc.meta ?? doc).variables && !doc.document && !doc.type;
			if (onlyTokens && (opts.variables || opts.node)) throw new Error('A variables-only export takes no frame options');
			files = onlyTokens ? new Map() : render(kind, frame(doc, opts.node), warn);
			if (onlyTokens || opts.variables) files.set('tokens.json', json(variables(onlyTokens ? doc : load(opts.variables), warn)));
		}
		const output = Array.from(files, ([name, data]) => [resolve(opts.out, name), data]);
		const inputs = [path, opts.variables].filter(Boolean).map(p => resolve(p));
		if (output.some(([destination]) => inputs.includes(destination))) throw new Error('Keep source exports outside the output directory');
		report.files = [...files.keys()];
		emitGenerated(output, opts.check, report);
	} catch (error) {
		report.checks.push({ level: 'error', code: status === 2 ? 'usage' : 'import-ui.invalid', message: error.message });
	}
	return finishReport(report, argv.includes('--json'), status);
}
