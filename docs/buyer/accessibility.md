# Accessible HUDs

Label controls in RML or in the TSX that generates it. The same source drives
the [preview audit](preview.md) and the desktop runtime.

```html
<div>Audio settings</div>
<label for="sound">Sound effects</label>
<input id="sound" type="checkbox"/>
<button aria-label="Save changes"><span aria-hidden="true">✓</span></button>
<input type="password" aria-label="Lobby PIN"/>
```

## Enable the desktop bridge

Use a build with Unreal's `WITH_ACCESSIBILITY` support. Set the engine variable in
the project's `Config/DefaultEngine.ini` and restart the game.

```ini
[ConsoleVariables]
Accessibility.Enable=1
```

Use a screen-space VaCuus Slate or UMG widget. Its ancestors must allow accessible
children. Start a screen reader on a platform where Unreal provides a native
accessibility backend. The bridge follows Slate's active handler. On Windows this
is the engine's UI Automation path. On macOS it is the engine's accessibility
path. Linux automation can exercise the Slate interfaces without an OS screen
reader. There is no separate AT-SPI backend in this plugin.

## What the reader receives

| RML | Native representation |
| --- | --- |
| Visible text | Text in document order |
| `button`, `input type="submit"`, `role="button"` | Button with an activation action |
| `a`, `role="link"` | Hyperlink |
| Checkbox, radio or `role="switch"` | Checkable control with checked state |
| Text input or textarea | Edit field with its current value |
| Password input | Protected edit field with an empty accessible value |
| Range input or select | Slider or combo box with a readable value |
| Image with an accessible name | Image |

Use `aria-labelledby` with space-separated ids or `aria-label` for explicit names.
A matching `label for`, the control's text, image `alt`, `title` and `placeholder`
supply fallback names. Keep the label meaningful even when the value changes.
Use `aria-hidden="true"` for decorative subtrees. Hidden, fully clipped and
`vacuus-passthrough` subtrees are omitted. An open modal hides the documents behind it.

The UI thread publishes names, values, roles, state and clipped bounds through the
view snapshot only while requested. Slate exposes these entries as children that
draw nothing and never take pointer events. Activation queues a request for the
UI thread. The centre of the current control must still hit the same live element
or a descendant. Moving, obscuring or replacing a control can safely cancel a
delayed action. Keyboard editing continues through the host widget and its IME.

## Animated dialogue and input prompts

The [radio example](game-components.md#dialogue-and-input-prompts) publishes the complete line through `aria-label` while the animated fragment stays in an `aria-hidden` child. A player can skip the animation or choose instant text. Give each action a stable name independent of the icon displayed for the current device.

Run `VaCuus.Js.Preact.RadioLog` to check the full line in the Unreal accessibility snapshot, live controller prompts and the skip action. The standalone audit also checks native links, images with `role="img"` and disabled controls. The separate reader probe below exercises the announcement channel. Also check native desktop readers on the platforms you ship.

## Scope and verification

The bridge presents a flat reading order. Keep each interactive control separate.
Text uses its containing element's bounds. A field's native value interface is
read-only. There is no native range editing, ARIA live-region protocol or 3D
world-surface mapping. Keyboard navigation and spatial navigation follow the
document's existing focus rules.

Use the [preview command](preview.md) with `--a11y` to catch authoring issues.
Run Unreal automation `VaCuus.Input.Accessibility` to check a real view, Slate
roles, password redaction, checkbox actions and a reload with an action pending.
On each shipping platform, also verify the menu with its screen reader enabled.
Check the spoken order, names, focus changes and disabled states after opening
and closing a modal.

## Check actual Unreal ScreenReader announcements

The optional test host under `Tools/ReaderProbe` enables Unreal's experimental ScreenReader and TextToSpeech plugins for a separate development project. The shipping plugin has no dependency on either. Run this manually from a Linux source checkout with Unreal available.

```sh
UE_ROOT=/path/to/UE Tools/check_reader.sh
```

The test passes live Slate proxies to `FScreenReaderAnnouncementChannel::RequestSpeakWidget` and records the exact phrases at the speech synthesizer input. It checks the button label, hidden controls, a protected field and the transition from Unchecked to Checked. See `Saved/ReaderProbe.log`. No audio output or desktop reader is required. This covers Unreal's reader. Native NVDA, Narrator and VoiceOver use separate platform paths.
