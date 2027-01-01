# Project bindings and Doctor

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.7.0) with Git LFS enabled.

Use `vacuus types` to catch a misspelled field or event before launching the game. Use `vacuus doctor` to check which plugin the project can load, which files its documents use, and whether the JavaScript on disk matches the app.

These commands run in Node. The examples start in the **game project directory** and use a project plugin. For an engine install, set `CLI` to the same file in the installed plugin. For JavaScript apps, install the [Web workspace dependencies](../../Web/README.md) and make sure the app can resolve Preact and its imports.

```sh
CLI=Plugins/VaCuus/Web/packages/cli/bin/vacuus.mjs
node "$CLI" doctor --project Game.uproject --engine "$UE_ROOT"
```

## Create a TSX screen in your game

For plain RML and JavaScript, skip Node and use the [Blueprint text example](setup.md#send-text-between-javascript-and-blueprints). For TSX, start beside your `.uproject` with Node.js 22.18 or newer. These commands assume the plugin is in `Plugins/VaCuus`. Keep both output paths explicit so the source and rendered files belong to your game.

```sh
CLI=Plugins/VaCuus/Web/packages/cli/bin/vacuus.mjs
npm install --prefix Plugins/VaCuus/Web
node "$CLI" create myhud --apps-dir Web/apps --devui-dir Content/DevUI
```

**In 2.5.1 and later**, the generated app points to the plugin's local Preact adapter. Run `npm install --prefix Web/apps/myhud`.

**On 2.5.0**, install the adapter explicitly with `npm install --prefix Web/apps/myhud --save-exact preact@11.0.1 ./Plugins/VaCuus/Web/packages/preact-vacuus`. In `Web/apps/myhud/src/hud.tsx`, delete the `useEffect` block that calls `vacuus.log`. Standalone Preview lacks that method. Add `id="bump"` to the `<button>` for the click check below.

Build the app. For the last two commands, install or build [matching Preview tools](preview.md) in the plugin's `Intermediate/Preview` directory.

```sh
node "$CLI" build --app Web/apps/myhud --devui-dir Content/DevUI
node "$CLI" preview Content/DevUI/myhud/myhud.rml --strict --expect app-root --out Saved/Preview/myhud.png
node "$CLI" preview Content/DevUI/myhud/myhud.rml --strict --click bump --out Saved/Preview/click.png
```

Look for `myhud ready` and `Clicks: 0` in the first report, then `Clicks: 1` in the second.

In Unreal, load `myhud/myhud.rml` on a [VaCuus View](setup.md). While editing `src/hud.tsx`, run `node "$CLI" dev --app Web/apps/myhud --devui-dir Content/DevUI` from the game directory. Check the terminal after each save. A failed build leaves the last successful bundle on screen.

## Generate bindings from Unreal

Create `Config/VaCuusBindings.json` in the game project. Start with a struct that ships with VaCuus.

```json
{
  "models": {
    "hud": "/Script/VaCuus.VaCuusMarkerFrame"
  },
  "events": {
    "select-marker": { "id": "string", "index": "number", "center": "boolean" },
    "close": {}
  }
}
```

Use the model name passed to `BindModel` or the Blueprint **Create Model From Struct** node. This file describes the contract for your UI. The game still binds each model on its view before loading the document.

* For a native `FPlayerHud` in module `MyGame` use `/Script/MyGame.PlayerHud`. Omit the C++ `F` prefix.
* For a Blueprint **Structure** asset use its object path, for example `/Game/UI/ST_Inventory.ST_Inventory`. Compile and save the structure first. Use the object path inside the quotes if **Copy Reference** includes a class name.
* The optional `events` object describes calls to `vacuus.emit`. List the required payload keys and use `boolean`, `number` or `string`. Use `{}` for a call without a payload. Runtime event handlers remain responsible for validating requests.
* Unreal treats `hud` and `HUD` as the same name. Choose distinct model and event names and keep the config spelling in TypeScript.

Open the project in Unreal Editor and run **`vacuus.ExportSchema`** in the console. It writes `Saved/VaCuus/bindings.json`. The editor uses the same reflected layout as the view, including Blueprint authored names and the rules for editable or Blueprint-visible properties. Check `LogVaCuus` for a missing struct, an empty layout or rejected fields. An export only inspects the chosen types and event declarations. It needs no running view and captures no gameplay values.

Generate declarations in your app. Substitute the directory containing your app's `package.json`.

```sh
node "$CLI" types --project Game.uproject --app Web/apps/hud
```

In `Web/apps/hud/src/hud.tsx`, import the type and give the existing host a project-specific type.

```ts
import type { ProjectBindings } from '../types/vacuus-project';

const ui = vacuus as ProjectBindings;
const hud = ui.model('hud');
const count = hud.get('Markers.size') ?? 0;
const id = count > 0 ? hud.get('Markers[0].Id') : null;
if (id !== null) {
  const queued = ui.emit('select-marker', { id, index: 0, center: true });
  if (queued === false) console.warn('Selection dropped');
}
const stop = ui.onModelChange('hud', () => console.log(hud.get('Width')));
// Call stop() when this component unmounts.
```

In Unreal, `true` means the request was queued. Verify delivery at `OnJsEvent`. [Preview](preview.md#scope-of-a-capture) can return `undefined`, so check for `false` explicitly before reporting a dropped request.

The type-only import adds no JavaScript. Keep the existing `vacuus.d.ts` for globals and other host methods. The generated module also exports `ProjectStructs`, `ProjectModels`, `ProjectModel<'hud'>` and `ProjectEvents`. Run your TypeScript checker with strict null checks. The bundler alone does not type-check.

Reads use dotted paths for nested structs, `Ranks[2]` for a scalar array, `Rows[2].Stats.Health` for a nested member of a struct row and `Rows.size` for the length. A read returns a scalar or `null`. A missing model, out-of-bounds index or invalid enum can produce `null`. TypeScript accepts a numeric index in the path. At runtime use non-negative decimal integers. Whole arrays, whole rows and containers nested inside array rows have no JS read operation. Enum names, text and soft object paths cross as strings.

## Diagnose the project

```sh
node "$CLI" doctor --project Game.uproject --engine "$UE_ROOT" \
  --document hud/hud.rml --app Web/apps/hud --strict --json
```

| Check | What to do if it fails |
| --- | --- |
| Project and plugin | Keep one installation in the project, an additional plugin directory or the engine. Enable VaCuus and Enhanced Input. See [installation](setup.md) for a Blueprint-only project. |
| Engine and versions | Pass the Unreal installation directory or its `Engine` directory. Doctor compares `Build.version` with a numeric project association and the plugin's engine stamp. Rebuild the editor target when binary build IDs differ. `--expect-version` overrides the VaCuus version expected by this CLI. |
| Documents and fonts | Start from `Content/DevUI`. Links, scripts and images resolve relative to the referring file. An `@font-face` source is a bare path from the DevUI root, such as `hud/fonts/Title.ttf`. See [font loading](gotchas.md). |
| JavaScript | Install the pinned dependencies. Resolve the first compiler error and run `node "$CLI" build --app Web/apps/hud --devui-dir Content/DevUI`. Doctor builds in memory and checks the existing bundle, embedded sources and provenance. It leaves the running UI untouched. |

Without `--document`, Doctor scans project RML and RCSS files. Repeat `--document` to select documents and `--font` to check extra runtime font files. Use DevUI paths for both. Loose files resolve in order from VaCuus, other enabled plugin roots sorted by name and finally the project. `--devui-dir` replaces the project's DevUI directory for these checks.

Doctor discovers apps under `Web/apps/*` with a `vacuus` block in `package.json`. Repeat `--app` to select specific apps. An app inside the VaCuus plugin defaults to that plugin's DevUI directory.

Doctor performs static checks. It cannot verify mounted cooked bundles, dynamic references, glyph coverage or whether a game registers a family at runtime. A source build with a GUID engine association needs `--engine` or `UE_ROOT` to identify the installed version. Doctor reads desktop editor module manifests for the current host platform. It never launches Unreal.

## Use in CI

Refresh the schema in the editor after a C++ rebuild, a Blueprint struct change or a configuration edit. With a fresh export, these commands run without Unreal.

```sh
node "$CLI" types --project Game.uproject --app Web/apps/hud --check --json
node "$CLI" doctor --project Game.uproject --engine "$UE_ROOT" --strict --json
```

`types --check` compares the config with the export and the declarations with their generated contents. It does not write files. An old schema cannot reveal a struct change by itself. If another job produces the schema, use `--schema path/to/bindings.json`. Add `--project` to verify the configuration too. Use `--out path/to/bindings.d.ts` instead of `--app` to choose a different output file.

Both commands return `0` for success, `1` for a failed check and `2` for invalid options. Doctor's `--strict` also fails on warnings. `--json` emits a single object with `format`, `command`, `ok` and `checks`. Each check has a `level`, `code`, `message` and an optional `path`. Reports can include absolute local paths.
