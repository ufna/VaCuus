# Development and debugging

Edit RML, RCSS and JavaScript in VS Code or any text editor. VaCuus runs RmlUi and QuickJS, so a browser preview can give different results. Use **Preview** for repeatable screenshots, style inspection and JS traces. Use **Play In Editor** for live input, Blueprint breakpoints and game state. There is no browser DevTools connection or JavaScript breakpoint debugger.

## Run the text example on save

Start with the two files from [Setup](setup.md#send-text-between-javascript-and-blueprints). Install [matching Preview tools](preview.md#choose-a-desktop-build) under `Plugins/VaCuus/Intermediate/Preview`. Run the following from the folder containing your `.uproject`. For an engine install, adjust the executable path.

Create `Saved/Preview/echo-model.json` with a sample value for the model that Blueprint normally supplies.

```json
{ "ui": { "Reply": "Fixture reply" } }
```

Save this interaction as `Saved/Preview/echo-steps.json`.

```json
[
  { "focus": "msg" },
  { "text": "Hello" },
  { "expect": { "id": "msg", "value": "Hello" } },
  { "click": "send" },
  { "expect": { "id": "reply", "text": "Fixture reply" } }
]
```

```sh
./Plugins/VaCuus/Intermediate/Preview/vacuus preview Content/DevUI/MyHud/echo.rml --data Saved/Preview/echo-model.json --scenario Saved/Preview/echo-steps.json --watch --strict --styles --layout --debug --out Saved/Preview/echo.png
```

On Windows the executable is `vacuus.exe`. Leave the command running and open `Saved/Preview/echo.png` next to your source. Save a change to the background color in `echo.rml`. Each capture prints a JSON line. Check `ok` before trusting the PNG because a failed capture can leave an older image on disk. Open `Saved/Preview/echo.json` for the detailed report. Omit `--watch` for a single run.

## Find the rule that won

Find the entry with `id` equal to `send` in `elements`. In its `styles` list, look for `background-color`. The original example shows selector `#send`, the source file and line, and computed color `#155e75ff`. Inline and generated values may lack a source line.

If the rule is missing, check diagnostics and the [RCSS matrix](rcss-matrix.md). If the rule is present but the control is misplaced, inspect its box and parent. [Layout checks](preview.md#inspect-a-layout) flag overflow, hidden content and overlapping controls.

## Trace JavaScript

In `echo.js`, insert these lines inside the click handler just before `vacuus.emit`.

```js
console.log('Sending', input.getAttribute('value'));
if (typeof console.trace === 'function') console.trace('Send clicked');
```

In the report's `debug` array, look for the click on `send`, the message `Sending Hello`, the trace pointing to `echo.js` and an `emit` entry named `send`. Preview records the event name only. The reply shown here comes from the fixture. The game still needs to receive the payload and push the real reply.

For [TSX](project-tools.md#create-a-tsx-screen-in-your-game), run `vacuus dev` in a second terminal. Check that the build succeeded before debugging the last bundle. To map a stack back to TSX, save the stack as plain text in `Saved/Preview/trace.txt` and use the exact bundle that produced it.

```sh
node Plugins/VaCuus/Web/packages/cli/bin/vacuus.mjs symbolicate --bundle Content/DevUI/myhud/myhud_bundle.js --stack Saved/Preview/trace.txt
```

Look for the arrow from `myhud_bundle.js` to `src/hud.tsx`. In 2.5.0, copy only frames from the selected bundle into the trace file. That version also applies the bundle's source map to unrelated frames such as `preview.js`. Starting with 2.5.1, the CLI checks the script path first.

## Verify in Unreal

1. Open **Output Log** in the editor. Filter by `LogVaCuusJS` for `console.log`, `console.warn`, `console.error` and script errors. Use `LogVaCuus` for document, style and model diagnostics. The `console.trace` helper above is specific to Preview.
2. Run the widget in **Play In Editor**. Set a Blueprint breakpoint on the event bound to **On Js Event**. Type `Hello`, click **Send** and inspect the `text` entry in **Payload**. Step through **Update Whole Model** and check for `Received Hello`.
3. If a click works in Preview only, check the player input mode, cursor and focus. A div with a JS listener needs `vacuus-interactive` for the game to route the press to the UI.
4. Save an edit to a file under `Content/DevUI`. The editor reloads file-backed views. To keep drafts and scroll positions during edits, try [state preservation](runtime-iteration.md). Run `vacuus.ReloadUI` in the Unreal console for a clean reload.

For a harder-to-reproduce bug, [record the interaction and model data](capture.md) in a development build with a test account. Replay it in Preview and keep the failing scenario as a regression test.
