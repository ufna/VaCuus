# Capture gameplay data and record a scenario

> **Source branch after 2.0.0.** Use the [master checkout](https://github.com/ufna/VaCuus/tree/master) for this guide. Build Preview from the same revision if you use it.

These commands are in the development checkout after 2.0.0. Build [Preview](preview.md) and the plugin from the same commit.

Launch a local development game with [agent access](agent-tools.md#connect-an-mcp-client) and a test account. Pick one session name per process. For example, start at a fresh copy of the expedition map.

```sh
"$UE_EDITOR" "$UE_PROJECT" -game -VaCuusAgent=route -ExecCmds="vacuus.Feature ops"
```

Run the following commands at the plugin root. Set `UE_PROJECT` to the absolute path of that same `.uproject`.

## Save a fixture

```sh
V=Intermediate/Preview/vacuus
"$V" capture --project "$UE_PROJECT" --session route --out Saved/map
"$V" preview Saved/map --out Saved/map.png --watch
```

Pass `--view 3` if there are several views. Use `vacuus_views` to find the ID. A capture creates a **new folder** containing two files.

- `capture.json` identifies the top visible document, viewport size, DPI and view.
- `data.json` contains the values last applied to the UI thread's bound models. Booleans, numbers, strings, arrays and nested records retain their JS types. Models with no fields produce empty objects. A screen with local script state alone can have no bound models.

Keep editing your original source. Supply `--root path/to/Content/DevUI` when replaying a project document outside the plugin. The CLI uses the chosen root, `VACUUS_DEVUI` or `Content/DevUI` in the working directory. `--data`, `--size` and `--dpi` override captured values. You can stop the game and keep testing.

The snapshot starts the document with the captured data. It does not serialize a JS heap, scene textures, pending timers or the game logic that answers events. To reconstruct a screen reached by interacting with its controls, record those interactions starting at document load. Use synthetic data. Stored snapshots may include private model fields. Keep them out of source control until reviewed.

## Record a stack split

Start on the Atlas tab of a new `vacuus.Feature ops` session.

```sh
"$V" record start --project "$UE_PROJECT" --session route --out Saved/split
```

Open **Gear**, enable **Split in half**, then drag the cells from pocket 1 to pocket 2. You can perform these actions in the game or through MCP. Stop within a minute.

```sh
"$V" record stop --project "$UE_PROJECT" --session route --out Saved/split
"$V" preview Saved/split --out Saved/split.png --strict
```

The result adds `scenario.json` to the initial fixture. Waits use 60 Hz ticks. Check the `skipped` count. Review the JSON and append expected outcomes so the [replay](preview.md#replay-a-scenario) detects a changed result. For example, add this step to the array after the final wait.

```json
{"expect":{"id":"pockets-b","contains":"Cell × 4"}}
```

To verify the input sequence with Unreal, pass `--scenario Saved/split/scenario.json` to [verify-engine](agent-tools.md#replay-in-unreal). The engine comparison operates on the original project document. It does not inject arbitrary models or callbacks into the game.

## Recording scope

One document can record at a time. Give interactive controls stable IDs. Player clicks, drag drops, supported navigation keys and text input are recorded at the RmlUi event boundary. Pointer paths, analog axes and platform composition are outside the format. Agent actions keep the exact command, including focus and device changes. Queries and screenshots are excluded. Ending the document ends the recording. The same [scenario limits](preview.md#replay-a-scenario) apply, including 512 steps and 3,600 ticks. Unsupported gestures can require a hand-written test.

Recording skips password text. Add `data-record-ignore` to a subtree to suppress player events there. Use fake credentials even with these protections. This attribute does not filter exported models, explicit MCP requests or their diagnostic output.

## Use MCP directly

`vacuus_capture` returns the fixture as JSON. `vacuus_record_start` returns the initial fixture and starts recording. `vacuus_record_stop` returns `scenario` and `skipped`. Each accepts an optional numeric `view`. These tools keep output paths under the client's control. They use the existing development-only agent transport.
