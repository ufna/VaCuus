# World markers and nameplates

Use **Update World Markers** to place labels over actors, components, sockets and world positions. One HUD view can draw a whole set of labels. The game thread projects the targets once per call. The document receives screen coordinates and plain data. The HUD needs no per-actor widgets or render targets.

## Set up a HUD

1. Create a VaCuus view for the local player. Fill the player's screen region with this HUD. In split-screen, pass the matching player controller for each view.
2. Build an array of **VaCuus Marker Target** values. Use a unique, stable **Id** and a localized **Label** for each target. Supply only targets the player is allowed to see.
3. Call **Update World Markers** before loading the document to bind the `markers` model. An empty target array is valid. Disable **Auto Load Document** on a UMG surface if you need to bind the model before its first load.
4. Call the same node again after the camera or targets move. A late game-thread tick such as **Post Update Work** sees the current camera. Clear the array and update once when removing the final marker.

For a full game viewport overlay, enable **Full Viewport**. This includes the local player's split-screen offset in the returned coordinates. The default uses the player's own viewport as the coordinate system. Both modes account for letterboxing and clamp to the camera image. Use **Project World Markers** to get the same frame directly in Blueprint or C++.

## Targets

| Setting | Behavior |
| --- | --- |
| **Actor** | Uses the actor's root component. Set **Position** to a world-space offset, such as 110 units above the origin. |
| **Component** | Follows a registered scene component or its named socket. **Position** adds a world-space offset. An invisible component or a missing socket hides the marker. |
| **World Point** | Uses **Position** as an absolute world position. Useful for waypoints. |
| **Enabled** | Disable an individual row without changing its ID or order. |
| **Hide Self** | Hides the local controller's own pawn by default. |
| **Max Distance Meters** | Maximum distance from the camera. Zero disables the limit. The calculation uses the world's units per meter. |
| **Show Offscreen** | Puts an indicator on the inset screen edge along the ray from the image center. The default hides offscreen labels. |
| **Show Behind** | With **Show Offscreen**, includes targets behind the camera. A target directly behind points down. |
| **Test Occlusion** | Checks a single line from camera to anchor on the configured collision channel. The default channel is Visibility. The trace ignores the target actor, viewer's pawn and camera view target. |

Use **Edge Padding** to reserve space for the label around its anchor in physical pixels. Each axis must leave a positive interior. A 160 by 40 pixel centered label needs at least 80 by 20 pixels of padding. The default is 24 on both axes.

The projector respects actor destruction, world ownership, hidden actors and the controller's hidden primitive list for the selected anchor. Occlusion traces are opt-in and run on the game thread. They answer a collision query, so thin geometry, foliage or a transparent collider can give a different answer from the renderer. Limit the target list and apply distance filters before enabling traces for large crowds.

## C++

Include `VaCuusWorldMarkers.h` and add `VaCuus` to the game module's dependencies. Here the game supplies a teammate actor, a rally point and localized display text.

```cpp
bool UpdateSquad(UVaCuusView* View, APlayerController* Owner, AActor* Teammate,
                 const FVector& RallyLocation, const FText& Name, const FText& RallyText)
{
    TArray<FVaCuusMarkerTarget> Targets;
    FVaCuusMarkerTarget& Ally = Targets.AddDefaulted_GetRef();
    Ally.Id = TEXT("ally");
    Ally.Label = Name;
    Ally.Actor = Teammate;
    Ally.Position = FVector(0, 0, 110);
    Ally.MaxDistanceMeters = 75.f;
    Ally.bTestOcclusion = true;

    FVaCuusMarkerTarget& Rally = Targets.AddDefaulted_GetRef();
    Rally.Id = TEXT("rally");
    Rally.Label = RallyText;
    Rally.Anchor = EVaCuusMarkerAnchor::WorldPoint;
    Rally.Position = RallyLocation;
    Rally.bShowOffscreen = true;
    Rally.bShowBehind = true;

    FVaCuusMarkerOptions Options;
    Options.EdgePadding = FVector2D(96, 32);
    return UVaCuusWorldMarkers::UpdateWorldMarkers(View, Owner, Targets, Options);
}
```

For many targets, maintain the array in your game and update just the values that changed. Per-player selection belongs to gameplay. Filter team, discovery and replication state before sending data to the client. A hidden marker still carries its ID. Its label, position and distance are cleared. This display filtering cannot protect information that was already replicated.

## Draw the frame

Link `vacuus-game.rcss` and mount [WorldMarkers](game-components.md#game-models) in a container covering the same screen region as the selected canvas.

```tsx
import {h} from '@vacuus/preact';
import {WorldMarkers} from '@vacuus/preact/game';

export function SquadHud() {
    return <WorldMarkers id="squad" model="markers" />;
}
```

The model has `Width`, `Height` and `Markers`. Source order stays stable for the frame. For custom rendering, read `Markers.size` and then `Markers[0].Visible`, `Markers[0].X` and so on through [the model API](game-input.md#model-contract).

| Field | Units or meaning |
| --- | --- |
| `Id`, `Label` | Stable identity and resolved display text. |
| `Visible` | Draw the row only when true. |
| `X`, `Y` | Physical pixels from the top left of the selected canvas. Divide by `Width` and `Height` for normalized positioning. |
| `Distance` | Meters from this camera. |
| `Offscreen`, `Behind` | A visible offscreen row is clamped. A visible behind-camera row is always offscreen. |
| `Angle` | Clockwise degrees from screen right. Use this to rotate a right-facing edge arrow. |

A missing viewport, invalid padding, or duplicate or empty IDs produces an empty frame and a false result. This clears stale labels during transitions. A view or model binding failure also returns false. Use a dedicated model name for each marker set.

## Verification

`VaCuus.Game.Markers.Projection` exercises split-screen coordinates, letterboxing, clipping, zero depth, edge direction and targets behind the camera. `VaCuus.Game.Markers.Visibility` exercises two controllers, an actor, a moving component and a blocking collider. Both tests use a deterministic camera. Check the final HUD against the game's camera, viewport layout and collision channels in Play mode.
