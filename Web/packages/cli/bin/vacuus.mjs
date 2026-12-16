#!/usr/bin/env node
/*
 * @vacuus/cli — the VaCuus web toolchain (M5 Task 8, spec §3.1):
 *
 *   vacuus preview <rml> --out <png> render and verify a document with the standalone CLI
 *   vacuus audit <rml|json> --out <dir>   inspect rendered images and transient layout
 *   vacuus benchmark --help         run an isolated Unreal game-thread CPU measurement
 *   vacuus create <name>              scaffold a TSX app + its DevUI document
 *   vacuus build --app <dir>          bundle TSX -> Content/DevUI/<out>/, inline
 *                                     sourcemap, provenance manifest
 *   vacuus dev --app <dir>            watch mode riding the M2 live reload
 *
 * `build` and `dev` both take --devui-dir <dir> to write into a CONSUMER
 * PROJECT's Content/DevUI instead of the plugin's; `create` takes it too
 * (alongside --apps-dir) to scaffold there.
 *   vacuus lint <files...>            the RCSS/facade gotcha rules
 *   vacuus symbolicate --bundle <js>  map engine-logged stack positions to TSX
 *                                     (reads the stack from stdin or --stack)
 *   vacuus manifest [--check]         (re)extract the typings manifest from
 *                                     vacuus.d.ts; --check fails when stale
 */

import { readFileSync } from 'node:fs';
import { spawnSync } from 'node:child_process';
import { join } from 'node:path';
import { PLUGIN_ROOT } from '../lib/paths.mjs';
import { runCreate } from '../lib/create.mjs';
import { runBuild, runDev } from '../lib/build.mjs';
import { runLint } from '../lib/lint.mjs';
import { runManifest } from '../lib/manifest.mjs';
import { symbolicateStack } from '../lib/symbolicate.mjs';
import { DTS_PATH, MANIFEST_PATH } from '../lib/paths.mjs';

function flag(args, name) {
	const i = args.indexOf(name);
	if (i === -1) return undefined;
	const value = args[i + 1];
	args.splice(i, 2);
	return value;
}

async function main() {
	const [command, ...args] = process.argv.slice(2);

	switch (command) {
		case 'audit':
		case 'batch':
		case 'verify-engine':
		case 'serve':
		case 'capture':
		case 'record':
		case 'expect':
		case 'explore':
		case 'mcp':
		case 'benchmark':
		case 'preview': {
			const exe = join(PLUGIN_ROOT, 'Intermediate', 'Preview', process.platform === 'win32' ? 'vacuus.exe' : 'vacuus');
			const result = spawnSync(exe, [command, ...args], { stdio: 'inherit' });
			if (result.error) console.error(result.error.message, 'Build Tools/Preview first. See docs/buyer/preview.md');
			return result.status ?? 2;
		}
		case 'types': return (await import('../lib/schema.mjs')).runSchema(args);
		case 'doctor': return (await import('../lib/doctor.mjs')).runDoctor(args);
		case 'assets': return (await import('../lib/assets.mjs')).runAssets(args);
		case 'verify-stage': return (await import('../lib/verify-stage.mjs')).runVerifyStage(args);
		case 'import-ui': return (await import('../lib/import-ui.mjs')).runImportUI(args);
		case 'tokens': return (await import('../lib/tokens.mjs')).runTokens(args);
		case 'create': {
			const appsDir = flag(args, '--apps-dir');
			const devuiDir = flag(args, '--devui-dir');
			if (args.length !== 1) break;
			return runCreate(args[0], { appsDir, devuiDir });
		}
		case 'build': {
			const app = flag(args, '--app') ?? process.cwd();
			const devuiRoot = flag(args, '--devui-dir');
			return runBuild(app, devuiRoot ? { devuiRoot } : {});
		}
		case 'dev': {
			const app = flag(args, '--app') ?? process.cwd();
			// Same option as `build`: without it a consumer project's watch loop
			// wrote its bundle into the PLUGIN's Content/DevUI (bead c8t).
			const devuiRoot = flag(args, '--devui-dir');
			return runDev(app, devuiRoot ? { devuiRoot } : {});
		}
		case 'lint': {
			if (args.length === 0) break;
			return runLint(args);
		}
		case 'symbolicate': {
			const bundle = flag(args, '--bundle');
			const stackFile = flag(args, '--stack');
			if (!bundle) break;
			const stack = stackFile ? readFileSync(stackFile, 'utf8') : readFileSync(0, 'utf8');
			console.log(symbolicateStack(bundle, stack));
			return 0;
		}
		case 'manifest': {
			return runManifest(DTS_PATH, MANIFEST_PATH, args.includes('--check'));
		}
		default:
			break;
	}

	console.error('usage: vacuus <types|doctor|assets|verify-stage|import-ui|tokens|capture|record|mcp> --help | vacuus serve --help | vacuus expect --help | vacuus explore --help | vacuus audit --help | vacuus batch --help | vacuus verify-engine --help | vacuus benchmark --help | vacuus preview <document> --out <png> [--watch] | vacuus create <name> [--apps-dir <dir>] [--devui-dir <dir>] |');
	console.error('       build --app <dir> [--devui-dir <dir>] | dev --app <dir> [--devui-dir <dir>] |');
	console.error('       lint <files...> | symbolicate --bundle <js> [--stack <file>] | manifest [--check]');
	return 2;
}

process.exitCode = await main();
