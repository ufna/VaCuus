# Player bindings and rebinding

Use **Watch VaCuus Input Profile** for a controls screen or live key prompts. It copies the local player's registered Enhanced Input mappings to a VaCuus data model. Keyboard, gamepad and touch prompts can read the same model. Each view holds its own subscription.

For a one-time query about a running input action, use **Resolve Action Keys** with the owning player controller and the input action asset. It reads the player's active mappings, including actions that the player cannot edit. It works with Enhanced Input user settings disabled. A profile instead includes registered mappings from contexts that can currently be inactive, which is useful in an options menu.

## Set up the player's profile

1. Enable the engine's **Enhanced Input** plugin, which VaCuus now depends on. In Project Settings, open **Enhanced Input** and enable **Enable User Settings**.
2. In the action or its mapping, assign **Player Mappable Key Settings**. Give each editable action a stable mapping name such as `Climb`. A mapping context can override the action's name. Use the resulting mapping name in the UI.
3. Register each relevant input mapping context with this player's Enhanced Input user settings. For active contexts the **Notify User Settings** option on **Add Mapping Context** does this. A settings menu can also call **Register Input Mapping Context** directly, without activating gameplay controls.
4. After the local player and view exist, call **Watch VaCuus Input Profile** before **Load Document**. Pass the player's own controller, especially in split-screen. On a UMG VaCuus View, turn off **Auto Load Document** so the model can be bound first. With the [CommonUI companion](common-ui.md), use **Prepare VaCuus View**.

The default model name is `controls`. A null return means the view or local settings are unavailable, the profile is missing or the model name cannot be bound. An empty **Bindings** array usually means no registered context has a player-mappable action. The view owns the returned object and stops it on teardown. A successful second watch replaces the first. **Stop** detaches the watcher and leaves the last model values in place.

## C++ and Blueprint

Include `VaCuusInputProfile.h` and `VaCuusView.h`. Link the calling module to `VaCuus` and `InputCore`. Add `EnhancedInput` for direct use of its actions, settings or mapping contexts.

```cpp
UVaCuusInputProfile* OpenControls(UVaCuusView* View, APlayerController* Owner)
{
    UVaCuusInputProfile* Profile = UVaCuusInputProfile::WatchInputProfile(View, Owner);
    if (Profile)
    {
        View->LoadDocument(TEXT("Menus/controls.rml"));
    }
    return Profile;
}
```

In Blueprint, use **Snapshot** to populate a list, or **Find Binding** to address a row by mapping name, zero-based slot and hardware identifier. Pass the actual row to **Rebind Key** with the new `FKey`. **Reset Key** restores that slot's registered default. A keyboard slot and a gamepad slot for the same action can have different slot numbers even when the hardware identifier is empty. Read the actual slot from the selected row.

```cpp
FVaCuusInputBinding Row;
if (Profile && Profile->FindBinding(TEXT("Climb"), 0, NAME_None, Row))
{
    const FVaCuusRebindResult Result = Profile->RebindKey(Row, EKeys::J);
    if (Result.Status == EVaCuusRebindStatus::Conflict)
    {
        // Result.Detail identifies a conflicting mapping. Ask before allowing overlap.
    }
}
```

The check covers registered rows on this profile. It treats an empty hardware identifier as shared. Two specific hardware identifiers can reuse a key. Games with mutually exclusive contexts can explicitly allow a conflict. That option preserves the other binding as well. Action triggers, modifiers, keyboard chords and game-specific reserved keys remain the game's responsibility.

| Status | Meaning |
| --- | --- |
| `Applied`, `NoChange` | Enhanced Input accepted the new value, or the slot already had it. |
| `Unavailable` | The view, watcher or settings are no longer active. |
| `StaleBinding` | The profile, slot, hardware or previous key changed. Read the row again. |
| `InvalidRequest`, `InvalidKey` | Invalid event shape or invalid, non-bindable or wildcard key. |
| `IncompatibleKey` | The proposed key changes the device family, gesture type or axis dimensions of the slot. |
| `Conflict` | Another registered slot uses this key. `Detail` gives a conflicting mapping name. |
| `Rejected` | The engine rejected the update or the requested value did not stick. `Detail` includes failure tags when available. |

The watcher listens for setting changes, active profile changes and mapping context registration. **Refresh** also updates translated display text after a language change. Enhanced Input schedules gameplay mapping rebuilds on its own settings notifications. Query active action keys after **On Control Mappings Rebuilt** if you need the effective gameplay bindings. To persist a change, call **Async Save Settings** on the player's Enhanced Input user settings or use your game's save system. VaCuus does not write save files.

## Display and authorize changes

See the [game model components](game-components.md#game-models) for styling. The following JSX expects the player-mappable action `Climb`.

```tsx
import {h} from '@vacuus/preact';
import {InputPrompt, RebindButton} from '@vacuus/preact/game';

export function Controls() {
    return <div>
        <InputPrompt id="climb" label="Climb" action="Climb" />
        <RebindButton id="climb-j" label="Use J" action="Climb" device="keyboard" targetKey="J" />
        <RebindButton id="reset-climb" label="Restore default" action="Climb" device="keyboard" />
    </div>;
}
```

**RebindButton** sends a request. The game decides whether this document may change this player's bindings. Listen to the originating view's **On Js Event**, verify that the player's controls screen is active, check any game-specific action and key restrictions, then pass the event name and payload to **Rebind From Event** on that view's watcher. Show feedback from the result. The request itself cannot opt into conflicts.

```js
vacuus.emit('rebind', {
    action: 'Climb', key: 'J', slot: 0, hardware: '',
    profile: 'Exploration', previous: 'SpaceBar'
});
```

Use the actual profile, hardware, slot and previous key from the model. A delayed request carrying an old key or profile fails the stale-binding check. This API edits existing slots only.

## Model contract

`controls.ProfileId` identifies the active profile. Read `Bindings.size`, then use paths such as `Bindings[0].Key`. Rows are ordered by `Action`, `Slot` and `Hardware`. Each row includes the mapping name `Action`, `Key`, `DefaultKey`, `Device` (`keyboard`, `gamepad` or `touch`), `Slot`, `Hardware`, `ProfileId`, `DisplayName`, `Category` and the boolean `Customized`. Empty strings represent unspecified hardware and unbound keys.

```js
const model = vacuus.model('controls');
function readControls() {
    const count = model.get('Bindings.size') || 0;
    for (let i = 0; i < count; ++i) {
        const path = 'Bindings[' + i + '].';
        console.log(model.get(path + 'Action'), model.get(path + 'Key'));
    }
}
const stop = vacuus.onModelChange('controls', readControls);
readControls();
vacuus.onUnload = stop;
```

`onModelChange` works with any bound model, including [world markers](markers.md). The UI thread applies all pending models for the view before delivering one notification per changed model, ahead of the next animation frame callbacks. This includes changes already read during a document load. If the load fails, the previous document keeps its subscriptions and receives the update.

Read once after subscribing because registration itself sends no notification. The returned function can be called more than once, including inside the callback. Static Preview fixtures supply the initial values. Live changes come from the game.

## Verification

Run `VaCuus.Game.InputProfile` for a transient Enhanced Input context, slot edits, conflict and stale-request rejection, reset, profile switching and real RML binding. Run `VaCuus.Js.Events.ModelChange` for cross-model reads, per-view isolation and listener cleanup. To verify the game's own mappings, rebind an action in Play mode, close the menu, use its new gameplay key and reload the saved settings for that local player.
