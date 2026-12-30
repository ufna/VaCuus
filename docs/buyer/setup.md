# Setup — install, first document, and shipping the bundle

Three stops: get the plugin running (minutes), author against the loose-file dev
loop, then wire the one asset that ships your UI. The shipping section is the part
that is NOT like other plugins — read the mount predicate table and the
cook-inclusion rule before your first packaged build.

Already installed? Try the [two-file Blueprint example](#send-text-between-javascript-and-blueprints),
[create a TSX screen](project-tools.md#create-a-tsx-screen-in-your-game) or
[find a guide by task](ai-guide.md#implementation-and-verification).

## 0. What is in the box — read this before you install

The [MIT license](https://github.com/ufna/VaCuus/blob/master/LICENSE.md) covers the GitHub release, including commercial games. Keep the copyright and permission notice in your distribution and include the applicable [third-party notices](https://github.com/ufna/VaCuus/blob/master/THIRD-PARTY-NOTICES.md). Fab downloads follow the store terms.

**From [Fab](https://fab.com/s/6571fd1716eb) via the Epic Games Launcher.** Epic builds the binaries
for a code plugin itself, and the launcher installs the result **into the engine, not into
your project**. Nothing compiles on your machine, so a **Blueprint-only project works**:
enable the plugin (step 2 below) and that is the whole install. The full source is in the
package regardless — Fab's rule for UE-facing code is that sellers upload source, and what
we upload carries no `Binaries/` directory at all; the binaries a Fab install lands with
are Epic's build of that source for your engine version.

**From source** — a release archive from
[GitHub Releases](https://github.com/ufna/VaCuus/releases) dropped in by hand, or this
repository. This route goes into `<Project>/Plugins/VaCuus` and **does** compile on your
machine, so it needs a C++ project:

> Download the ZIP for your engine, such as `VaCuus-2.6.0-UE5.9.zip`.
> Each archive contains one `VaCuus/` directory. Check it against
> `SHA256SUMS.txt` on the same release page.

The [desktop preview](preview.md) and [CommonUI companion](common-ui.md)
are separate downloads. Both are optional. The engine ZIP already contains the
[Radio Log and Northbound samples](game-components.md).

> A Blueprint-only project has no build target and no toolchain, so nothing compiles the
> four runtime modules and the plugin cannot load. Converting is a two-minute job and
> permanent: in the editor, **Tools → New C++ Class → None → Create Class**. That adds
> `Source/` and a target, and from then on the project builds plugins like any other C++
> project.

You also need the platform toolchain the engine already requires to compile anything:
Visual Studio 2022 with the C++ workload on Win64, Xcode on macOS, the bundled clang
toolchain on Linux. First launch after dropping the plugin in takes a few minutes — that
is the plugin compiling, once.

Two more properties of the shipped copy, both of which differ from the repository and
neither of which the engine tells you about:

- **It is not enabled by default.** `RunUAT BuildPlugin` rewrites the descriptor it
  packages: `bEnabledByDefault` is cleared and `bInstalled` is set to true
  (`BuildPluginCommand.Automation.cs:434-445`). So step 2 below is not optional
  housekeeping — without it the plugin sits in your `Plugins/` folder doing nothing.
- **It is stamped with an engine version.** The [2.6.0 release](https://github.com/ufna/VaCuus/releases/tag/v2.6.0)
  ships separate source ZIPs for UE 5.6, 5.7, 5.8 and 5.9. Each uses the same plugin
  source with a matching `EngineVersion` in the descriptor. The release notes and
  `PACKAGE-MANIFEST.txt` describe how each archive was produced.
  UE 5.9 includes the [Material Lab](material-lab.md) graphs. For UE 5.6–5.8,
  [generate the seven samples](material-lab.md#generate-the-samples) with the
  included Python script if you want to run the Lab. Your own materials work without this step.

  A project created on an older engine may need its
  `Target.cs` brought to the engine's current defaults
  (`DefaultBuildSettings = BuildSettingsVersion.V6;
  IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_7;`) — that is a project-side
  setting, not a plugin one. Take the package stamped with your engine: the stamp is
  per-package, not per-plugin, so a 5.6 download on 5.8 warns even though the source
  compiles on both.

  One thing that does NOT travel between engines, if you ever move content between
  projects: `.uasset` files are forward-compatible only. Anything saved by a 5.8 editor is
  refused outright by 5.6 — silently, with no version line in the log; the asset simply
  never appears. The plugin's own content is authored on the oldest supported engine for
  exactly this reason.

## 1. Install and enable

1. Install: a Fab install already put the plugin into the engine — there is nothing to
   copy. A source install goes into `<Project>/Plugins/VaCuus`.
2. Enable it — Editor → Plugins is simplest. By hand, the `.uproject` entry needs the two
   fields the editor would write, or every editor start shows "Project file is out of date"
   (the editor compares both against the plugin descriptor,
   `GameProjectUtils.cpp:946-976`):

   ```json
   "Plugins": [
     {
       "Name": "VaCuus",
       "Enabled": true,
       "MarketplaceURL": "https://fab.com/s/6571fd1716eb",
       "SupportedTargetPlatforms": ["Win64", "Mac", "Linux", "Android", "IOS", "Wasm"]
     }
   ]
   ```

   Copy both values from `VaCuus.uplugin` rather than from this page — they follow the
   release. Clicking the toast's **Update** once writes the same thing. Runtime modules: `VaCuus`,
   `VaCuusRender`, `VaCuusJs`, `VaCuusRml`; `VaCuusEditor` is editor-only (live reload,
   bundle factory).
3. Verify: the console knows `vacuus.M2Demo`. Run it — an interactive demo document
   appears. `Automation RunTests VaCuus` runs the full shipped suite (test source
   ships on purpose, with its fixtures).

### Platforms and what refusal looks like

The current source version of `VaCuus.uplugin` declares `"SupportedTargetPlatforms": ["Win64", "Mac", "Linux",
"Android", "IOS", "Wasm"]`.

**Android and iOS are supported.** Android: the arm64 Vulkan (ES3_1) pipeline compiles,
cooks, packages, boots and renders (first proven 2026-08-11; the NDK r27c header fix it
took is recorded as vendored patch #6 in `Source/ThirdParty/RmlUi/VENDORED_TAG.txt`).
iOS: zero plugin source changes to build, a full cook passes (every VaCuus global
shader cross-compiles to Metal ES3_1), and the signed build runs on hardware — verified
2026-08-12 on an iPhone 11 Pro (iOS 26.0.1, UE 5.8.1): the 1,732-node reference HUD
rendered over the live scene, driven by its JavaScript (quickjs-ng needs no JIT and no
entitlement), with the device log confirming the UI thread is off the game thread on
the phone too. Building, signing and packaging for either platform is standard Unreal —
nothing plugin-specific to set up.

Mobile input is wired end to end, verified by hand on the iPhone: a tap clicks (once —
Slate's touch-to-mouse fallback is answered, not duplicated), a finger drag scrolls
with RmlUi's own inertia and cancels the click as a scroll should, and focusing a text
field summons the platform's on-screen keyboard, with typed text landing in the
document and a tap outside dismissing it. World panels take taps too. The finer edges
still recorded in the tracker rather than hidden: the click-vs-scroll threshold is not
yet DPI-scaled on very dense screens, and an iPad with a hardware keyboard types
without IME composition.

HUD buttons support independent fingers, including simultaneous `drag: clone` copies.
A connected mouse has its own gesture state, so a mouse click does not consume a held
finger's click or drag. Touch events carry `event.params.touch_id`, including the first
finger; physical mouse events omit it. Set the UMG widget's `bTakesKeyboardFocus` to
`false` before it is built for a HUD that should keep keyboard focus in the game.

Unreal's own refusal for an unsupported platform is quiet, so here is what you will
actually see:

- **A game target for an unsupported platform silently drops the plugin.** UBT emits
  `Ignoring plugin 'VaCuus' … due to unsupported target platform` at `-VeryVerbose`
  only — a normal build prints nothing, exits 0, and produces a binary with no VaCuus
  modules. The `.uplugin` is not staged, `/VaCuus/` content is not cooked, and your UI
  is simply absent at runtime with no error. **If a build for a platform outside the
  declared list comes back with no UI
  and no message, this is why.**
- **Step 2 above protects you from that.** Listing the plugin in your `.uproject`
  turns the silence into a hard build failure that names the plugin:
  `VaCuus.uplugin is referenced via <YourProject>.uproject with a mismatched
  'SupportedTargetPlatforms' field`. Read that as "VaCuus does not support the
  platform you are targeting" — the engine's suggested fix (relaunch the editor to
  update references) is aimed at a different problem and will not help here.
- **If one of your C++ modules depends on a VaCuus module**, UBT compiles part of the
  plugin even after dropping it — you would get whatever your dependency chain reaches
  and nothing else, with no renderer and no staged descriptor. The plugin fails that
  build itself instead, with the platform named, from `VaCuusRml.Build.cs`.
- **Authoring is unaffected.** `bIncludePluginsForTargetPlatforms` defaults to editor
  targets, so the editor loads the plugin normally on Win64/Mac/Linux and only *game*
  targets for other platforms refuse.

### WebGPU on UE 5.9

[Play Northbound Expedition in your browser](https://vacuus.ufna.dev/play/).
Open **Crew** and drag the scouts or use the arrows to rotate the 3D preview.
The game runs locally on your GPU. Use a desktop or mobile browser with WebGPU enabled. On a phone, turn the crew by swiping and tap **Boost** on the crossing.

Use a C++ game with the UE 5.9 archive from VaCuus 2.4.0 or later. If your project lists VaCuus explicitly, refresh its platform
list as shown above. Engines without the Wasm platform can warn about an
unknown target when reading the source descriptor.

To try [Northbound Expedition](expedition.md) in a browser, start with a
blank test project. Set the following in the project's
`Platforms/Wasm/Config/WasmEngine.ini`. The command opens the sample on load.

```ini
[/Script/EngineSettings.GameMapsSettings]
GameDefaultMap=/Engine/Maps/Entry

[/Script/WasmTargetPlatform.WasmTargetSettings]
PageTitle=VaCuus / Northbound Expedition
PageArgs=-TaskGraphUseDynamicThreadCreation=1 -oversubscriptionratio=1.25 -NoLogThread -ExecCmds="vacuus.Feature expedition"
```

On Linux, set `WASM_EMSDK_ROOT` to the activated SDK directory (tested with
Emscripten 6.0.10), `PROJECT` to the absolute path of your `.uproject` and
`OUT` to an empty output directory. From the engine root run

```sh
Engine/Build/BatchFiles/RunUAT.sh BuildCookRun -project="$PROJECT" -platform=Wasm \
  -clientconfig=Development -build -cook -map=/Engine/Maps/Entry -stage -pak \
  -iostore -package -archive -archivedirectory="$OUT" -unattended -utf8output \
  -AdditionalCookerOptions="-Package=/Engine/EngineDebugMaterials/VertexColorViewMode_ColorOnly+/Engine/EngineSounds/1kSineTonePing"
```

Expedition loads its vertex color material and sound by path. Keep both in
the cook. Without the material the demo falls back to three still images.

Run the generated `play-*.sh` or `Play_*.bat` with Python available. The
local server supplies the cross-origin isolation headers required for threads.
Use a browser with WebGPU enabled. Click **Enter camp**, select a destination
on the map, return to **Crew** and launch. Press Space to boost.

To repeat the browser check, install Python Playwright, set `PROBE_CHROME` to
the browser executable and run `python3 Tools/wasm_check.py "$UE_ROOT" "$OUT"`
from the plugin source. Set `UE_ROOT` to the directory containing `Engine/`.
On Linux the tested Chromium setup used `PROBE_CHROME_FEATURES=Vulkan` and
`PROBE_CHROME_ARGS=--use-angle=vulkan`. Inspect the captures for both Forward
and Deferred under `$OUT/checks`.

Keep this Development build local. The public demo uses a separate Shipping
target. The public build includes BC and ASTC textures and adapts to portrait and landscape. The Development command above cooks BC only. See the [publishing guide](../../Tools/Expedition/Web.md) to add ASTC. Verify the browser and GPU on your target devices. Wasm provides no Unreal IME composition interface in this build.

### Northbound demo commands

Run one command at a time in a game viewport. Repeat it to close the demo.
Use 1920 × 1080 for the full comparison layouts. For a clear view of the
mountains in the alpine variants, use an empty level such as `/Engine/Maps/Entry`.
Omit `alpine` to see the current level behind those panels.

| Command | What to try |
| --- | --- |
| `vacuus.RefHud` | Watch two teams of 24, animated cooldowns and moving radar blips. Check the [timings](perf-guide.md#northbound-hud). |
| `vacuus.M2Demo` | Tab between squads, type a callsign and scroll the kit. The inspection area passes clicks to the game. |
| `vacuus.M5World alpine` | Click **Use round** on the angled world panel. The game updates the displayed count. |
| `vacuus.M5Glass alpine` | Compare blurred lenses with the clear control as the camera moves. |
| `vacuus.M5Deco` | Compare the six gear tiles. Toggle off and run `vacuus.M5Deco plain` for the flat version. |
| `vacuus.M5MatSpike` | Compare material blending, animated power and nine-slice corners at different sizes. |
| `vacuus.VectorDemo` | Inspect the achievement crest, inline SVG, SVG decorator and Lottie animation. |

## 2. First document

During development, the game searches loose files in this
[order](../../Source/VaCuus/Public/VaCuusContentPaths.h).

1. `<VaCuus>/Content/DevUI` contains the plugin's examples and shared styles.
2. Each other enabled plugin with a `Content/DevUI` directory comes next, sorted by plugin name.
3. Put your documents in `<Project>/Content/DevUI`. Pick unique names because plugin files take precedence.

Start with [the text example below](#send-text-between-javascript-and-blueprints) or create
`Content/DevUI/MyHud/myhud.rml` and `myhud.rcss`. Link `/M5Hud/vacuus-base.rcss`
before your own styles. A CLI-generated app already links a local copy.

Both host classes work from Blueprint and C++.

- **`UVaCuusWidget`** — "VaCuus View" in the palette, `VaCuusUMGWidget.h`. Screen space.
  For a static screen set **Document** to `MyHud/myhud.rml` and leave **Auto Load Document** on.
  For bound data, turn auto-load off before the widget is built.
- **`UVaCuusWorldComponent`** — "VaCuus World Panel", `VaCuusWorldComponent.h`. A `DrawSize`
  pixel panel on a quad in the world with the same `Document` and `bAutoLoadDocument` properties.
  See [world panels after tonemapping](world-tonemap.md) for depth-tested UI that bypasses scene exposure.

Either way you get a `UVaCuusView*` from `GetView()`, and that is what you feed and drive:
`LoadDocument`, `Close`, the data-model bindings, the input and status surface. **Bind data
models BEFORE LoadDocument** (gotchas.md #9).

### Send text between JavaScript and Blueprints

Type `Hello`, click **Send** and show `Received Hello` in the same widget. This uses a
regular UMG **VaCuus View**. JavaScript sends a request and the game owns the reply.

Save these two files together under your game's `Content/DevUI/MyHud/`.
In `echo.rml`, the leading slash finds the plugin's base sheet at the DevUI root.
The script path is relative to the document.

```html
<rml>
<head>
    <title>Text echo</title>
    <link type="text/rcss" href="/M5Hud/vacuus-base.rcss"/>
    <style>
        body { background-color: #111827; }
        input, div { display: block; width: 240dp; padding: 8dp; margin: 8dp; }
        input { tab-index: auto; background-color: #273449; }
        #send { background-color: #155e75; text-align: center; }
    </style>
    <script src="echo.js"></script>
</head>
<body data-model="ui">
    <input id="msg" type="text" aria-label="Message"/>
    <div id="send" vacuus-interactive>Send</div>
    <div id="reply">{{Reply}}</div>
</body>
</rml>
```

In `echo.js`, read the input's current `value` attribute. The `vacuus-interactive`
marker lets the div take presses from the game when the listener is attached in JS.

```js
const input = document.getElementById('msg');
document.getElementById('send').addEventListener('click', () => {
    vacuus.emit('send', { text: input.getAttribute('value') || '' });
});
```

**Wire the Widget Blueprint once per view.**

1. Create a Blueprint Structure `ST_Echo` with a **String** field `Reply`. Add a variable
   `State` of that type to your Widget Blueprint. Add a **VaCuus View** to the layout,
   enable **Is Variable**, disable **Auto Load Document** and leave **Takes Keyboard Focus** on.
2. In **Event Construct**, call **Get View** on the widget. Use that returned view
   as the target for the following nodes. Call **Create Model From Struct** with
   Model Name `ui` and Struct `State`. On success, call **Update Whole Model** with
   those same inputs to set the initial text.
3. **Bind Event to On Js Event** (`OnJsEvent`) on the view, then call **Load Document**
   with **Vfs Path** set to `MyHud/echo.rml`. The model must exist when the document loads.
4. In the bound event, check that **Name** is `send`. Run **For Each Loop** on
   **Payload**. Split the entry into **Key** and **Value**. For key `text`, split
   **Value**, check **Kind** is `String` and read its **String** pin.
5. Append that string to `Received ` and set `State.Reply`. Call **Update Whole Model**
   with `ui` and the changed `State`. The binding `{{Reply}}` refreshes on the next UI update.

Add the widget to the viewport and set **Input Mode Game And UI** on the local
player controller. Enable **Show Mouse Cursor** for mouse input.
In Play In Editor, type `Hello` and click **Send** twice. A breakpoint in the
event should fire twice. Change the text and send again to verify that the reply changes.
[Preview](preview.md#scope-of-a-capture) can check the field, click and emitted name
with `--debug`. Only the running game can confirm delivery to Blueprint.

`vacuus.emit` carries a flat object of strings, numbers and booleans. See the
[JS API](../../Web/packages/cli/types/vacuus.d.ts) for the full contract.
**On Model Write** (`OnModelWrite`) handles writes from bindings such as
`data-event-click`. See rule 4 below for repeated writes.

### Call a JavaScript function from Blueprint

> **New in 2.5.1.** The four **Make JS** nodes construct arguments in Blueprint. In 2.5.0, **Call Js** can receive existing values, but Blueprint cannot construct new typed arguments. For text on screen, use the [model example above](#send-text-between-javascript-and-blueprints) in either version.

For a one-time action, append this function to `echo.js`. It logs the arguments so you can check their order and types in Unreal.

```js
vacuus.receive = (...args) => console.log('BP arguments', JSON.stringify(args));
```

1. On the view returned by **Get View**, add **Call Js** (`CallJs`) after **Load Document**. Set **Function Path** to `vacuus.receive` without parentheses.
2. Drag from **Args** and choose **Make Array**. Add pins until the array has four elements.
3. Connect the following pure nodes in order. Each node sets the value and its type together.

| Array index | Blueprint node | Value |
| --- | --- | --- |
| 0 | **Make JS String** | `O'Brien` |
| 1 | **Make JS Number** | `42.5` |
| 2 | **Make JS Bool** | Checked |
| 3 | **Make JS Null** | No input |

In **Output Log**, filter by `LogVaCuusJS` and look for `BP arguments ["O'Brien",42.5,true,null]`. For a function that takes one string, keep just the first element. **Call Js** passes each argument as data and returns immediately. To send a result back, use `vacuus.emit` and **On Js Event**.

**Execute Script** (`ExecuteScript`) evaluates source code. Keep user input in [`CallJs` arguments](gotchas.md#data-binding-and-js). For JS traces and Blueprint breakpoints, see [Development and debugging](development-and-debugging.md).

### Set the first values before loading

Use the same spelling, for example `ui`, on both **Model Name** pins. **Create Model From Struct** takes a String (`FString`) so the name keeps its exact case for RmlUi’s `data-model` match, even in a packaged game. **Update Whole Model** takes a Name (`FName`) because it looks up the existing model in Unreal’s case-insensitive map.

In VaCuus 2.4.1 and later, bind the model, call `UpdateModel`, then call
`LoadDocument` or `LoadDocumentFromMemory` in the same game tick. A full
`ReloadDocument` works the same way. Each load publishes pending fields before
queuing the request, so the first evaluation can already read an array you just populated.
Ordinary updates still publish on the next UI pulse.

Each model supplies its latest published values when the UI thread handles the load.
Two queued documents can therefore see the same newer values. See
[queued loads and array bindings](gotchas.md#data-binding-and-js) if each screen needs different data.

### Binding and input rules — read these before your first model

Every rule below once cost a real integration an hour or more, because breaking it renders
something plausible rather than failing. Each now logs, but knowing the rule is cheaper.

1. **A model field binds only if it is exposed** — `BlueprintReadOnly`/`BlueprintReadWrite`,
   or `VisibleAnywhere`/`EditAnywhere` (`CPF_BlueprintVisible | CPF_Edit`,
   `Source/VaCuus/Private/VaCuusModelLayout.cpp:747`). A plain `UPROPERTY()` is skipped
   quietly, because most structs have members a UI should not see; when **no** field
   survives, the model's Warning names every member it skipped. One knock-on: UE's Python
   binding strips the `b` from bool names, so a now-exposed `bCountdown` and `Countdown`
   collide there (PythonScriptPlugin `PyGenUtil.cpp:1957-1961`) — rename one.
2. **No container inside an array element.** In `TArray<FCard>`, a `TArray` (or `TMap`,
   `TSet`) member of `FCard` is not bound: change tracking is one bit per top-level array,
   so an inner list's edits would be invisible. The rest of the row binds, and one Warning
   names the array and the member. To show per-row lists, flatten them into one top-level
   array whose entries carry their row's index, and filter with `data-if` inside the row
   loop. An `FText` anywhere in a row still refuses the whole array — project it to
   `FString` on the game side.
3. **Reserved names, and aliases.** `t` is the live translation variable in every model
   (localization.md §3); a field named `t` is refused. A `data-for` alias is unreachable when
   it equals `t` **or any top-level field of the same model** — RmlUi resolves top-level
   variables first — and is logged as an Error naming the element and the document. Give
   aliases names no field has: `card`, `trait`, `row`.
4. **A click writes a request; the game decides.** `data-event-click="Pick = 2"` does not
   change the UI's copy of the model. The write is delivered to the game thread as
   `UVaCuusView::OnModelWrite` (model, path, value) and the control snaps back until the
   game pushes a new value (`Source/VaCuus/Public/VaCuusView.h:128-135`). **A write equal to
   the field's current value is swallowed** (the echo rule,
   `Source/VaCuus/Private/VaCuusWriteRouter.h:65-79`), so a request field must return to an
   idle value — 0, -1, "" — once the game has acted, or the second press of the same button
   never arrives. `Content/DevUI/m4_demo.rml` writes `Ammo = Ammo - 1` for this reason.
5. **What takes a press away from the game.** A press over an element goes to the UI, not
   the game, when the element is a `button`/`input`/`select`/`textarea`/`a`, has
   `tab-index: auto`, carries the `vacuus-interactive` attribute, or has a press handler in
   its markup — `data-event-click` (or `dblclick`, `mousedown`, `mouseup`, `mousescroll`,
   `drag*`) or an inline `onclick`-style handler. Hover handlers do not count, and
   `vacuus-passthrough` gives a whole subtree's presses back to the game. A div given a
   listener from script with `addEventListener` is invisible to all of this: mark it
   `vacuus-interactive`. A passive overlay — a comparison card over an FPS view — should
   carry none of these, or it eats the shot.
6. **`dp` follows the DPI curve; `px` does not.** A screen view is laid out in physical
   pixels, and `dp` is scaled by Slate's geometry scale — your project's DPI curve, as UMG
   uses — so dp-authored UI keeps its size from 1080p to 4K, while `px` stays one physical
   pixel. `vacuus.DpFollowsDpiScale 0` restores dp == px (the behaviour of 1.0.3 and
   earlier). World panels keep dp == px: their `DrawSize` is their pixel size.

### From C++

Add both runtime modules to your module's `.Build.cs` — **and `UMG`** —

```csharp
PublicDependencyModuleNames.AddRange(new string[] { "VaCuus", "VaCuusRender", "UMG" });
```

`UMG` is not optional and its omission does not show up as a missing header. `UVaCuusWidget`
derives from `UWidget`, so calling `TakeWidget()` below needs UMG on YOUR module's link line,
and UBT does not put it there for you: a public dependency propagates **include paths**
transitively, not libraries — the recursive link gather is gated on
`bIsModuleBinaryAStaticLibrary`, and in a modular editor build every module is its own shared
library (`UnrealBuildTool/Configuration/UEBuildModule.cs:950-958`). So the code compiles and
then dies at link: `ld.lld: error: undefined symbol: UWidget::TakeWidget()` with clang, an
`LNK2019: unresolved external symbol` naming `UWidget::TakeWidget` with MSVC. Naming UMG
yourself is the fix.

— then `#include "VaCuusUMGWidget.h"` (or `"VaCuusWorldComponent.h"`) and `"VaCuusView.h"`.
`UVaCuusWidget` is not UMG-only: `UWidget::TakeWidget()` builds the view and hands back a
plain `SWidget`, so it drops into a raw Slate tree or straight onto the viewport.

```cpp
UGameViewportClient* Viewport = GameInstance->GetGameViewportClient();

UVaCuusWidget* Hud = NewObject<UVaCuusWidget>(GameInstance);
Hud->bAutoLoadDocument = false;

// Create the view before binding data. Auto-load would queue the document too early.
TSharedRef<SWidget> SlateWidget = Hud->TakeWidget();
Viewport->AddViewportWidgetContent(SlateWidget, /*ZOrder=*/100);

if (UVaCuusView* View = Hud->GetView())
{
    // For a data-driven screen, bind the model, update its initial values
    // and subscribe to events here, before the first load.
    View->LoadDocument(TEXT("MyHud/myhud.rml"));
}

// Teardown, in this order: out of the tree first, then release.
// ReleaseSlateResources() is the call that drops mouse capture, hands Slate's
// navigation config back and retires the view.
Viewport->RemoveViewportWidgetContent(SlateWidget);
Hud->ReleaseSlateResources(/*bReleaseChildren=*/true);
```

**If this is the first UI your project has ever shown, that snippet is not yet enough:** the
game viewport holds the pointer capture by default, so the document comes up looking correct
and receives no input at all, silently. One `SetInputMode(FInputModeGameAndUI)` on the local
player controller fixes it — gotchas.md #23 has the mechanism and the code. A widget dropped
into an existing UMG tree inherits whatever input mode the game already set and needs
nothing.

Keep a reference to the `UVaCuusWidget` (a `UPROPERTY`, or `TStrongObjectPtr` if it lives
outside a widget tree) — nothing else roots it. For a static screen with auto-load, run
`vacuus.UMGDemo` (`Source/VaCuusRender/Private/VaCuusUMGWidget.cpp`,
namespace `VaCuusUMGDemo`).

### What is and is not a C++ entry point

| Route | Blueprint | C++ |
|---|---|---|
| `UVaCuusWidget` — screen | yes | **yes** |
| `UVaCuusWorldComponent` — world panel | yes | **yes** |
| `UVaCuusView` — load, bind, drive, status | yes | **yes** |
| `SVaCuusWidget` + `VaCuusSlateView.h` — hand-composed stack | no | **yes** — see below |
| `UVaCuusSubsystem::CreateView(host, size)` | no | **only with your own host** — see below |
| the render backend (recorder, replayer, Slate element, frame sinks) | no | no — internal |

`UVaCuusSubsystem::CreateView` is an **extension seam, not the way to show a document**.
Releases up to 0.1 advertised it as "the code route"; it never was one, because the argument
is an `IVaCuusDocumentHost` and the plugin's own host publishes into a render-backend frame
sink that is not part of the supported surface. Call it only when you are supplying your own
`IVaCuusDocumentHost` (`VaCuusDocumentHost.h`) — a headless, offscreen or test view. That is
supported and needs nothing linked: the interface is pure virtual. To put pixels on screen,
use one of the two host classes above.

### CommonUI screen stacks

For a menu that already uses `UCommonActivatableWidgetStack`, install the [optional CommonUI integration](common-ui.md). Push an RML screen, open a native dialog over it and let Back return to the same document. The companion controls focus and input while a screen is covered.

### Stacking views: when `UVaCuusWidget` is not enough

`UVaCuusWidget` composes exactly **one** view into **one** widget. That is the right shape for
almost everything, and the wrong shape for a UI that stacks views — a persistent chrome layer
over a swapped content layer, the ordinary shooter-lobby arrangement.

**Stacked `UVaCuusWidget`s do not compose, and the reason is Slate, not this plugin.** Slate
delivers a pointer event to the topmost hit-testable widget, and an `Unhandled` reply from it
goes to the **game** — never down to a covered sibling. So the lower view never hears a click
the upper one declined. The fix is one widget that owns the input and routes between the views
itself, which means subclassing:

```cpp
#include "SVaCuusWidget.h"      // subclass this
#include "VaCuusSlateView.h"    // build a view's render side by hand

TSharedRef<FVaCuusSlateElement> Element = VaCuusSlateView::MakeElement();
UVaCuusView* View = Subsystem->CreateView(VaCuusSlateView::MakeDocumentHost(Element), Size);
TSharedRef<SVaCuusWidget> Widget = SNew(SVaCuusWidget, View, Element);
Viewport->AddViewportWidgetContent(Widget, /*ZOrder=*/100);
```

`FVaCuusSlateElement` is an **opaque handle** — declared, never defined for you. Hold it, pass
it to the two calls above, drop it at teardown; there is nothing else to call on it. That is
deliberate: the type carries the glass distiller, the replay renderer and the engine-version
compatibility seam, and none of those are a promise this plugin is willing to freeze.

**Override the input virtuals and chain to `Super`.** Each handler in `SVaCuusWidget` queues
the event for the UI thread *and* answers Slate from the view's published snapshot; skipping
`Super` drops both halves. A router typically calls `Super::OnMouseButtonDown`, returns its
reply when it is `Handled`, and otherwise forwards the point to the lower view itself.

**Teardown order is the part that bites**, and it is the same rule `UVaCuusWidget` follows
internally: call `ReleaseOwnPointerCapture()` and `DetachView()` **before** the view is
destroyed, then drop the widget, then the element. Slate's captor is a weak widget path that
never notices the leaf died, so a widget dropped mid-drag trips an ensure inside
`FSlateApplication`.

Your module must list `VaCuusRender`, `VaCuus` and **`SlateCore`** itself — subclassing
`SVaCuusWidget` references `SWidget` symbols directly, and a dependency's dependency is not
on your link line (see the `UMG` note above; the mechanism is identical).

The shipped worked example is the lobby demo in the **VaCuusDemo project** (not in the
plugin): `Source/TP_ThirdPerson/VaCuus/VaCuusLobbyDemo.cpp`, a chrome view over a swapped
content view with one `SVaCuusLobbyRouterWidget` between them. It lives outside the plugin on
purpose — it compiles against this page and nothing else, which is what keeps the page honest.

Edit the `.rcss` while PIE runs: the watcher reloads the document in place. That
loop — plus `vacuus dev` from `Web/` if you author in TSX — is the whole dev story.

## 3. Shipping: the bundle

Cooked builds do not ship loose UI files (see the staging gate below). The shipping
path is `UVaCuusBundle`: one asset that packs your whole DevUI tree into a single
payload at cook time and serves it through the same VFS paths, so nothing about your
documents changes.

**What goes in.** Every file of a packed kind under your project's `Content/DevUI` and
under every other enabled plugin's `Content/DevUI`, minus `Tests/` folders. From
**VaCuus's own** `Content/DevUI`, only what your documents can depend on: its
stylesheets (`M5Hud/vacuus-base.rcss` among them) and its fonts (the default face, which a
Shipping build loads from the bundle and nowhere else). The plugin's demo documents,
scripts and images stay out — before this, a ten-file UI cooked into a 41-file bundle. The
cook log line counts what was left out (`… N plugin demo file(s) excluded`). A project that
does want the demos in its package — the plugin's own test hosts boot them in Shipping —
sets `bPackPluginDemos=True` under `[VaCuus]` (step 2 below). A project document that has
the same path as a plugin demo now ships, where it used to be shadowed by the demo.

**Memory-mapped or resident is the engine's call, not a platform law we wrote.** The
loader maps the payload where `FPlatformProperties::SupportsMemoryMappedFiles()` is
true and hands us one resident buffer where it is false. Of the platforms this plugin
supports, **Win64 answers true; Linux and macOS answer false**, because neither
declares the property and both inherit the generic `false`. The VFS reads a span
either way, so the branch changes footprint and nothing else — and it is not a
platform test: a platform that *can* map can still end up resident if the mapping is
refused. Do not infer one from the other. The mount log line names which branch it
actually took, and that line is the one to read:

```
LogVaCuus: Mounted bundle '<name>': 24 entries, 461881 bytes, resident buffer (...), hash <hex>
```

### Create a project bundle

1. In the Unreal Editor console, run this once with an unused asset name.

   ```text
   vacuus.Bundle.CreateAsset /Game/Bundles/MyUIBundle
   ```

   This creates `Content/Bundles/MyUIBundle.uasset` in your project. The editor saves
   a small marker. Unreal packs the current UI files into it during cooking, so
   after editing your UI just cook again. Keep the plugin's `DevUIBundle.uasset` in place.

   **Upgrading from 2.6.0 or earlier?** Always pass the full package path on those
   versions. The old default targeted the plugin's demo asset and could trigger a
   “partially loaded” error. The current command defaults to the project path above
   and leaves existing packages untouched. If you already have a bundle, skip this
   step and use its path below.

2. Merge the following settings into your project's `Config/DefaultGame.ini`.
   The console command takes a package path ending in the asset name. The config
   takes an object path, so the asset name appears twice.

   ```ini
   [/Script/UnrealEd.ProjectPackagingSettings]
   +DirectoriesToAlwaysCook=(Path="/Game/Bundles")

   [VaCuus]
   BundleAssetPath=/Game/Bundles/MyUIBundle.MyUIBundle
   ; bPackPluginDemos=True   ; only to ship VaCuus's own demo documents as well
   ```

   `DirectoriesToAlwaysCook` includes the bundle in the build. You can omit it
   if another cooked asset already hard-references the bundle. `BundleAssetPath`
   tells VaCuus which bundle to mount at startup. To check both settings, launch
   the packaged **Development** build and look for `LogVaCuus: Mounted bundle`
   and your asset path in the game log.

3. Optional but recommended, `Config/DefaultEditor.ini`:

   ```ini
   [CookSettings]
   +IncrementalClassAllowList=/Script/VaCuus.VaCuusBundle
   ```

   The erratum truth behind this line (found by running, not reading —
   `docs/research/m6-api-notes/bundle-cook-experiments.md`): incremental cooking is
   NOT default-on in stock 5.8 (`BaseEditor.ini:393` overrides the code default),
   and its skipping is class-allowlisted with project plugins outside the stock
   list. Without the opt-in the bundle simply REPACKS on every cook — safe, never
   stale, just never skipped. With it (and ZenStore on, the 5.8 default), a loose
   UI file edit recooks exactly the bundle package and an unchanged tree skips it —
   the tree-hash cook dependency was verified against edit, add AND delete. The one
   configuration that goes stale is in gotchas.md #19.

   **Measured on 5.8 only.** 5.6 has no `CookIncrementalDefaultIncremental` key in its
   `BaseEditor.ini` at all, so its incremental-cook behaviour is a different question and
   nobody here has run the experiment on it. The opt-in line above is harmless either way
   — without incremental cooking the bundle just repacks every cook.

**When the bundle mounts — the predicate table:**

| Build | Auto-mount? | What serves UI files |
|---|---|---|
| Editor / PIE | no | loose roots (live reload works); `vacuus.Bundle.Enable 1` packs the loose tree on demand for PIE parity — mounted content then SHADOWS edits, loudly (gotchas.md #18) |
| Uncooked `-game` | no | loose roots; `Bundle.Enable 1` refuses (no editor data to pack from) |
| Cooked Development | yes — the config-listed bundle at game-instance init | bundle first, loose staged files as fallback |
| Cooked Shipping | yes | bundle ONLY — no loose UI files exist in the build |

`vacuus.Bundle.Enable 0` (e.g. via `-dpcvars`) suppresses the cooked auto-mount for
loose-vs-bundle A/B runs. `vacuus.DumpBundle` prints any mounted bundle's index,
provenance and content hash.

**Your own DevUI files and the loose-file leg — one config line, and only for
non-Shipping packages.** The bundle packer walks every document root
(`VaCuusContentPaths::GetDocumentRoots()`), so everything under
`<Project>/Content/DevUI` is inside the bundle and Shipping needs nothing from you. The
loose copies are a different story: the plugin's staging globs are anchored at
`$(PluginDir)/Content/DevUI` (`Source/VaCuus/VaCuus.Build.cs`), which is the plugin's own
tree and not yours — nothing in the plugin can stage files from your project. So a
packaged **Development** build stages the plugin's demo documents and none of yours, and
`vacuus.Bundle.Enable 0` in that build finds an empty loose root. If you want that A/B leg,
add your directory yourself:

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysStageAsUFS=(Path="DevUI")
```

The path is relative to your project's `Content` directory
(`ProjectPackagingSettings.h:585-591`, resolved at
`CopyBuildToStagingDirectory.Automation.cs:837`), so `DevUI` means
`<Project>/Content/DevUI`.

**The staging gate that makes Shipping bundle-only:** the plugin's loose-file
staging rules gate on configuration — `Source/VaCuus/VaCuus.Build.cs:138-146` adds
the DevUI `RuntimeDependencies` globs only when
`Target.Configuration != Shipping`. Development packages stage both (so you can
still A/B); Shipping ships the bundle or nothing. **Verify it served:** every view's
teardown logs `N open(s) served by mounted bundles, M by loose roots` — in Shipping,
M must be 0, and the plugin's own packaged acceptance gates assert exactly that.

## 4. Verify it yourself — the headless recipe

`Automation RunTests VaCuus` was mentioned twice above without saying how to *run* it
without a person sitting at the editor. Here is the whole pipeline, and then the four
things about it that will each cost you an afternoon the first time.

**The suite** — no RHI needed, so it runs on a build agent, and it exits by itself with a
status (0 when every test passed, non-zero otherwise):

```bash
<Engine>/Binaries/<Platform>/UnrealEditor-Cmd <Project>.uproject \
  -unattended -nullrhi -nosplash -ExecCmds="Automation RunTests VaCuus; Quit"
```

The `;` there is not a slip — see 1 and 4 below.

**A visual run** — a real frame, offscreen, at a resolution you chose:

```bash
<Engine>/Binaries/<Platform>/UnrealEditor <Project>.uproject \
  -game -RenderOffscreen -ForceRes -resx=1920 -resy=1080 \
  -ExecCmds="vacuus.RefHud, vacuus.M1HUD.AutoShot 10,"
```

Screenshots land in `Saved/Screenshots/<Platform>/`.

**A click, by element id** — append to the same command list, e.g.
`-ExecCmds="<your command>, vacuus.Click ready-btn 1.0,"`. `vacuus.Click <element-id>
[delaySeconds] [viewId]` asks the UI thread where the element is after its next layout,
presses and releases at its centre through Slate's real routing, and logs who took it:
`…the press was taken by THE UI` or `…by THE GAME`. It aims at the element, not at
coordinates, so it survives `data-if` lines that move buttons and window resizes. A
missing id, or an element that is hidden or has no area, is an Error that says which.

**1. `-ExecCmds` splits on COMMAS, not semicolons.** `ParseExecCommands.cpp:27` is the
split, and single-quoted commas are the documented escape (`:11-14`). A recipe of ordinary
console commands written with `;` is not rejected — it is parsed as ONE command, which does
not exist, and no "not recognized" line appears anywhere. **The value also swallows every
argument after it**: `ParseExecCmdsFromCommandLine` passes `bShouldStopOnSeparator=false`
(`ParseExecCommands.cpp:63`), so anything to its right becomes part of the last command.
Put `-ExecCmds` last and **end a console-command list with a comma**, as the visual recipe
does.

**`Automation` is the exception, and the suite recipe relies on it.** The `Automation`
command splits ITS OWN argument on `;` (`AutomationCommandline.cpp:582`), so
`Automation RunTests VaCuus; Quit` is one `-ExecCmds` command whose two halves the
automation handler runs in order — and that `Quit` is the handler's own subcommand
(`:726`), not the console one. See 4.

**2. `-RenderOffscreen` alone does not give you the resolution you asked for.**
`-resx`/`-resy` are clamped to the monitor's usable size unless `-ForceRes` is present
(`GameEngine.cpp:413-419`), and offscreen there is no monitor to measure — you get a
small default and every pixel assertion you make is about the wrong frame.

**3. Read results from `Saved/Logs/<Project>.log`, not from stdout.** Other engine
processes (the trace server in particular) fork and interleave, and the tail of stdout is
routinely clobbered. The log file is not.

**4. Quit through `Automation`, not beside it.** A console `Quit` as its own `-ExecCmds`
entry (`"Automation RunTests VaCuus, Quit"`) is dispatched at frame 0, before the tests
have even started, and is deferred; after an automation session it typically never fires,
so the process sits idle until something kills it. `Automation`'s own `Quit` is queued
behind the run and exits when the run completes, setting the exit code from the results
(`AutomationCommandline.cpp:490-504`, which also prints `**** TEST COMPLETE. EXIT CODE: N
****`). Measured on the plugin's own suite, same test, same machine: `"…; Quit"` exited by
itself in 23 s with exit code 0; `"…, Quit"` finished the test in 5 s and then idled until
a watchdog killed it at 150 s. If you ever do have to kill a stuck editor, kill it **by PID**.
Do not `pkill -f` a pattern taken from the command line — that pattern also matches the
shell that launched it, and on a build agent it will match the job.

None of this is VaCuus-specific; it is how the engine behaves. It is here because the
plugin's own acceptance runs are driven exactly this way, and because a buyer who cannot
reproduce the pipeline cannot check any claim in `perf-guide.md` against their own machine.

## 5. What to read next

- [Development and debugging](development-and-debugging.md) covers live reload, style inspection and JS traces.
- [Materials, focus and measured layout](ui-recipes.md) — scalable material frames,
  script focus, wrapped label sizes and independent touch gestures, introduced in 1.4.
- `gotchas.md` — before your first authoring day; every entry is a recorded finding.
- `rcss-matrix.md` — the exact supported RCSS surface, generated from the vendored
  RmlUi this plugin ships.
- `perf-guide.md` — the budgets, the measured numbers, and the design idioms
  (read the passport's "The re-baseline" before planning a 1,700-node always-animated HUD).

SVG images and Lottie animations are described in [vector assets](vector-assets.md),
including relative resource paths, cooked bundles and CPU rasterization cost.
