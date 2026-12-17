// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
import { existsSync, readdirSync, statSync } from 'node:fs';
import { basename, dirname, join, resolve, sep } from 'node:path';
import { parseArgs } from 'node:util';
import { PLUGIN_ROOT } from './paths.mjs';
import { projectFile, readJson, report } from './project.mjs';
import { inspectAssets } from './project-assets.mjs';
import { findApps, inspectBuild } from './project-build.mjs';

const usage = `vacuus doctor [--project <.uproject or directory>] [--engine <Unreal installation>]
              [--document <DevUI path>] [--font <DevUI path>] [--app <app directory>]
              [--devui-dir <directory>] [--expect-version <VaCuus version>] [--strict] [--json]
Searches the current directory and its parents for a project. --engine defaults to UE_ROOT.
Repeat --document, --font or --app. Defaults to project Content/DevUI and Web/apps/*.
Builds selected apps in memory. Exit 1 for errors or, with --strict, warnings. Exit 2 for usage.`;

const modules = ['VaCuus', 'VaCuusEditor', 'VaCuusJs', 'VaCuusRender', 'VaCuusRml'];
const platform = { win32: 'Win64', linux: 'Linux', darwin: 'Mac' }[process.platform];
const isFile = path => statSync(path, { throwIfNoEntry: false })?.isFile();

function* descriptors(dir, engine) {
	if (!existsSync(dir)) return;
	const entries = readdirSync(dir, { withFileTypes: true });
	const plugins = entries.filter(entry => entry.isFile() && /\.uplugin$/i.test(entry.name));
	if (plugins.length) {
		for (const { name } of plugins) yield { name: name.replace(/\.uplugin$/i, ''), file: join(dir, name), dir, engine };
		return;
	}
	for (const entry of entries) {
		if (entry.isDirectory() && !entry.name.startsWith('.')) yield* descriptors(join(dir, entry.name), engine);
	}
}

function engineInfo(root, project, add) {
	const association = project.EngineAssociation;
	const expected = typeof association === 'string' && /^(\d+\.\d+)(?:\.\d+)?$/.exec(association)?.[1];
	let version = expected;
	let engine;
	if (root) {
		engine = resolve(root);
		if (!existsSync(join(engine, 'Build', 'Build.version'))) engine = join(engine, 'Engine');
		const file = join(engine, 'Build', 'Build.version');
		if (isFile(file)) {
			const info = readJson(file);
			version = `${info.MajorVersion}.${info.MinorVersion}`;
			if (expected && version !== expected) {
				add('error', 'engine.mismatch', `Project requests UE ${expected}, installation is UE ${version}`, file);
			}
		} else {
			add('error', 'engine.install', 'Missing Engine/Build/Build.version. Pass --engine <Unreal installation>', engine);
		}
	} else {
		add('warning', 'engine.unverified', 'Pass --engine to verify the installed engine, engine plugins and binary build ID');
	}
	if (!version) add('warning', 'engine.unknown', 'Cannot infer the engine version from this project association');
	else if (!/^5\.[6-9]$/.test(version)) add('error', 'engine.unsupported', `Unsupported UE ${version}. Expected 5.6 through 5.9`);
	else add('ok', 'engine.version', `UE ${version} is supported`);
	return { engine, version };
}

function installation(root, project, { engine, version }, options, add) {
	const search = new Set([join(root, 'Plugins'), ...(project.AdditionalPluginDirectories ?? []).map(path => resolve(root, path))]);
	const found = [...search].flatMap(dir => [...descriptors(dir, false)]);
	if (engine) found.push(...descriptors(join(engine, 'Plugins'), true));
	const enabled = new Map((project.Plugins ?? []).map(ref => [ref.Name.toLowerCase(), ref.Enabled]));
	function active(plugin, descriptor) {
		// UE resolves a missing default differently for project and engine plugins
		// (PluginManager.cpp:456-473).
		return enabled.get(plugin.name.toLowerCase()) ?? ((descriptor.EnabledByDefault ?? !plugin.engine) &&
			(!plugin.engine || !project.DisableEnginePluginsByDefault));
	}
	const copies = found.filter(p => p.name.toLowerCase() === 'vacuus');
	if (!copies.length) {
		add('error', 'plugin.missing', 'Install VaCuus in Plugins/VaCuus or pass --engine for an engine installation', root);
	} else if (copies.length > 1) {
		add('error', 'plugin.duplicate', 'Multiple VaCuus installations found. Keep one copy', copies.map(p => p.file).join(', '));
	}

	const plugin = copies[0];
	if (plugin) {
		const descriptor = readJson(plugin.file);
		if (![1, 2, 3].includes(descriptor.FileVersion ?? descriptor.PluginFileVersion)) {
			add('error', 'plugin.format', 'Missing or unsupported plugin descriptor version', plugin.file);
		}
		if (!active(plugin, descriptor)) add('error', 'plugin.disabled', 'Enable VaCuus in the .uproject Plugins list', plugin.file);
		const expected = options['expect-version'] ?? readJson(join(PLUGIN_ROOT, 'VaCuus.uplugin')).VersionName;
		if (descriptor.VersionName !== expected) {
			add('error', 'plugin.version', `CLI expects VaCuus ${expected}, found ${descriptor.VersionName ?? 'no version'}`, plugin.file);
		} else add('ok', 'plugin.version', `VaCuus ${expected}`, plugin.file);
		const stamp = descriptor.EngineVersion;
		if (stamp && version && String(stamp).split('.').slice(0, 2).join('.') !== version) {
			add('error', 'plugin.engine', `VaCuus was packaged for UE ${stamp}, this project uses UE ${version}`, plugin.file);
		}
		for (const name of modules) {
			const mod = descriptor.Modules?.find(m => m.Name === name);
			if (!mod) add('error', 'plugin.module', `Missing ${name} module`, plugin.file);
			else if ((mod.PlatformAllowList?.length && !mod.PlatformAllowList.includes(platform)) || mod.PlatformDenyList?.includes(platform)) {
				add('error', 'plugin.platform', `${name} is unavailable for ${platform}`, plugin.file);
			}
		}
		const dependencies = new Set(['EnhancedInput', ...(descriptor.Plugins ?? [])
			.filter(p => p.Enabled && !p.Optional).map(p => p.Name)]);
		for (const name of dependencies) {
			const key = name.toLowerCase();
			if (enabled.get(key) === false) add('error', 'dependency.disabled', `Enable required plugin ${name}`, plugin.file);
			else if (engine && !found.some(p => p.name.toLowerCase() === key)) {
				add('error', 'dependency.missing', `Cannot find required plugin ${name}`, plugin.file);
			}
		}
		checkBinaries(plugin, root, engine, add);
	}

	const roots = [];
	if (plugin) roots.push(join(plugin.dir, 'Content', 'DevUI'));
	for (const item of found.sort((a, b) => a.name < b.name ? -1 : a.name > b.name ? 1 : 0)) {
		const dir = join(item.dir, 'Content', 'DevUI');
		if (item.name.toLowerCase() !== 'vacuus' && existsSync(dir) && active(item, readJson(item.file))) roots.push(dir);
	}
	roots.push(resolve(options['devui-dir'] ?? join(root, 'Content', 'DevUI')));
	return { plugin, roots };
}

function checkBinaries(plugin, project, engine, add) {
	const bin = join(plugin.dir, 'Binaries', platform);
	const file = join(bin, 'UnrealEditor.modules');
	if (!isFile(file)) {
		const missing = modules.filter(name => !isFile(join(plugin.dir, 'Source', name, name + '.Build.cs')));
		if (missing.length) {
			add('error', 'plugin.incomplete', `Missing binaries and module source for ${missing.join(', ')}`, plugin.dir);
		} else if (!existsSync(join(project, 'Source'))) {
			add('error', 'plugin.blueprint', 'Source install needs a C++ project or precompiled plugin binaries', plugin.dir);
		} else {
			add('warning', 'plugin.unbuilt', 'Build the project editor target to produce plugin binaries', bin);
		}
		return;
	}
	const manifest = readJson(file);
	for (const name of modules) {
		const binary = manifest.Modules?.[name];
		if (!binary || !isFile(join(bin, binary))) add('error', 'plugin.binary', `Missing ${name} editor binary. Rebuild the editor target`, file);
	}
	if (!engine) return;
	const engineFile = join(engine, 'Binaries', platform, 'UnrealEditor.modules');
	if (!isFile(engineFile)) {
		add('warning', 'engine.binary', 'Cannot verify the editor binary build ID', engineFile);
	} else if (!manifest.BuildId || manifest.BuildId !== readJson(engineFile).BuildId) {
		add('error', 'plugin.buildId', 'Plugin editor binaries belong to another engine build. Rebuild the editor target', file);
	}
}

export async function runDoctor(argv) {
	let options;
	try {
		const string = { type: 'string' };
		const list = { type: 'string', multiple: true };
		options = parseArgs({ args: argv, options: {
			project: string, engine: string, 'devui-dir': string, 'expect-version': string,
			document: list, font: list, app: list, strict: { type: 'boolean' }, json: { type: 'boolean' },
			help: { type: 'boolean', short: 'h' },
		} }).values;
		if (options.help) { console.log(usage); return 0; }
	} catch (error) {
		return report('doctor', argv.includes('--json'), [{ level: 'error', code: 'usage', message: error.message }], 2);
	}
	const checks = [];
	const add = (level, code, message, path) => checks.push({ level, code, message, path });
	try {
		const file = projectFile(options.project);
		const root = dirname(file);
		const project = readJson(file);
		if (![1, 2, 3].includes(project.FileVersion ?? project.ProjectFileVersion)) {
			add('error', 'project.format', 'Missing or unsupported Unreal project descriptor version', file);
		} else add('ok', 'project.found', basename(file), root);
		const engine = engineInfo(options.engine ?? process.env.UE_ROOT, project, add);
		const { plugin, roots } = installation(root, project, engine, options, add);
		if (options['devui-dir'] && !statSync(roots.at(-1), { throwIfNoEntry: false })?.isDirectory()) {
			add('error', 'asset.root', 'Missing DevUI directory', roots.at(-1));
		}
		inspectAssets(roots, options, add);
		const apps = options.app?.map(path => resolve(path)) ?? findApps(root);
		for (const app of apps) {
			const devui = !options['devui-dir'] && plugin && app.startsWith(plugin.dir + sep) ? roots[0] : roots.at(-1);
			try {
				await inspectBuild(app, devui, add);
			} catch (error) {
				const dependency = ['MODULE_NOT_FOUND', 'ERR_MODULE_NOT_FOUND'].includes(error.code);
				add('error', dependency ? 'js.dependency' : 'js.build',
					dependency ? `${error.message.split('\n')[0]}. Install the Web and app dependencies` : error.message, app);
			}
		}
		if (!apps.length) add('ok', 'js.skipped', 'No apps discovered in Web/apps. Use --app for a separate workspace');
	} catch (error) {
		add('error', 'project.read', error.message);
	}
	const failed = checks.some(item => item.level === 'error' || options.strict && item.level === 'warning');
	return report('doctor', options.json, checks, failed ? 1 : 0);
}
