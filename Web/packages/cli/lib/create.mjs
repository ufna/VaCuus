/*
 * `vacuus create <name>` — scaffolds a TSX app in two halves that mirror how
 * the pieces are consumed:
 *
 *   Web/apps/<name>/            the TSX sources + tsconfig + a copy of
 *                               vacuus.d.ts (IDE-complete standalone)
 *   Content/DevUI/<name>/       the document skeleton (<name>.rml, <name>.rcss,
 *                               vacuus-base.rcss) — the engine-facing half,
 *                               where `vacuus build` also lands the bundle
 *
 * The template mandates the E-P1 shape: render at module scope into a dedicated
 * empty mount div (template/src/hud.tsx carries the argument).
 */

import { cpSync, mkdirSync, readFileSync, writeFileSync, existsSync } from 'node:fs';
import { join, relative, resolve, sep } from 'node:path';
import { DEVUI_ROOT, DTS_PATH, PLUGIN_ROOT, TEMPLATE_ROOT } from './paths.mjs';

function fill(template, name) {
	return template.replaceAll('__APP_NAME__', name).replaceAll('__APP_DIR__', name);
}

// Keep generated paths portable when a game and its plugin move together.
function pathFrom(dir, target) {
	return relative(dir, target).split(sep).join('/') || '.';
}

export function runCreate(name, { appsDir, devuiDir } = {}) {
	if (!/^[a-z][a-z0-9_-]*$/.test(name)) {
		console.error(`invalid app name '${name}': lowercase [a-z0-9_-], starting with a letter`);
		return 1;
	}

	const web = join(PLUGIN_ROOT, 'Web');
	const workspaceApps = join(web, 'apps');
	appsDir = appsDir ?? workspaceApps;
	devuiDir = devuiDir ?? DEVUI_ROOT;
	const appDir = join(appsDir, name);
	const docDir = join(devuiDir, name);
	if (existsSync(appDir) || existsSync(docDir)) {
		console.error(`refusing to overwrite: ${existsSync(appDir) ? appDir : docDir} already exists`);
		return 1;
	}

	const tpl = (file) => readFileSync(join(TEMPLATE_ROOT, file), 'utf8');
	const cli = join(web, 'packages/cli/bin/vacuus.mjs');
	const external = resolve(appsDir) !== workspaceApps;
	const pkg = JSON.parse(fill(tpl('package.json.tpl'), name));
	if (external) {
		// npm only links sibling workspace packages for apps inside the plugin.
		// The bundler also resolves preact/package.json from the app itself.
		const adapter = join(web, 'packages/preact-vacuus');
		pkg.dependencies['@vacuus/preact'] = 'file:' + pathFrom(appDir, adapter);
		pkg.dependencies.preact = JSON.parse(readFileSync(join(adapter, 'package.json'), 'utf8')).dependencies.preact;
	}
	const readme = fill(tpl('README.md.tpl'), name)
		.replaceAll('__CLI__', () => pathFrom(appDir, cli))
		.replaceAll('__DEVUI__', () => pathFrom(appDir, devuiDir))
		.replace('__INSTALL__', external ? 'npm install' : 'npm install --prefix ../..');

	// The app half.
	mkdirSync(join(appDir, 'src'), { recursive: true });
	mkdirSync(join(appDir, 'types'), { recursive: true });
	writeFileSync(join(appDir, 'package.json'), JSON.stringify(pkg, null, '\t') + '\n');
	writeFileSync(join(appDir, 'src', 'hud.tsx'), fill(tpl('src/hud.tsx'), name));
	writeFileSync(join(appDir, 'tsconfig.json'), tpl('tsconfig.json'));
	writeFileSync(join(appDir, 'README.md'), readme);
	writeFileSync(join(appDir, 'types', 'vacuus.d.ts'),
		'// Copied by `vacuus create` for standalone IDE typing.\n' +
		'// CANONICAL: Web/packages/cli/types/vacuus.d.ts (the manifest pipeline reads that one).\n\n' +
		readFileSync(DTS_PATH, 'utf8'));

	// The document half.
	mkdirSync(docDir, { recursive: true });
	writeFileSync(join(docDir, `${name}.rml`), fill(tpl('app.rml.tpl'), name));
	writeFileSync(join(docDir, `${name}.rcss`), fill(tpl('app.rcss.tpl'), name));
	cpSync(join(TEMPLATE_ROOT, 'vacuus-base.rcss'), join(docDir, 'vacuus-base.rcss'));

	console.log(`created ${appDir}`);
	console.log(`created ${docDir} (${name}.rml, ${name}.rcss, vacuus-base.rcss)`);
	console.log('next:');
	const here = path => pathFrom(process.cwd(), path);
	console.log(`  npm install --prefix "${here(external ? appDir : web)}"`);
	console.log(`  node "${here(cli)}" build --app "${here(appDir)}" --devui-dir "${here(devuiDir)}"`);
	console.log(`  # load '${name}/${name}.rml' in a VaCuus view`);
	return 0;
}
