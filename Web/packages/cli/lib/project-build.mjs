// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { existsSync, readFileSync, readdirSync } from 'node:fs';
import { createRequire } from 'node:module';
import { basename, isAbsolute, join, relative, resolve, sep } from 'node:path';
import { isDeepStrictEqual } from 'node:util';
import { appConfig } from './build.mjs';
import { facadeManifestHash, PLUGIN_ROOT } from './paths.mjs';
import { readJson } from './project.mjs';
import { loadInlineMap } from './symbolicate.mjs';

export function findApps(projectDir) {
	const root = join(projectDir, 'Web', 'apps');
	if (!existsSync(root)) return [];
	return readdirSync(root).sort().map(name => join(root, name)).filter(dir => {
		const path = join(dir, 'package.json');
		if (!existsSync(path)) return false;
		try {
			return Object.hasOwn(readJson(path), 'vacuus');
		} catch {
			// Let the per-app check report unreadable packages and continue with the rest.
			return true;
		}
	});
}

function inside(root, file) {
	const path = relative(root, file);
	return !isAbsolute(path) && path !== '..' && !path.startsWith('..' + sep);
}

// esbuild labels source sections relative to the build's working directory.
// Ignore these labels when comparing the executable part across machines.
function executable(text) {
	return text.replaceAll('\r\n', '\n').replace(/^\/\*![\s\S]*?\*\/\s*/, '')
		.replace(/^  \/\/ [^\n]+$/gm, '').replace(/^\/\/# sourceMappingURL=.*/m, '').trim();
}

function contents(map) {
	return map.sourcesContent?.map(source => source?.replaceAll('\r\n', '\n'));
}

export async function inspectBuild(app, root, add) {
	const { cfg } = appConfig(app);
	if (![cfg.entry, cfg.outDir, cfg.bundleName].every(v => typeof v === 'string') ||
		!cfg.bundleName.endsWith('.js') || cfg.bundleName !== basename(cfg.bundleName)) {
		throw new Error('Expected vacuus.entry, vacuus.outDir and a .js bundleName');
	}
	const outfile = resolve(root, cfg.outDir, cfg.bundleName);
	if (isAbsolute(cfg.outDir) || !inside(root, outfile) || isAbsolute(cfg.entry)) {
		throw new Error('Use a relative app entry and an outDir under Content/DevUI');
	}
	const entry = join(app, cfg.entry);
	if (!existsSync(entry)) add('error', 'js.entry', 'Missing application entry', entry);
	if (!existsSync(outfile)) add('error', 'js.bundle', 'Missing bundle. Run vacuus build with the same DevUI directory', outfile);

	const esbuild = await import('esbuild');
	const expected = readJson(join(PLUGIN_ROOT, 'Web/packages/cli/package.json')).dependencies.esbuild;
	if (esbuild.version !== expected) {
		add('error', 'js.esbuild', `Expected esbuild ${expected}, found ${esbuild.version}. Reinstall the CLI workspace dependencies`, app);
	}

	const require = createRequire(join(app, 'package.json'));
	const preact = readJson(require.resolve('preact/package.json')).version;
	const pin = readJson(join(PLUGIN_ROOT, 'Web/packages/preact-vacuus/package.json')).dependencies.preact;
	if (preact !== pin) add('error', 'js.preact', `Expected preact ${pin}, found ${preact}`, app);
	if (!existsSync(entry)) return;

	// Use the transforms in build.mjs but keep every output in memory. Running the
	// project's npm scripts or replacing its last good UI would defeat diagnosis.
	const { outputFiles } = await esbuild.build({
		entryPoints: [entry], outfile, bundle: true, write: false, format: 'iife', charset: 'utf8',
		target: 'es2020', jsx: 'transform', jsxFactory: 'h', jsxFragment: 'Fragment',
		logLevel: 'silent', sourcemap: 'external',
	});
	add('ok', 'js.build', 'Compiled application in memory', entry);

	if (!existsSync(outfile)) return;
	const provenance = outfile.replace(/\.js$/, '.provenance.json');
	if (!existsSync(provenance)) {
		add('error', 'js.provenance', 'Missing bundle provenance. Run vacuus build', provenance);
	} else {
		const data = readJson(provenance);
		if (data.preactVersion !== preact || data.facadeManifestHash !== facadeManifestHash()) {
			add('error', 'js.provenance', 'Bundle uses a different Preact version or facade manifest. Run vacuus build', provenance);
		}
	}

	const current = readFileSync(outfile, 'utf8');
	const built = outputFiles.find(file => file.path === outfile);
	const map = outputFiles.find(file => file.path === outfile + '.map');
	let previous;
	try {
		previous = contents(loadInlineMap(outfile).map);
	} catch (error) {
		add('error', 'js.map', `Invalid inline source map. Run vacuus build. ${error.message}`, outfile);
		return;
	}
	if (!built || !map || executable(current) !== executable(built.text) ||
		!isDeepStrictEqual(previous, contents(JSON.parse(map.text)))) {
		add('error', 'js.stale', 'Bundle differs from the current sources. Run vacuus build', outfile);
	}
}
