# Expedition in Unreal

**Requires VaCuus 2.3.** See the [Expedition walkthrough](expedition.md) for the controls. Run `vacuus.Feature expedition` in PIE or a development game viewport. Run it again to close the expedition. The [document](../../Content/DevUI/Expedition/expedition.rml) and [host component](../../Source/VaCuusRender/Private/VaCuusExpedition.cpp) demonstrate three independent `VaCuusRender` components. Each works with Blueprint and C++ in a game without the demo.

| Try this in Expedition | What Unreal does |
| --- | --- |
| Enter camp, choose a leader, change clothing and drag the team | One capture renders an animated party, with separate gear for each member. |
| Switch between Sunrise, Twilight and Polar night | The sample changes the key and rim colors and the scouts' baked lighting. |
| Open Settings, adjust volume, apply and wait 15 seconds | The menu previews sound gain, applies the proposed video settings and rolls back on timeout. Confirm to keep them. |
| Save a trip and open Expedition saves after reopening the demo | Three local `USaveGame` slots store the party, inventory and route progress for local user 0. |
| Watch the aurora and falling snow on the main menu | A compatible Media Framework decoder plays the silent movie. A static background is available during startup and without a decoder. |

Standalone Preview turns all three character meshes over a static panorama and keeps progress in memory. Hosts without `meshTurntable` use the included stills. Use Unreal for persistent settings and saves, video decoding and animated scene captures. The sample uses fixed process-wide texture keys. For split screen or concurrent PIE sessions, use a unique key per surface.

## Settings with confirmation

Add **VaCuus Game Settings** to a resident actor. Call **Initialize Settings** once on the registered component. Leave **Settings** empty to use `GEngine->GetGameUserSettings()`. **Read Saved Preferences** restores volume, reduced motion, high contrast and haptics from `[VaCuus.GameSettings]` in the game's user settings file.

1. Copy **Read Settings** to your menu draft. Use **Set Members in VaCuus Game Options** to change individual fields. This preserves the user's resolution and custom scalability groups.
2. **Preview Settings** auditions volume and exposes the draft through **Read Settings**. Bind **On Settings Changed** to refresh accessibility styles, motion and haptics. Video settings stay unchanged during preview.
3. **Apply Settings** temporarily updates `UGameUserSettings` and starts a real-time confirmation timer. Check the return value. The default is 15 seconds, with a range of 0.1 to 120 seconds. **Get Confirmation Time Remaining** works in a pause menu.
4. **Confirm Settings** confirms a changed video mode and persists the selection. Pass false for a session-only confirmation. **Revert Settings** cancels a preview or a pending change. The timer also reverts an expired change. Unregistering the component restores any open transaction.
5. Call **Revert Settings** on Back or when closing the menu before confirmation. Keep the actor alive after confirmation for the sound override to remain active. Only one component can edit global game settings at once.

Volume is a linear gain from 0 to 1. **Volume Class** targets a sound class and its children. The default is the project's default sound class. The component pushes a private sound mix and removes it on unregister. Projects with separate audio buses can target their own parent class. Haptics and visual preferences are game-facing flags. Expedition forwards these to its feedback component, animation controls and UI.

Frame-rate limit 0 requests the platform default. Quality presets run from 0 to 4, with −1 preserving mixed per-group values. Resolution changes require a variable-resolution platform and a known starting size. Platform restrictions, console variables, editor and system policies can override requested display settings. Verify display-mode changes in a standalone game.

```cpp
#include "VaCuusGameSettings.h"

bool TryVideoOptions(UVaCuusGameSettings* Menu)
{
    auto Options = Menu->ReadSettings();
    Options.bVerticalSync = true;
    Options.FrameRateLimit = 60;
    Options.Volume = .65f;
    return Menu->ApplySettings(Options, 15.f);
}
```

The example assumes an initialized component. Call `Menu->ConfirmSettings()` or `Menu->RevertSettings()` from the confirmation buttons. The [implementation](../../Source/VaCuusRender/Private/VaCuusGameSettings.cpp) separates resolution and renderer application because Unreal's combined `ApplySettings` also saves.

## Media Player and Media Texture

Add **VaCuus Media Surface** to an actor. Bind **On Media State Changed** before opening a source. Give the image an explicit size because a newly opened decoder has no frame dimensions yet.

```html
<img src="unreal://briefing-player1" style="display:block;width:960px;height:540px;" alt="Route briefing"/>
```

- **Open Media** takes a `UMediaSource`, an unused texture key, loop and start-playing flags. True means Unreal accepted the request. Opening is asynchronous and can still fail. Keep the poster visible until **Has Video Frame** is true.
- **Bind Media Player** accepts a game-owned `UMediaPlayer`. Supply a matching `UMediaTexture` with **Enable New Style Output** enabled, or leave the texture empty to have VaCuus create it. Normal 2D sampling requires this mode.
- **Set Media Playing** pauses or resumes the player. **Seek Media** takes seconds and returns false for unsupported seeks. Pause when the image leaves your screen. The component refreshes its key during playback and after time changes. A paused, unchanged frame can reuse the previous draw.
- **Get Media Player** can feed Unreal's **Media Sound Component** when a movie needs audio. Give the movie audio a class covered by your volume controls.
- **Close Media** releases the key. It closes an owned player and disconnects a generated texture. A borrowed player and texture stay connected to each other. Close before changing sources or reusing the surface.

```cpp
#include "VaCuusMediaSurface.h"

bool OpenBriefing(UVaCuusMediaSurface* Surface, UMediaSource* Source)
{
    return Surface->OpenMedia(Source, TEXT("briefing-player1"), false, true);
}
```

Add `VaCuusRender` to your C++ module dependencies. Include `MediaAssets` in modules that use Media Framework types directly. Enable a decoder appropriate to the project's platform and media format.

### Sample movie and packaging

`Content/Movies/expedition-sky.webm` is a silent 1280 × 720 VP8 loop, 24 frames per second for eight seconds, 832,638 bytes. For the sample on Windows, Linux or macOS, enable **WebM Video Player** (`WebMMedia`) in the host project and restart Unreal. The plugin does not force a decoder. Decoder availability depends on the engine distribution and target. The demo uses its static background on other platforms or if playback is unavailable.

The module stages this clip as a loose NonUFS runtime dependency in non-Shipping desktop builds. For your own game, use a supported source and package it for your chosen decoder, including any external files it reads. The stock Expedition command and clip are development examples. In the source repository, `python3 Tools/Expedition/sky.py` regenerates the movie with NumPy and FFmpeg's `libvpx` encoder using the bundled Northbound panorama.

## A party in one viewport

Add **VaCuus Party Preview** to a unit-scale actor. The component inherits the [single-subject camera and controls](scene-integration.md). One shared HDR target and camera serve all slots. Expedition uses 1320 × 900 source pixels for an 880 × 600 image, about 9.1 MiB for the target before renderer working storage.

1. Use **Start Preview** with a free texture key, matching `<img src="unreal://…">` and explicit image size. **Bind Preview Image** to the view and a unique measure ID. The measured rectangle gates captures for the whole party.
2. Call **Add Party Member** with a unique slot name and transform. X is depth, Y moves right and Z moves up. The camera looks along +X and the shorter side spans 200 Unreal units at the origin and zoom 1. A slot returns a scene preview component for its subject. The group owns the camera, capture frequency and image binding.
3. Set **Preview Character** and **Preview Equipment** on each returned component. Use **Play Preview Animation**, **Seek Preview Animation** or **Set Preview Animation Paused** independently. Static props work with **Set Preview Mesh**. **Set Party Pose** moves the slot without dropping its equipment.
4. Use **Rotate Preview** on the group to turn everyone in place or on one member to turn just that subject. **Degrees Per Second** controls continuous rotation at either level. Set it to zero to stop turning. **Set Preview Camera** on the group changes zoom and pan. **Remove Party Member** deletes one subject. **Clear Party** keeps the camera, while **Stop Preview** also frees the target, members and lights.
5. For lit materials, call **Set Portrait Light** with a name, local position, linear color, intensity and attenuation radius. Up to four movable point lights can illuminate the group. Zero intensity removes a light. **Clear Portrait Lights** restores the ordinary lighting channel.

Each party has a [private studio](scene-integration.md#studio-lighting-and-world-ownership) by default. All its members share that world and camera. Portrait lights use lighting channel 2. If you disable **Isolated Studio**, reserve that channel for portraits and separate simultaneous portraits by more than their light radii. In that mode the camera filters visible geometry but gameplay lights on the same channel can still reach it. Check lighting-channel support on the target renderer. Expedition's unlit scout meshes also bake a directional palette per lighting preset.

```cpp
#include "VaCuusPartyPreviewComponent.h"

bool AddScout(UVaCuusPartyPreviewComponent* Group, USkeletalMesh* Body,
              UAnimSequence* Idle, UStaticMesh* Pack)
{
    const FName Slot(TEXT("Guide"));
    auto* Subject = Group->AddPartyMember(Slot, FTransform(FVector(0, -50, 0)));
    if (!Subject) return false;
    if (!Subject->SetPreviewCharacter(Body, Idle) ||
        !Subject->SetPreviewEquipment(TEXT("Pack"), Pack, TEXT("spine_03"), FTransform::Identity))
    {
        Group->RemovePartyMember(Slot);
        return false;
    }
    return true;
}
```

Use a socket or bone present on your own rig. Place a second member near Y = 50 by giving it a different slot. Use the same group key for the complete party.

## Expedition document contract

Only the demo actor listens for these events. The game chooses assets, control ranges, player, media location and save names. The UI sends simple values.

| Event | Payload |
| --- | --- |
| `party` | `{leader:0,size:3,slot0:0,slot1:1,slot2:2}`. Size is 1–3. Each suit is 0–2. The leader must be present. |
| `inspect` | Optional yaw and pitch deltas in degrees, spin in degrees per second, absolute zoom, panX, panY and light preset 0–2. |
| `sky` | `{playing:false}` suspends background motion. |
| `settings` | `op` is `preview`, `apply`, `confirm` or `revert`. Supply motion, haptics, contrast, vsync, fps and volume **in percent** for preview and apply. |
| `save` | `{slot:0,data:json}`. Slots are 0–2. The string contains a version 1 object with a progress object, up to 2,048 characters. |

Unreal calls `vacuus.expeditionReady(scene, media)` again when decoded video becomes available. `vacuus.expeditionSettings(json)` returns the settings with `ok` and `pending`. `vacuus.expeditionSave(slot, data, ok)` returns stored progress on load and acknowledges writes. These are sample callbacks defined by the document. Use project-owned validation and authoritative game state for rewards and shared progression.

## Verification

Run the `VaCuus.Expedition` Unreal automation group. **Settings** checks preview, confirmation, timeout and mixed quality rollback using a transient UE profile. **PartyViewport** tests independent characters and equipment with one camera. **MediaBinding** checks borrowed and owned resources. **Document** exercises the JS round trip and a save image in memory. **MediaPlayback** uses the actual movie and reads UI pixels on a rendering RHI with a compatible decoder. A headless or decoder-free run reports the skipped movie leg.
