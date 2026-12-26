# Working on VaCuus UI with an AI coding agent

Treat the RML, RCSS, TSX, data fixtures and expected states as the source of truth.
After an edit, rebuild any changed TSX and use [automated preview](preview.md) to
capture every target state. Check the JSON diagnostics and geometry, compare
screenshots and correct the source until the checks pass. Use the Unreal log
and engine tests for input routing, world panels, game bindings and materials.

Use [the 2.0 agent tools](agent-tools.md) to keep Preview warm between edits,
check layout jitter, replay a scenario in Unreal or connect to a development
game over MCP. The live bridge requires an explicit game launch option.
[Summit Ops](advanced-game-ui.md) includes replayable inventory transfers,
controller focus checks, a map and a skill tree.

Start with the [game components](game-components.md) for inventories, meters,
objectives and actions. The [layout guide](layout.md) covers grid tracks and
length arithmetic. Use [accessibility checks](accessibility.md) when adding controls.

Point your assistant at this file. If you use Claude Code, Codex, Cursor or Copilot, the
cheapest way is one line in your project's own `CLAUDE.md` / `AGENTS.md`:

```markdown
UI is VaCuus (HTML/CSS off the game thread). Before touching anything under
Content/DevUI, read Plugins/VaCuus/docs/buyer/ai-guide.md and
Plugins/VaCuus/docs/buyer/rcss-matrix.md.
```

---

## 1. The five facts that change how you write

1. **RCSS is not CSS, and it fails in three different ways — know which one you are in.**
   The style language is RmlUi's: a deliberate subset with its own additions.
   - *Rejected at parse* → a warning names the file and line. An unsupported timing
     function such as `steps(4)` discards the entire transition declaration.
   - *Parsed, then skipped* → a filter like `grayscale` parses, but the renderer
     warns and skips it. Use `blur(...)` or a registered [Unreal material](native-materials.md) with `material(key)`.
     Query `vacuus_materials` for names and parameters before generating effects.
   - *Invalid substitution* → a missing variable without a fallback or incompatible
     units can invalidate an otherwise valid declaration. Inspect resolved values
     with `preview --styles`.
2. **`rcss-matrix.md` is generated from the exact engine in this package.** It is the
   authority, not your training data and not this page. Check a property there *before*
   you write it. If it is not in that file, it does not exist.
3. **Documents are plain text on disk.** `.rml` is the markup, `.rcss` the styles. There is
   no editor asset for the document. Connect it to game logic in Blueprint or C++.
4. **The UI runs on its own thread.** You never touch it directly. Everything goes through
   `UVaCuusView` from the game thread; the plugin marshals it. If you find yourself wanting
   to call into the UI from a worker thread, stop — that is not an API you are missing, it
   is one that deliberately does not exist.
5. **There is no browser.** No `<a href>` navigation, no `fetch`, no DOM
   library you remember. Navigation is the host calling `LoadDocument`; layout includes grid, flexbox
   and absolute positioning; data comes from bound `UPROPERTY`s.

## 2. Choose a guide by task

| When | Read |
| --- | --- |
| Before the first document | [`setup.md`](setup.md) §2 — where files live, and the two host classes |
| Before writing any style | [`rcss-matrix.md`](rcss-matrix.md) — the supported surface, generated |
| Before the first authoring session | [`gotchas.md`](gotchas.md) — 27 numbered recorded findings |
| Before optimising anything | [`perf-guide.md`](perf-guide.md) — measured budgets, not guesses |
| Before adding vector assets | [`vector-assets.md`](vector-assets.md) — SVG/Lottie markup, bundles and rasterization cost |
| Before the second language | [`localization.md`](localization.md) — the table, the two readers' different timing, and the Latin-only shipped font |

### Implementation and verification

| Task | Start here | Check |
| --- | --- | --- |
| Send text from a widget and show the reply | [RML, JS and Blueprint example](setup.md#send-text-between-javascript-and-blueprints) | Use `OnJsEvent` for `vacuus.emit`, `OnModelWrite` for binding writes and `CallJs` to invoke a JS function. |
| Pass Blueprint values to a JS function | [Call Js and typed arguments](setup.md#call-a-javascript-function-from-blueprint) | Check the plugin version before using the Make JS nodes. |
| Debug a style or click handler | [Development and debugging](development-and-debugging.md) | Inspect `--styles` and `--debug` in Preview, then check the handler in Unreal. |
| Look up a JS method, event or payload | [Host declarations](../../Web/packages/cli/types/vacuus.d.ts) | Check the file in the installed plugin for your version. |
| Create a TSX screen in a game | [Project setup](project-tools.md#create-a-tsx-screen-in-your-game) | Build into the game's `Content/DevUI` and click the counter in Preview. |
| Check project-specific types or find a stale bundle | [Project bindings and Doctor](project-tools.md) | Export the schema in Unreal, then run `types --check` and `doctor --strict`. |
| Connect a ViewModel or the Gameplay Ability System | [Model integrations](model-integrations.md) | Bind the model before loading the document. |
| Import a Widget Blueprint or Figma design | [Import guide](import-ui.md) | Review the conversion report and check the rendered result. |
| Record a session and turn it into a test | [Capture](capture.md) and [agent QA](agent-qa.md) | Replay with a fixture, then verify game callbacks in Unreal. |
| Preserve state across reloads | [Runtime iteration](runtime-iteration.md) | Give controls stable IDs and test a reload. |
| Add feedback or a loading screen | [Feedback and loading](feedback-loading.md) | Test the transition in the running game. |
| Route input for split screen, touch or VR | [Multiplayer input](multiplayer-input.md) | Check each local player's view in Unreal. |
| Verify packaged UI files | [Staged assets](assets-and-tokens.md#verify-a-cooked-or-staged-game) | Run `verify-stage` against the actual staged build. |

[Preview with `--debug`](preview.md#scope-of-a-capture) records emitted event names.
To check payloads and delivery, observe the receiving handler in Unreal.

Read `gotchas.md` in full once.
The entries most likely to bite a model working from web habits:

- **#1** — your first document collapses into one line. There is no user-agent stylesheet;
  link `/M5Hud/vacuus-base.rcss` first or use the local copy from `vacuus create`.
- **#2 / #2b** — use static `box-shadow` values and alpha in `mask-image`.
  [Layer examples](layers.md) cover nesting and GPU costs.
- **#3 / #3b** — use `linear`, `ease`, `ease-in`, `ease-out`, `ease-in-out` or an RCSS
  tween. Duration and delay accept `s`, `ms` and [calculations](layout.md#transforms-and-transitions).
- **#5** — `@font-face src` starts at the DevUI root. Ordinary `<link>` and `<script>` paths are document-relative.
- **#9** — bind data models **before** `LoadDocument`, or the model binds to nothing.
- **#13** — check [supported Grid syntax](layout.md) before choosing tracks.

## 3. Where files go

Write to `<Project>/Content/DevUI`. The game checks VaCuus first, then other enabled
plugins in name order, then your project. A project file **cannot shadow** a
same-named plugin file. See [Setup](setup.md) for the full lookup order.

So a screen is `<Project>/Content/DevUI/MyHud/myhud.rml` plus `myhud.rcss`, and the host
refers to it as `MyHud/myhud.rml`.

## 4. Hosting a document

Two classes, both usable from Blueprint and from C++:

- **`UVaCuusWidget`** ("VaCuus View" in the UMG palette) — screen space.
- **`UVaCuusWorldComponent`** ("VaCuus World Panel") — a pixel panel on a quad in the world.

Both take a `Document` path and `bAutoLoadDocument`, and both hand back a `UVaCuusView*`
from `GetView()`. That view is the entire runtime surface: `LoadDocument`, `Close`, the
data-model bindings, input and status.

If you add C++ that touches either, your module's `.Build.cs` needs **`VaCuus`,
`VaCuusRender` and `UMG`**. Omitting `UMG` compiles fine and fails at link with
`undefined symbol: UWidget::TakeWidget()` — `setup.md` §2 explains why UBT does not supply
it for you. The full runnable sequence, including teardown order, is in that section; the
plugin also ships it as a live reference (`vacuus.UMGDemo`).

## 5. Verify the rendered state

Use the [standalone preview](preview.md) during iteration. For example, from a
source checkout with the CLI built, verify the inventory after selection.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/FieldKit/kit.rml \
  --click gear-cell --expect detail --a11y --strict --out Saved/Preview/cell.png
```

Check the output JSON, screenshot and sibling geometry report. Use the engine for
integration checks and for states that need its rendering or game data.

For multi-step changes, save a [scenario](preview.md#replay-a-scenario) next to
your fixtures. Assert the state before and after each interaction. Use
`--styles` to trace a property, `--layout` to detect clipping and explicit
`--inside` or `--no-overlap` checks for the geometry you must preserve.
Run the [screen matrix](preview.md#test-a-screen-matrix) at your target resolutions.
Use [Enhanced Input](game-input.md) for live player bindings and
[world markers](markers.md) to project actors into the HUD. Verify those in a
running game. The [engine comparison](preview.md#compare-with-unreal) checks
a document's rendered pixels independently of those gameplay systems.

**Read the log first, every time.** Every RmlUi diagnostic reaches the Unreal log in every
configuration, including Shipping — asserts are compiled out of a shipping build, the log
lines are not. So silence in `LogVaCuus` is real evidence rather than missing
instrumentation, and a `Warning: [Rml] Syntax error parsing property declaration '…' in
<file>: <line>` is the answer to most "why does my style do nothing" questions, already
written down, with the file and line in it.

Run the shipped suite — it is the fastest way to know the plugin itself is healthy on this
machine before you go blaming your document:

```bash
<Engine>/Binaries/<Platform>/UnrealEditor-Cmd <Project>.uproject \
  -unattended -nullrhi -nosplash -ExecCmds="Automation RunTests VaCuus; Quit"
```

It exits by itself with a status -- 0 when everything passed -- because that `Quit` belongs
to `Automation` (it splits its own argument on `;`); `setup.md` §4 items 1 and 4.

Render your own screen headlessly and look at the pixels:

```bash
<Engine>/Binaries/<Platform>/UnrealEditor <Project>.uproject \
  -game -RenderOffscreen -ForceRes -resx=1920 -resy=1080 \
  -ExecCmds="<your console command that shows the UI>,"
```

Press a button the same way the player would, by its id, and read who took the press:

```bash
  -ExecCmds="<your console command that shows the UI>, vacuus.Click ready-btn 1.0,"
```

The log line ends `taken by THE UI` or `taken by THE GAME`; a missing or hidden element is
an Error naming why. Prefer it to `vacuus.M2Demo.Drag`'s coordinates for anything but a
drag: coordinates move with every `data-if` and every resize.

`setup.md` §4 has the four traps in that pipeline, each with the engine line that causes
it. The two that waste the most agent time: **`-ExecCmds` splits on commas, not
semicolons**, and its value swallows every argument to its right — so it goes last and its
value ends with a comma. And **`-RenderOffscreen` without `-ForceRes` ignores your
`-resx`/`-resy`**, so every pixel assertion you make is about the wrong frame.

Iterate without restarting: the editor watches `Content/DevUI` and reloads a changed
document during PIE; `vacuus.ReloadUI` does the same at runtime. This is the loop the
product is built around — a file save, not a compile.

**Building drag'n'drop?** Read `gotchas.md` #24 before writing a handler — all four of its
surprises (which `drag` values even send drop events, where `dragdrop` fires and what is
not in it, who highlights targets, and why reparenting inside `dragdrop` kills the drag)
cost real debugging time in a UI that looks *almost* right. The shipped reference is
`vacuus.DragDemo` (`Content/DevUI/drag_demo.*`); drive a drag headless with
`vacuus.M2Demo.Drag <x0> <y0> <x1> <y1>` (press, move, release through real Slate
routing — works for whichever demo is on), and copy `VaCuus.Js.DragDrop`
(`Source/VaCuusJs/Private/Tests/VaCuusJsDragDropTest.cpp`) as the template for proving
your own drag through the input path: enqueue press/moves/release, read the model back
through JS.

## 6. Rules for an agent, specifically

**Do not invent RCSS.** If you cannot find the property in `rcss-matrix.md`, it does not
exist, and writing it produces a document that renders and is wrong. Reaching for a CSS
feature you remember is the single most likely way to waste a session here.

**Read the log before forming a theory.** Most of what you would otherwise deduce is
already written down there with a file and a line number. Forming a hypothesis about a
rendering problem without having looked is how sessions get spent on the wrong half.

**Do not report success from "it compiled" or "the file was written".** Neither is
evidence about a UI. Run something that renders, or read a log, and say which one you did.

**When the screen is wrong and the log is clean, suspect the sheet, not the plugin.** The
renderer places boxes exactly where the styles ask. Two boxes drawn on top of each other is
almost always two rules that both claim the same anchor.

**Prefer measuring to reasoning about layout.** Guessing coordinates from a stylesheet is
how overlaps ship. The demos expose measured geometry at runtime; use it.

**Do not weaken the thread rule.** Every call into the UI is from the game thread through
`UVaCuusView`. There is no supported path around it, and code that tries will assert.

**Say when you have not verified something.** A claim about how a screen looks, made
without rendering it, is a guess — mark it as one.

## 7. If you are stuck

- Style has no effect → it is almost certainly not supported. Check `rcss-matrix.md`.
- Document renders as one line → `gotchas.md` #1.
- Text is invisible, log repeats "No font face defined" → `gotchas.md` #5, and remember
  `@font-face src` is root-relative.
- Data binding shows nothing, one Error at load → `gotchas.md` #9, bind before load.
- Raw `{{Field}}` on screen, a Warning that the model "could not be bound" → the struct's
  fields are not Blueprint-exposed; the Warning lists them. `setup.md` §2, "Binding and input
  rules", rule 1.
- A list renders no rows, or a row is missing a member → a container inside an array
  element; the Warning names the array and the member. Same section, rule 2.
- A loop prints the field's NAME (`Text`, `Color`) instead of its value → the `data-for`
  alias equals `t` or a top-level field; the log has an Error naming the element. Rule 3.
- A button looks right and its press goes to the game → nothing marks it interactive; rule 5.
  The second press of the same button does nothing → its request field never went back to
  idle; rule 4.
- Text renders as boxes after switching language → `gotchas.md` #5; the shipped face is
  Latin-only and the log names the first missing character once.
- A language switch moved some strings and not others → `gotchas.md` #21; parse-time text
  translates once, at load.
- Works uncooked, breaks packaged → `gotchas.md` #16 and #19.
- A loading screen is empty while the level loads → `gotchas.md` #25; size the view before
  its document loads.
- Editor dies at startup with `exit 127` and no callstack → `gotchas.md` #20; it is a stale
  module binary in a source-built engine, not your UI.
