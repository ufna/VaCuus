<!--
  THIS FILE IS MATERIALISED AS THE PACKAGE ROOT `AGENTS.md` by Tools/fab_package.sh.
  It does not ship at this path -- Config/FilterPlugin.ini excludes it -- because the
  repository root already has an AGENTS.md and that one is about DEVELOPING the plugin
  (beads, the two-tree build). A buyer's agent must never be handed those instructions.
  Keep this file short: it is a front door, and everything it points at is the real page.
-->
# VaCuus — instructions for AI coding agents

You are looking at **VaCuus**, a plugin that renders a game's user interface from HTML and
CSS documents, off the game thread. If you have been asked to build or change UI in this
project, read this page first and then
[`docs/buyer/ai-guide.md`](docs/buyer/ai-guide.md), which is the full version.

Keep the UI reproducible from source. With a source checkout, use the
[automated preview](docs/buyer/preview.md) to check PNGs, JSON fixtures, focus and
control names after edits. The [agent tools](docs/buyer/agent-tools.md) cover
warm previews, MCP and scenario replay. Use a matching CLI. Run engine tests
for engine-specific effects and input. For [native UI materials](docs/buyer/native-materials.md),
query `vacuus_materials` over MCP or read the Preview root's `materials.json`.
Use registered keys and declared parameter names. Verify the final shader in Unreal.

## The five things that will otherwise cost you the session

1. **The style language is RCSS, not CSS.** Do not write CSS you remember from the web —
   check [`docs/buyer/rcss-matrix.md`](docs/buyer/rcss-matrix.md), generated from the exact
   engine in this package, *before* writing a property. If it is not there, it does not
   exist. **Read the log** (`LogVaCuus`): a declaration RmlUi cannot parse produces a
   Warning naming the file and line, and that answers most "my style does nothing"
   questions outright. Use lowercase tween names, static `box-shadow` values
   and alpha gradients for `mask-image`. See [layers](docs/buyer/layers.md).
2. **Your documents go in `<Project>/Content/DevUI`,** not in this plugin's `Content/DevUI`.
   Paths resolve plugin-first, and a project file **cannot** shadow a same-named plugin
   file — if your screen shows someone else's content, rename it.
3. **Bind data models before calling `LoadDocument`,** or they bind to nothing and you get
   exactly one Error line at load.
4. **Everything crosses into the UI through `UVaCuusView`, from the game thread.** There is
   no supported path around that; code that tries will assert.
5. **Verify the rendered state.** Check the screenshot, geometry and diagnostics.
   Exercise controls by ID and report any states that remain unverified.

## Verify like this

```bash
# the plugin's own suite -- ships with the package, no RHI needed; exits by itself with a status
<Engine>/Binaries/<Platform>/UnrealEditor-Cmd <Project>.uproject \
  -unattended -nullrhi -nosplash -ExecCmds="Automation RunTests VaCuus; Quit"
```

`-ExecCmds` splits on **commas**, not semicolons, and swallows every argument to its
right — put it last and end a console-command list with a comma. The one exception is the
line above: `Automation` splits its OWN argument on `;`, and its own `Quit` exits once the
run completes.
[`docs/buyer/setup.md`](docs/buyer/setup.md) §4 has the rest of that pipeline.

## Where the answers are

| Question | Page |
| --- | --- |
| How do I install it, host a document, ship it? | [`docs/buyer/setup.md`](docs/buyer/setup.md) |
| How do I send text to Blueprint and display a reply? | [Two-file example and Blueprint nodes](docs/buyer/setup.md#send-text-between-javascript-and-blueprints) |
| How do I trace a style or a JS event? | [Development and debugging](docs/buyer/development-and-debugging.md) |
| Which JS methods and payloads exist? | [Host declarations](Web/packages/cli/types/vacuus.d.ts) |
| How do I create a TSX app, generate project types or diagnose a build? | [Project tools](docs/buyer/project-tools.md) |
| Is this style supported? | [`docs/buyer/rcss-matrix.md`](docs/buyer/rcss-matrix.md) |
| Why is this behaving strangely? | [`docs/buyer/gotchas.md`](docs/buyer/gotchas.md) — 27 numbered findings |
| What does it cost, and what is the budget? | [`docs/buyer/perf-guide.md`](docs/buyer/perf-guide.md) |
| How do I ship in more than one language? | [`docs/buyer/localization.md`](docs/buyer/localization.md) — and read it before the first non-Latin script |
| How do I generate and replay UI tests? | [Agent QA](docs/buyer/agent-qa.md) |
| How can I migrate a screen? | [Widget Blueprint and Figma imports](docs/buyer/import-ui.md) |
| How do I build a complete frontend? | [Expedition](docs/buyer/expedition.md) and [Unreal integration](docs/buyer/expedition-integration.md) |
| How do I check packaged assets? | [Staged files and manifests](docs/buyer/assets-and-tokens.md) |
| The full agent briefing | [`docs/buyer/ai-guide.md`](docs/buyer/ai-guide.md) |
