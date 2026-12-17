// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { readFileSync, readdirSync, realpathSync, statSync } from 'node:fs';
import { basename, dirname, join, posix, resolve } from 'node:path';
import { parseArgs } from 'node:util';
import { audit, finishReport } from './assets.mjs';
import { DEVUI_ROOT } from './paths.mjs';

const usage = `vacuus verify-stage <document.rml|DevUI> --staged <platform-dir>
    [--mode auto|loose|manifest|bundle] [--manifest <listing>]...
    [--bundle /Game/Bundles/HUD.HUD --bundle-dump <game.log>]
    [--root <DevUI>] [--plugin <other-DevUI>]... [--pack-plugin-demos]
    [--include <DevUI-relative path>]... [--include-list <paths.json>]... [--json]
Loose files are compared byte for byte. Container listings establish paths only.
For cooked bundles, supply both package evidence and a matching vacuus.DumpBundle log.`;
const string = { type: 'string' }, many = { type: 'string', multiple: true };
const slash = path => path.replaceAll('\\', '/');
const virtual = path => slash(path).replace(/^(?:\.\.\/){3}/, '').replace(/^\.\//, '');
const game = path => /^(?!Engine\/)([^/]+)\/(?:Content|Plugins)\//.exec(path)?.[1];
const clean = path => path && !/[:\0]/.test(path) && !path.split('/').some(s => !s || s === '.' || s === '..');

// UAT places project content and plugin content at different mount points. A
// suffix match on just the VFS key could pick up a file from a disabled plugin.
function mountPath(path) {
	const value = virtual(path);
	if (!clean(value)) return;
	const plugin = /^(?:[^/]+\/)?Plugins\/(?:[^/]+\/)*([^/]+)\/Content\/(.+)$/.exec(value);
	if (plugin) return '/' + plugin[1] + '/' + plugin[2];
	const project = /^(?:(?!Engine\/)[^/]+\/)?Content\/(.+)$/.exec(value);
	if (project) return '/Game/' + project[1];
}

function stageFiles(root, rootMount) {
	const disk = new Map(), listings = [], archives = new Set(), containers = [];
	function visit(dir) {
		for (const item of readdirSync(join(root, dir), { withFileTypes: true })) {
			const path = posix.join(dir, item.name);
			if (item.isDirectory()) {
				if (!['Binaries', 'Intermediate', 'Saved', 'Source'].includes(item.name) || dir.includes('Content')) visit(path);
			} else if (item.isFile()) {
				if (!dir && /^Manifest_UFSFiles_[^/]+\.txt$/i.test(item.name)) listings.push(join(root, path));
				if ((!dir || /(^|\/)Paks$/.test(dir)) && /\.(?:pak|utoc|ucas)$/i.test(path) &&
					statSync(join(root, path)).size) archives.add(path);
				const key = basename(root) === 'DevUI' ? '/' + rootMount + '/DevUI/' + path :
					basename(root) === 'Content' ? '/' + rootMount + '/' + path : mountPath(path);
				if (!key || !(/^\/[^/]+\/DevUI\//.test(key) || /\.uasset$/i.test(key))) continue;
				if (disk.has(key)) throw new Error('Ambiguous staged path ' + key + '. Select one game directory');
				disk.set(key, path);
			}
		}
	}
	visit('');
	for (const path of archives) {
		if (/\.pak$/i.test(path) || (/\.utoc$/i.test(path) && archives.has(path.slice(0, -5) + '.ucas'))) containers.push(path);
	}
	const projects = new Set([...containers, ...disk.values()].map(game).filter(Boolean));
	if (projects.size > 1) throw new Error('Multiple games in staged directory. Select one platform and game');
	return { disk, listings, containers: containers.sort(), project: [...projects][0] };
}

function readText(path) {
	const data = readFileSync(path);
	const text = data.toString(data[0] === 255 && data[1] === 254 ? 'utf16le' : 'utf8');
	return text.replace(/^\uFEFF/, '').split(/\r?\n/);
}

// CopyBuildToStagingDirectory.Automation.cs:2964-2975 and :3040-3046 write
// different manifest forms. Only the destination of PrePak's quoted pair ships.
// A UE 5.8 listing can print one mount point followed by relative entries.
function readListing(path, containers, project, listed) {
	if (/NonUFSFiles/i.test(basename(path))) throw new Error('Check NonUFS files on disk. Use a UFS or container listing here');
	const lines = readText(path);
	const fields = lines[0].split(',').map(s => s.trim());
	const file = fields.indexOf('Filename'), container = fields.indexOf('ContainerName'), deleted = fields.indexOf('Deleted');
	const io = new Set(containers.filter(s => s.endsWith('.utoc')).map(s => basename(s, '.utoc')));
	const hasPak = containers.some(s => s.endsWith('.pak'));
	let rows = 0, mount = '', matchedPak = true;
	for (const line of lines) {
		if (!line.trim()) continue;
		const header = /Listing (.+?\.pak) with mount point "([^"]*)"/i.exec(line);
		if (header) {
			matchedPak = containers.some(c => basename(c) === basename(slash(header[1])));
			mount = slash(header[2]);
			continue;
		}
		let destination;
		if (file >= 0 && (container >= 0 || deleted >= 0)) {
			// IoStoreUtilities.cpp:956,1006-1015 and PakFileUtilities.cpp:3350-3366
			// use unquoted fields. Skip ambiguous rows and honor patch deletions.
			const values = line.split(',').map(s => s.trim());
			if (values.length !== fields.length || line === lines[0]) continue;
			if (container >= 0 && !io.has(values[container])) continue;
			if (deleted >= 0 && values[deleted] !== 'false') {
				listed.delete(mountPath(values[file]));
				rows++;
				continue;
			}
			destination = values[file];
		} else {
			const pak = /"([^"]+)"\s+offset:\s*\d+,\s*size:\s*\d+\s+bytes/.exec(line);
			if (pak && (!hasPak || !matchedPak)) continue;
			if (pak && mount && !slash(pak[1]).startsWith('../')) pak[1] = mount.replace(/\/?$/, '/') + pak[1];
			destination = pak?.[1] ?? /^"[^"]+"\s+"([^"]+)"/.exec(line)?.[1] ?? /^([^\t]+)\t.+/.exec(line)?.[1];
		}
		if (!destination) continue;
		const owner = game(virtual(destination));
		if (owner && project && owner !== project) continue;
		const key = mountPath(destination);
		if (key) listed.set(key, path);
		rows++;
	}
	if (!rows) throw new Error('No matching UFS, UnrealPak or IoStore rows in ' + path);
}

// VaCuusBundleMount.cpp:588-601 includes retained, unmounted records as well.
// Take one complete mounted index from the last dump. Never union old records.
function readDump(path, name) {
	const lines = readText(path);
	const start = lines.findLastIndex(line => /DumpBundle: \d+ record\(s\), \d+ mounted/.test(line));
	if (start < 0) throw new Error('Missing vacuus.DumpBundle output');
	let header;
	const sizes = new Map();
	let end = 0;
	for (const line of lines.slice(start + 1)) {
		const record = /'([^']+)' \[([^\]]+)\]: (\d+) entries, (\d+) bytes, [^,]+, hash ([a-f\d]{64}), served /i.exec(line);
		if (record) {
			if (header) break;
			if (record[1] === name && record[2] === 'MOUNTED') {
				header = { entries: Number(record[3]), bytes: Number(record[4]), hash: record[5] };
			}
			continue;
		}
		if (!header) continue;
		const row = /(?:^|LogVaCuus:\s*(?:Display:)?)\s*(\d+)\s+\+\s*(\d+)\s+(.+?)\s*$/.exec(line);
		if (!row) continue;
		const offset = Number(row[1]), size = Number(row[2]), key = row[3];
		// VaCuusBundle.h:49 and VaCuusBundle.cpp:397-405 align each entry to 64 bytes.
		if (!clean(key) || sizes.has(key) || offset !== Math.ceil(end / 64) * 64 || !Number.isSafeInteger(offset + size))
			throw new Error('Invalid cooked index entry ' + key);
		sizes.set(key, size);
		end = offset + size;
	}
	if (!header) throw new Error('No mounted record for ' + name + ' in the last dump');
	if (header.entries !== sizes.size || header.bytes !== end) throw new Error('Incomplete cooked index for ' + name);
	return { sizes, header };
}

function verify(source, options, report) {
	const add = (level, code, message, path) => report.checks.push({ level, code, message, path });
	const fail = (code, message, path) => add('error', 'stage.' + code, message, path);
	const { root, loose, bundle } = audit(source, options, report);
	if (report.checks.some(c => c.level === 'error')) return;
	const expected = new Set(report.dependencies.filter(d => !d.runtime).map(d => d.target));
	const dynamic = new Set(options.include ?? []);
	for (const file of options['include-list'] ?? []) {
		const entries = JSON.parse(readText(file).join('\n'));
		if (!Array.isArray(entries) || !entries.length || entries.some(p => typeof p !== 'string'))
			throw new Error('Expected a non-empty array of DevUI-relative paths in ' + file);
		for (const path of entries) dynamic.add(path);
	}
	for (const path of dynamic) {
		if (!clean(path) || !loose.has(path) || loose.get(path) !== bundle.get(path.toLowerCase()))
			return fail('include', 'Expected a shipped DevUI-relative file', path);
		expected.add(path);
	}
	const builtin = realpathSync(DEVUI_ROOT);
	const required = [...expected].sort().map(path => {
		const { dir, file } = loose.get(path);
		const mount = dir === builtin ? 'VaCuus' : dir === root ? 'Game' : basename(dirname(dirname(dir)));
		return { path, file, key: '/' + mount + '/DevUI/' + path };
	});
	const staged = realpathSync(options.staged);
	const { disk, listings, containers, project } = stageFiles(staged, root === builtin ? 'VaCuus' : 'Game');
	const manifests = options.manifest ?? listings;
	let mode = options.mode ?? 'auto';
	if (mode === 'auto') {
		if (options.bundle) mode = 'bundle';
		else if (required.some(e => disk.has(e.key)) || (!containers.length && !options.manifest)) mode = 'loose';
		else mode = 'manifest';
	}
	const stage = report.stage = { mode, containers, evidence: 'unverified', files: [] };
	const listed = new Map();
	function loadListings() {
		if (!containers.length) {
			fail('container', 'Expected a non-empty .pak or matching .utoc and .ucas files', staged);
			return false;
		}
		if (!manifests.length) {
			fail('opaque', 'Container contents are unknown. Supply --manifest or inspect an extracted stage', staged);
			return false;
		}
		stage.manifests = manifests;
		for (const path of manifests) {
			try { readListing(path, containers, project, listed); }
			catch (error) { fail('manifest', error.message, path); return false; }
		}
		add('warning', 'stage.paths', 'Listing evidence covers staged names only. Container bytes have not been read');
		return true;
	}
	let sizes;
	if (mode === 'bundle') {
		const name = options.bundle;
		const key = name.split('.')[0] + '.uasset';
		if (disk.has(key) && statSync(join(staged, disk.get(key))).size) {
			stage.package = { name, evidence: 'package-file', path: disk.get(key) };
		} else {
			if (!containers.length && !manifests.length) return fail('package', 'Missing cooked bundle package', key);
			if (!loadListings()) return;
			if (!listed.has(key)) return fail('package', 'Bundle package is absent from the listing', key);
			stage.package = { name, evidence: 'manifest-paths', path: key, manifest: listed.get(key) };
		}
		if (!options['bundle-dump']) return fail('index', 'Package found. Use --bundle-dump with the packaged game log to check its entries', name);
		try {
			const dump = readDump(options['bundle-dump'], name);
			sizes = dump.sizes;
			stage.index = dump.header;
		} catch (error) { return fail('index', error.message, name); }
		add('warning', 'stage.indexSizes', 'Mounted index compares paths and byte counts only. The reported bundle hash is not recomputed');
		stage.evidence = 'bundle-index';
	} else if (mode === 'manifest') {
		if (!loadListings()) return;
		stage.evidence = 'manifest-paths';
	} else stage.evidence = 'loose-bytes';
	const index = sizes ?? (mode === 'manifest' ? listed : disk);
	const folded = new Map([...index.keys()].map(key => [key.toLowerCase(), key]));
	let verified = 0;
	for (const { path, file, key } of required) {
		const lookup = sizes ? path.toLowerCase() : key;
		const result = { path, key: lookup, bytes: statSync(file).size, ok: false };
		stage.files.push(result);
		if (!index.has(lookup)) {
			const other = folded.get(lookup.toLowerCase());
			if (other) fail('case', 'Wrong case in staged path ' + other, path);
			else fail('missing', 'Missing dependency in ' + mode + ' stage at ' + lookup, path);
			continue;
		}
		if (sizes) result.stagedBytes = sizes.get(lookup);
		else if (mode === 'manifest') result.manifest = listed.get(lookup);
		else {
			result.stagedPath = disk.get(lookup);
			result.stagedBytes = statSync(join(staged, result.stagedPath)).size;
		}
		if (result.stagedBytes !== undefined && (result.stagedBytes !== result.bytes ||
			(mode === 'loose' && !readFileSync(file).equals(readFileSync(join(staged, result.stagedPath)))))) {
			fail('stale', mode === 'loose' ? 'Staged bytes differ from source' : 'Mounted size differs from source', path);
			continue;
		}
		result.ok = true;
		verified++;
	}
	add(verified === required.length ? 'ok' : 'warning', 'stage.scanned',
		`${verified}/${required.length} dependencies matched (${stage.evidence})`, staged);
}

export function runVerifyStage(argv) {
	const report = { format: 1, command: 'verify-stage', checks: [] };
	let code = 2;
	try {
		const { values, positionals } = parseArgs({ args: argv, allowPositionals: true, options: {
			staged: string, root: string, mode: string, bundle: string, 'bundle-dump': string,
			plugin: many, include: many, 'include-list': many, manifest: many, 'pack-plugin-demos': { type: 'boolean' },
			json: { type: 'boolean' }, help: { type: 'boolean', short: 'h' },
		} });
		if (values.help) { console.log(usage); return 0; }
		const mode = values.mode ?? 'auto';
		if (positionals.length !== 1 || !values.staged || !['auto', 'manifest', 'loose', 'bundle'].includes(mode) ||
			(mode === 'loose' && values.manifest) || ((values.bundle || values['bundle-dump']) && !['auto', 'bundle'].includes(mode)) ||
			((mode === 'bundle' || values['bundle-dump']) && !values.bundle)) throw new Error(usage);
		if (values.bundle && !/^\/[\w-]+\/(?:[\w-]+\/)*([\w-]+)\.\1$/.test(values.bundle))
			throw new Error('Expected the full BundleAssetPath, e.g. /Game/Bundles/HUD.HUD');
		code = 1;
		verify(resolve(positionals[0]), values, report);
	} catch (error) {
		report.checks.push({ level: 'error', code: code === 2 ? 'usage' : 'stage.invalid', message: error.message });
	}
	return finishReport(report, argv.includes('--json'), code);
}
