# Scene integration

Use **VaCuus Scene Preview** to render an inventory item or a layer of particle effects inside a document. Use **Update Policy** on **VaCuus World Panel** to control how often documents on world geometry run layout and draw. Both features live in the `VaCuusRender` module.

## Try a rotating item

Run `vacuus.Feature scene` in PIE or a game viewport. Drag the crystal, use **Left** and **Right**, then restart **Auto Rotate**. Run the command again to remove the demo. The [document](../../Content/DevUI/Features/scene.rml), [controls](../../Content/DevUI/Features/scene.js) and [actor setup](../../Source/VaCuusRender/Private/VaCuusSceneDemo.cpp) use the public APIs below. The development demo builds a faceted static mesh in memory and uses an engine vertex-color material. Live scene pixels require Unreal.

### Blueprint setup

1. Add **VaCuus Scene Preview** to an actor. Keep its world scale at one. Set **Item** to a static mesh, **Texture Key** to `inventory-player1`, **Resolution** to 512 × 512 and **Degrees Per Second** to 24.
2. Place the actor somewhere lit. The preview camera looks down its local +X axis. The mesh rotates around the center of its bounds, even if the asset has a pivot at its feet.
3. Put this image in your document. Match the texture key exactly and keep the same aspect ratio as the render target.

   ```html
   <img src="unreal://inventory-player1" vacuus-measure="42"
        style="display:block;width:360px;height:360px;" alt="Selected item"/>
   ```

4. Once the view exists, call **Bind Preview Image** with the widget's **Get View** result and **Image Measure Id** 42. A missing or fully offscreen measured image pauses captures. Use -1 for an image covering the entire view. For an always-on preview that needs no layout or JS input, omit this step.
5. Call **Set Preview Mesh** to change the selected item. **Rotate Preview** takes yaw and pitch deltas in degrees. **Set Preview Rotation** sets an absolute orientation. Set **Degrees Per Second** to zero for manual control.

A nonempty key starts the preview at Begin Play. Alternatively, leave **Texture Key** empty and call **Start Preview** on a registered component. Check its return value. The key must be free, each dimension must be between 1 and 4096 pixels and the component must be in a game world on a rendering client. Keys are process-wide. Give concurrent player views and PIE sessions different names. **Stop Preview** releases the key, capture and mesh and unbinds effects and events. Unregistering the component does the same. To change the resolution, stop, start and bind again.

### Optional controls from a document

Set **Control Event** on **Bind Preview Image** to `inspect` to accept messages from that view. With the default empty name the preview ignores JS events. A button can rotate the item and stop automatic rotation in one call.

```js
document.getElementById('right').addEventListener('click', function () {
    vacuus.emit('inspect', {yaw: 20, pitch: 0, spin: 0});
});
```

The component accepts only finite numbers. It clamps yaw and pitch deltas and spin speed to ±360. Omitted values leave the corresponding setting unchanged. Choose separate event names for independently controlled previews.

### C++ setup

Add `VaCuusRender` to your module dependencies. The example assumes a registered `Preview`, a live `View` and an already loaded `Mesh`.

```cpp
#include "VaCuusScenePreviewComponent.h"

bool InspectItem(UVaCuusScenePreviewComponent* Preview, UVaCuusView* View, UStaticMesh* Mesh)
{
    if (!Preview->StartPreview(TEXT("inventory-player1"), FIntPoint(512, 512)))
    {
        return false;
    }
    Preview->SetPreviewMesh(Mesh);
    Preview->SetPreviewRotation(FRotator(15, 30, 0));
    Preview->DegreesPerSecond = 24;
    Preview->BindPreviewImage(View, 42, TEXT("inspect"));
    return true;
}
```

Use **Get Preview Mesh Component** to override materials. Call **Refresh Preview** after changing a material or light on a static item. The camera uses a show-only list in the current world, so scene lighting and exposure still matter. The preview mesh has no collision, navigation or shadow casting. It is visible only in scene captures. Exclude it from unrelated captures that render the entire scene, such as a minimap.

## Attach Niagara effects to UI elements

The preview accepts Unreal's `UFXSystemComponent` base class. Projects that use Niagara can pass **Niagara Component** directly. VaCuus has no Niagara module dependency. Several emitters can share a single transparent overlay and camera. For example, put the following inside a positioned panel.

```html
<button id="claim" vacuus-measure="7"
        style="position:absolute;left:200px;top:80px;width:160px;height:60px;">Claim</button>
<img src="unreal://rewards-player1" vacuus-measure="8" alt=""
     style="position:absolute;left:0;top:0;width:512px;height:256px;pointer-events:none;"/>
```

1. Create a scene preview with no **Item**, key `rewards-player1` and resolution 512 × 256. Bind the overlay with **Bind Preview Image** and image ID 8.
2. Add a dedicated, movable Niagara component as a **direct child** of the preview. Use a local-space emitter with relative location and a suitable fixed bound. Turn **Auto Destroy** off and leave **Hidden in Scene Capture** off. For a one-shot effect, disable **Auto Activate**.
3. Call **Bind Preview Effect** with this component, target ID 7 and anchor (0.5, 0.5). Check the returned boolean. Once the document has laid out, call **Activate** on the Niagara component to play the burst. Use anchor (1, 0) for the button's top-right corner. Target ID -1 anchors to the image itself.
4. Bind other emitters to their own targets. **Unbind Preview Effect** restores the original relative location and capture visibility. The game retains ownership of activation, reset, simulation and destruction. Stop expensive simulations when their menus close.

In C++, an existing `UFXSystemComponent* Sparks` can follow the button with `Preview->BindPreviewEffect(Sparks, 7, FVector2D(0.5, 0.5))`. Only game code that explicitly uses Niagara types needs the Niagara dependency. Use the same view for the overlay and all target IDs.

The capture plane spans 200 Unreal units on its shorter side. In this example the button center is at (280, 110) inside a 512 × 256 overlay. The emitter sits at local (0, 18.75, 14.0625). Positive Y goes right and positive Z goes up. A missing target or a target outside the image removes that effect from the capture until it returns. Use [unique measure IDs](ui-recipes.md#read-wrapped-label-sizes-on-the-game-thread). Measurements are unclipped, axis-aligned border boxes from the latest published layout. Allow a frame for changes and avoid padding, borders, cropping or rotations on the overlay image.

### Capture cost and transparency

Each active preview owns one HDR render target, one scene capture and one image key. A 512 × 512 RGBA16F target uses about 2 MiB before renderer working storage. **Max Frames Per Second** defaults to 30. Zero removes the cap. Static items capture only after changes. Visible bound effects request an update at each allowed tick, including effects whose simulation has stopped. Unbind them to return to a static preview. Use **Get Capture Count** to check your setup.

The camera uses `SCS_SceneColorHDR`. VaCuus converts inverse opacity to coverage and encodes the linear color when it samples the texture. A custom capture can use the same path with `EVaCuusTextureEncoding::EncodeFromLinear` and `EVaCuusTextureAlpha::SceneCapture`. For translucent particles, test the actual material and rendering path on your target platform. An additive emitter can contribute light without changing coverage.

## Limit work for many world panels

On a **VaCuus World Panel**, enable **Update Policy → Enabled**. Blueprint can call **Set Panel Update Policy** at runtime. The default policy is disabled, so existing panels retain their original cadence.

| Setting | Effect when enabled |
| --- | --- |
| **Paused** | Holds the last image and stops ordinary layout, snapshot and draw work. Hidden owners and hidden components also pause. |
| **Pause Outside Frustum** | Pauses when the panel bounds miss every local player's camera frustum. Enabled by default. |
| **Near Frames Per Second** | Target for nearby panels. Zero keeps full UI cadence. |
| **Far Distance** | Distance in world units from the camera to the closest point of the panel bounds. Default 2500. Zero disables the far tier. |
| **Far Frames Per Second** | Target beyond that distance, 10 by default. Zero keeps full cadence. |

```cpp
#include "VaCuusWorldComponent.h"

void BudgetTerminal(UVaCuusWorldComponent* Panel)
{
    FVaCuusPanelUpdatePolicy Policy;
    Policy.bEnabled = true;
    Policy.FarDistance = 1500.f;
    Policy.FarFramesPerSecond = 8;
    Panel->SetPanelUpdatePolicy(Policy);
}
```

One world scheduler computes each local player's frustum once per tick. The closest player who can see the panel determines its tier. A missing projection or stereo viewport uses the near rate. Frustum checks do not detect walls. If another camera alone sees the panel, disable **Pause Outside Frustum**. Use **Paused** for a room or area whose visibility the game already knows.

A panel retains its last image and resources while paused. The model queue, JS timers and asset delivery still run. Loading, resizing, changing document visibility and clearing the document can force a frame. New pointer hits skip suspended panels. An existing drag retains its normal release path. Pointer input briefly bypasses the rate cap on active panels. Call **Request Panel Frame** after an urgent gameplay change for the same behavior.

**Get Panel Update Rate** reports the current target in Hz, zero for full cadence and -1 for suspended. **Get Panel Frames Skipped** counts UI pulses saved since registration. The ordinary unchanged-content gate may still suppress a publish after layout.

## Verification

Run the `VaCuus.Scene` Unreal automation group. **PanelBudget** checks split-screen selection and timing. **WorldPanels** exercises eight real views, suspension, resize, close and teardown. **ItemPreview** checks rotation, controls, texture ownership and a measured Niagara component when that module is loaded. On a rendering RHI it also reads back the UI surface to check an opaque model center and a transparent background. A NullRHI run omits pixel assertions.
