# Feedback cues and loading screens

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

Use a cue name to connect a button to game audio or controller vibration. Use the loading screen subsystem to show progress while Unreal streams assets, or prepare a Slate screen before blocking map travel.

Add `VaCuus` and `VaCuusRender` to your game module alongside `Core`, `CoreUObject` and `Engine`. Call the Unreal APIs on the game thread.

## Connect a view to feedback

Create a Blueprint subclass of `VaCuusFeedback`. In its **Cues** map, add the names your UI uses. For example, assign a quiet Sound Wave to `hover`, the same sound to `focus`, a short confirmation sound to `accept` and a Sound Cue plus a Force Feedback Effect to `reward`.

1. In the owning widget, use **Construct Object from Class** to create your feedback subclass. Keep the result in a variable.
2. After the VaCuus widget has a view, call **Bind to View** with **Get View** and the owning local player controller. Check the return value. A null controller enables audio only.
3. Set **Audio Enabled** and **Haptics Enabled** from player preferences. Call **Unbind** on teardown. Bind again if the widget rebuilds its view or the player controller changes.

For C++, include `VaCuusFeedback.h` and keep a `UPROPERTY(Transient) TObjectPtr<UVaCuusFeedback> Feedback;` on the owner. This example uses sound and effect assets already referenced by the game.

```cpp
Feedback = NewObject<UVaCuusFeedback>(this);
Feedback->Cues.Add(TEXT("hover")).Sound = HoverSound;
Feedback->Cues.Add(TEXT("focus")).Sound = HoverSound;
Feedback->Cues.Add(TEXT("accept")).Sound = AcceptSound;
FVaCuusFeedbackCue& Reward = Feedback->Cues.Add(TEXT("reward"));
Reward.Sound = RewardSound;
Reward.ForceFeedback = RewardEffect;
Reward.CooldownSeconds = 0.2f;
const bool bBound = Feedback->BindToView(View, OwningController);
```

A cue plays a non-spatial UI sound. Its volume ranges from 0 to 1. For a quick gamepad pulse without an effect asset, set `PulseStrength` to 0.3 and `PulseSeconds` to 0.06. A configured effect takes priority and can play while paused. Simple pulses are skipped during pause. Hardware, platform support and the controller's force feedback settings determine what the player feels.

### Request cues from a document

The direct call works in plain JavaScript and in Basecamp.

```js
vacuus.emit('cue', {name: 'reward'});
```

The payload accepts exactly one string field named `name`. The game looks up that name with Unreal's case-insensitive `FName` rules. Unknown names are ignored. The default 50 ms cooldown applies independently to each name on that binding. Set it to zero to allow every request. The return value from `emit` reports queue admission. Use `Feedback->OnCue` in C++ to observe accepted requests, including muted ones. Game code can call `PlayCue` directly.

In a bundled UI, install the event listeners once after the document exists. They cover buttons added later too. The returned function removes the listeners.

```tsx
import { installFeedback } from '@vacuus/preact/game';

const removeFeedback = installFeedback();

function Actions() {
    return <div data-cue-back="cancel">
        <button>Continue</button>
        <button data-cue-accept="reward" data-cue-hover="">Claim</button>
        <input type="checkbox" data-cue-change="toggle" />
    </div>;
}
```

| Document event | Override | Default on a button or an element with `role="button"` |
| --- | --- | --- |
| Mouse enters | `data-cue-hover` | `hover` |
| Focus arrives | `data-cue-focus` | `focus` |
| Click, including keyboard or gamepad activation | `data-cue-accept` | `accept` |
| Value changes | `data-cue-change` | Silent |
| VaCuus back event | `data-cue-back` | Silent |

An empty override silences that event. Disabled controls and their descendants stay silent. A pointer click may also move focus. Set `data-cue-focus=""` to silence that cue on a particular button. Install the helper once per subtree and call `removeFeedback()` if you unmount the owning screen. For an action the game can reject, play `reward` from game code only after success.

## Show real streaming progress

Get the **VaCuus Loading Screen** game instance subsystem after the game viewport exists. Each game instance can have one async overlay. It covers the viewport and leaves input routing to the game. Disable interactions separately when the current menu must stay locked.

In C++, pass the handle from your own request. Keep the request alive as long as you need the assets.

```cpp
#include "Engine/AssetManager.h"
#include "Engine/GameInstance.h"
#include "Engine/StreamableManager.h"
#include "VaCuusLoadingScreen.h"

// Inside a game method with GameInstance and a list of soft asset paths.
auto* Screen = GameInstance->GetSubsystem<UVaCuusLoadingScreen>();
FVaCuusLoadingOptions Options;
Options.Label = NSLOCTEXT("MyGame", "LoadingCamp", "Loading basecamp");
Options.FadeInSeconds = 0.15f;
Options.MinimumSeconds = 0.45f;
Options.FadeOutSeconds = 0.25f;
auto Request = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
const bool bShown = Screen && Screen->ShowForHandle(Request, Options);
```

The screen samples Unreal's progress on the game thread. An explicitly stalled handle starts at zero. Completion takes the bar to 100% and starts the exit after the minimum duration and entrance transition. A single asset can jump directly to 100%. Unreal counts failed assets as completed, so check the results in your load callback. The subsystem leaves that callback intact. Cancellation removes the overlay on the next tick. **Hide Loading Screen** removes it immediately and leaves the request running.

For a Blueprint async operation or several custom stages, use **Show Loading Screen**, then **Set Loading Progress** with a fraction from 0 to 1. Call **Finish Loading** on completion. Setting progress to 1 alone leaves the overlay visible. Calls to set or finish manual progress are ignored while following a handle. A second start returns false while an overlay is active. Set both fade durations to zero for reduced motion.

### Supply your own loading document

Leave **Document Path** empty for the built-in panel. Set it to a staged DevUI path such as `Loading/camp.rml` to use your own design. VaCuus binds the `loading` model before loading the document. Bind `Opacity` to the outer element to participate in the fade.

```html
<rml>
<head><style>
body { display: block; width: 100%; height: 100%; font-family: LatoLatin; color: white; }
div { display: block; }
.screen { width: 100%; height: 100%; background-color: #091422; }
.bar { height: 6dp; background-color: #74edd2; }
</style></head>
<body data-model="loading">
    <div class="screen" data-style-opacity="Opacity">
        <div>{{Label}} {{Percent}}%</div>
        <div class="bar" data-style-width="Percent + '%'"/>
    </div>
</body>
</rml>
```

The model also exposes `Progress` as a fraction and `bFinished` as a boolean. **Get Loading View** and **Get Loading State** expose the current view and values. The subsystem releases the view at the end of the fade. A failed custom document load falls back to the built-in panel.

## Cover blocking map travel

Before **Open Level**, call **Prepare Map Loading Screen** with a localized label. Use this once for each blocking trip in a standalone or packaged game. The call offers a Slate label and animated indicator to Unreal's MoviePlayer. Unreal takes over display and dismissal when loading starts and ends. This path uses no game-thread polling during the stall and shows indeterminate activity. It cannot provide a reliable map percentage.

The call returns false when MoviePlayer is unavailable, including in PIE, or another screen is already prepared or playing. A true return means the screen was prepared. Use a standalone game to check playback. The async overlay needs regular game ticks, so finish or hide it before switching to blocking travel.
