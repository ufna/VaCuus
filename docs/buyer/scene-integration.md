# Scene integration

Use **VaCuus Scene Preview** to render an animated character, an inventory item or a layer of particle effects inside a document. Use **Update Policy** on **VaCuus World Panel** to control how often documents on world geometry run layout and draw. Both features live in the `VaCuusRender` module.

## Open a reward chest

[Watch Aurora Vault](https://vacuus.ufna.dev/northbound/aurora-vault.mp4) or install the [VaCuus 2.6.1 source package for UE 5.9](https://github.com/ufna/VaCuus/releases/download/v2.6.1/VaCuus-2.6.1-UE5.9.zip). Enable Niagara in your Unreal project. The interactive demo uses the editor to build its materials. Standalone Preview cannot render an Unreal scene.

Run `vacuus.Feature vault` in PIE or launch your uncooked project with UnrealEditor, `-game` and `-ExecCmds="vacuus.Feature vault"`. Run the console command again to remove the screen. Activating a button by mouse or keyboard highlights it in green for 680 ms. Its label shows the resulting state or the next available action.

1. Try **Light** on the closed chest. Studio, Amber and Frost move and tint the key light over 0.72 seconds. Watch the brass catch the light as you rotate the chest. The preview has its own lights and reflections. Moving a light in the game level leaves the chest unchanged.
2. Watch the moving reward cards pass behind the chest. **Hide 3D** exposes the full RML strip. **Show 3D** restores the same view. Drag across the model or use **Auto rotate**.
3. Choose **Open chest** to see a plume, a burst of sparks and a stream of embers. **Inspect FX** replays the reveal and freezes the 3D simulation while the UI keeps moving. **Resume** continues from that moment.
4. With **Niagara** on, switch **Refraction** off and back on. Watch the wood and brass on the lid, then the rewards behind it. The same particles bend both. **Niagara** hides the particles and their distortion together. **Plasma** controls the glow on the translucent shell separately. Cycle **Background** through Night, Dawn and Grid to check opacity.
5. Use **Replay reveal** to restart the animation, **Close chest** to seal the lid and **Reset view** to restore the starting angle.

The [document](../../Content/DevUI/Features/vault.rml) draws the moving reward cards first, one `unreal://vacuus-vault` image next and the controls last. The [actor](../../Source/VaCuusRender/Private/VaCuusVaultPreview.cpp) shares a single depth buffer across the meshes and particles. The UI filter samples only the group behind that image. It reads the displacements written by the Niagara sprites in the studio. The [controls](../../Content/DevUI/Features/vault.js) release the filter when the reveal settles, when refraction is off or when the model is hidden. Rebuild the mesh data with `python3 Tools/Basecamp/vault.py`.

For the full effect use the UE 5.9 editor with Niagara enabled. The housing and lid use a [Default Lit material](../../Shaders/Private/VaCuusVaultSurface.ush) with oak grain, forged iron, brass hardware and glowing coins. A small HDR cubemap supplies softbox reflections. A point light follows the plasma shard. The demo builds [transient materials](../../Shaders/Private/VaCuusVault.ush) for the shell, UI filter and sprite renderers on private copies of `MinimalLightweight`, `SimpleExplosion`, `RadialBurst` and `FountainLightweight`. The first emits the expanding wave. The plume, sparks and embers add smaller ripples. The engine assets stay unchanged. Without those templates the button reads **No Niagara**. Outside the editor build, the sample falls back to vertex colours and plain glass. The editor-only PBR, plasma and refraction graphs are transient. For a packaged game, author and cook your own materials and systems.

### Place the chest over gameplay

Use `vacuus.Feature vault live` on your own map. The screen keeps the game camera and level lighting intact. The UI draws the moving rewards over the level, then applies the distortion field from Niagara to both. The studio camera refracts the chest in its own render pass. The UI composites that transparent image over the background and draws the controls last. This is a foreground reward screen. World geometry cannot occlude the chest and the chest casts no shadow into the level.

For a self-contained example launch UnrealEditor on `/Engine/Maps/Entry` with `-game -ExecCmds="vacuus.Feature vault fjord"`. The [fjord actor](../../Source/VaCuusRender/Private/VaCuusFjord.cpp) builds temporary 3D meshes, a directional light and a moving camera in the **game world**. The [surface material](../../Shaders/Private/VaCuusFjord.ush) animates the water and sky. This mode needs an editor build and a local player. Run the command again to remove the set and return to the previous view target. Switching directly to `vault live` also removes the set.

- The reward strip stays at the same height as the chest opens. Six cards scroll behind the lid at 150 design pixels per second and loop every eight seconds. **Hide 3D** reveals the uninterrupted strip. **Show 3D** brings back the chest.
- Leave **UI Strip** on and watch the top edge of the strip just left of the crystal. The Niagara wave bends the edge, icons and numbers together with the scenery. Toggle **UI Strip** off to see the level alone through the glass.
- Toggle **World** with the chest closed. Watch the towers light up at night while the brass stays unchanged. **Light** affects only the studio.
- Choose **Inspect FX**. The chest and particles freeze while the rewards, game camera, water and sky keep moving. **Resume** continues the reveal.
- Turn **Plasma** off, leave **Niagara** on and toggle **Refraction**. Follow the left edge of the lid, flags and mountain ridges through the wave. Now switch **Niagara** off. The remaining glass tints the scene without bending it. **Hide 3D** also removes the effect.

### How Niagara drives refraction

The [sprite material](../../Shaders/Private/VaCuusVault.ush) uses each particle’s UVs, opacity and normalized lifetime to generate a displacement. Inside the studio, Unreal applies it through the sprite material’s **Refraction** input in **2D Offset** mode. The studio depth test controls which particles can distort the chest.

The level and HUD are outside that camera. A second, unlit 384 × 384 capture draws just the same Niagara components, using the same view and simulation step. A per-view flag selects vector output instead of colour. The filter samples those vectors only where the background shows through the studio image. The field has no copy of the studio depth buffer. Use the [shared material helpers](#refract-the-background-with-your-own-niagara-effect) to add this output to another emitter.

### What refraction costs

**Particle field** — The extra capture renders the particles again without ticking Niagara twice. Its RGBA16F target uses 1.125 MiB before driver overhead and transient buffers. It skips the level, chest meshes and lights. Disabling refraction or Niagara skips the field capture. Holding the effect reuses the captured field as the cards and level move. Switching refraction on a held frame redraws the studio once to update the lid.

**Game viewport and UI** — In both world modes a [narrow VaCuus view](../../Content/DevUI/Features/vault-strip.rml) draws the rewards at Slate Z order 99. It ignores input. At 1920 × 1080 its 1200 × 168 colour target and clip stencil each use about 0.77 MiB at four bytes per pixel with MSAA off. The strip stops animating once hidden. The foreground view at Z order 100 applies a `backdrop-filter` on `#world-lens` to the combined SDR image before drawing the chest and controls.

**Local background filter** — The [Slate element](../../Source/VaCuusRender/Private/VaCuusSlateElement.cpp) reads the output directly when the texture supports shader access. Otherwise it copies the rectangle enclosing the active glass regions. The lens covers 640 × 650 design pixels. Bounds round outwards to whole pixels (640 × 651 in the 1600 × 900 Vulkan run). At 1920 × 1080 on Vulkan the two reusable 769 × 781 work textures occupy about 4.6 MiB together at four bytes per pixel. The GPU extracts, filters and blends that region every visible frame while the lens is active. The main level renders once. This sample disables combined refraction in world modes with HDR display output. It also respects the engine’s refraction quality and distortion settings at startup.

**Card mode** — The [filter](../../Shaders/Private/VaCuusVault.ush) samples the particle field to distort the moving RML background. It has no access to the game camera colour buffer. On each UI replay with the filter active, the [layer renderer](../../Source/VaCuusRender/Private/VaCuusLayerPasses.cpp) draws the background once into a view-sized texture, filters it into a second texture and blends that result into the UI. Only pixels displaced by the particles sample a neighbouring colour, but the filter and blend both cover the full view. At 1920 × 1080 with MSAA off the two additional BGRA8 surfaces total about 15.8 MiB, before driver overhead.

The isolated studio has its own capture cost. **Inspect FX** holds its last frame while the cards keep moving. Toggle **Refraction** in that state to compare the two images without advancing the simulation. The UI filter adds two draws in card mode. No CPU readback is needed for either path.

For an end-to-end SDR check with Pillow and NumPy installed, run `python3 Tools/Basecamp/check_vault_world.py /path/to/UnrealEditor /path/to/Host.uproject`. The test checks the strip height, icons, motion and occlusion by the lid. It checks the lid and strip with refraction on and off, verifies that disabling Niagara restores the straight edge, and exercises the default and forced copy paths. Two offscreen runs follow the same camera path with different refraction settings so screenshots can be compared at matching points in the flight.

## Try a rotating item

Run `vacuus.Feature scene` in PIE or a game viewport. Drag the crystal, use **Left** and **Right**, then restart **Auto Rotate**. Run the command again to remove the demo. The [document](../../Content/DevUI/Features/scene.rml), [controls](../../Content/DevUI/Features/scene.js) and [actor setup](../../Source/VaCuusRender/Private/VaCuusSceneDemo.cpp) use the public APIs below. The development demo builds a faceted static mesh in memory and uses an engine vertex-color material. Live scene pixels require Unreal.

### Blueprint setup

1. Add **VaCuus Scene Preview** to an actor. Keep its world scale at one. Set **Item** to a static mesh, **Texture Key** to `inventory-player1`, **Resolution** to 512 × 512 and **Degrees Per Second** to 24.
2. Leave **Isolated Studio** enabled and adjust **Studio Lighting**. The actor can be anywhere on the map. The preview camera looks down its local +X axis. The mesh rotates around the center of its bounds, even if the asset has a pivot at its feet.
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

The component accepts only finite numbers. It clamps yaw and pitch deltas and spin speed to ±360. Set absolute `zoom` between 0.25 and 4 and absolute `panX` and `panY` between −200 and 200 Unreal units. Positive offsets move the camera right and up. Omitted values leave the corresponding setting unchanged. Choose separate event names for independently controlled previews.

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

### Studio lighting and world ownership

**Isolated Studio** is on by default. Each running preview owns a private Unreal game preview world, one camera and a root for its subjects. A party shares one studio. Level lights, scene geometry, fog and post-process volumes stay in the gameplay world. Engine-wide rendering settings and shared material assets still apply.

Call **Set Studio Lighting** to relight a static item immediately on its next visible frame. Set key direction, linear colour and intensity, fill and rim intensity, and **Sky Color** and **Sky Intensity**. Supply an HDR **Environment** cubemap or use the built-in softbox reflections. For unlit displays, clear **Environment** and disable **Use Softboxes** to skip the skylight. For key shadows, enable **Shadows** and **Cast Shadow** on the relevant mesh components. Use **Get Preview Mesh Component** to override materials. After changing a material or a custom light, call **Refresh Preview**.

```cpp
auto Rig = Preview->StudioLighting;
Rig.KeyRotation = FRotator(-25, 45, 0);
Rig.KeyColor = FLinearColor(1.f, .62f, .32f);
Rig.KeyIntensity = 4.f;
Preview->SetStudioLighting(Rig);
```

**Get Preview Root** and **Get Preview Camera Component** return the active stage and camera. Use the root's actor and world for extra components. **Stop Preview** destroys that studio, so reacquire both after a restart. A separate world costs memory. Use one party preview for several subjects in the same frame and stop previews when their menus close.

If an existing preview in your scene deliberately uses level lighting or preplaced Niagara children, disable **Isolated Studio** before startup. In this mode the root is the original preview component and the camera uses a show-only list in the gameplay world. Other scene captures such as minimaps may need to exclude the preview meshes.

## Animate a character and swap equipment

> **VaCuus 2.1** Use the plugin source and the [Basecamp demo](basecamp.md) from the same checkout.

Use the same image, key and controls as the item setup above. Each portrait uses its own skeletal mesh component, leaving the player's gameplay animation independent of menu playback.

1. In Blueprint, set **Character Mesh** and optionally **Character Animation** on **VaCuus Scene Preview**. A character takes precedence over **Item** at startup. Choose **Loop Animation** and set **Animation Rate** between 0.01 and 8. Use **Set Preview Character** to replace the entire subject later. The preview fits the character's mesh bounds and rotates around their center.
2. Call **Set Preview Equipment** after startup. Supply a slot name such as `Backpack`, a static mesh, a socket or bone such as `spine_03` and an offset transform relative to that attachment point. Use a socket authored for your mesh or adjust the offset to fit. An empty socket attaches to the subject root. Calling again with the same slot replaces that piece. An unknown socket returns false and keeps the previous piece.
3. Call **Play Preview Animation** to switch clips without replacing equipment. **Set Preview Animation Paused** and **Seek Preview Animation** let a slider hold a pose in seconds. Read **Get Preview Animation Time** and **Is Preview Animation Playing** to update controls. One-shot clips hold the final pose. Pass an empty sequence for the reference pose.
4. **Set Preview Camera** takes zoom and a 2D offset in the capture plane. For a closer view of the upper body, try zoom 1.6 and offset (0, 32). Reset with 1 and (0, 0). Rotation and spin move the complete outfit.
5. Pass an empty mesh to **Set Preview Equipment** to remove a single slot. **Clear Preview Equipment**, **Set Preview Character**, **Set Preview Mesh** and **Stop Preview** remove all pieces. Fetch the new components with **Get Preview Character Component** and **Get Preview Equipment** after a swap.

The following C++ example assumes a running preview, already loaded assets and a mesh with a `spine_03` bone. Check both return values. If an attachment fails the new character remains on display.

```cpp
#include "VaCuusScenePreviewComponent.h"

bool InspectOutfit(UVaCuusScenePreviewComponent* Preview, USkeletalMesh* Body,
                   UAnimSequence* Idle, UStaticMesh* Pack)
{
    if (!Preview->SetPreviewCharacter(Body, Idle, true, 1.f))
    {
        return false;
    }
    Preview->SetPreviewCamera(1.6f, FVector2D(0, 32));
    return Preview->SetPreviewEquipment(TEXT("Backpack"), Pack, TEXT("spine_03"),
                                        FTransform::Identity);
}
```

The preview accepts non-additive `UAnimSequence` assets with the same skeleton as the mesh. It samples poses at capture cadence and pauses while the measured image is absent or fully offscreen. A paused portrait can keep its last capture when nothing else moves. Use this path for menu poses and inspection. Animation Blueprints, montages, cloth simulation and gameplay notify handling are outside its scope.

### Try the Northbound scout

Run `vacuus.Feature camp` in a development game viewport. Choose **Sunburst**, **Icebreaker** or **Afterglow**, then turn the scout and zoom in to inspect the gear. The [Basecamp document](../../Content/DevUI/Basecamp/camp.rml) sends the following events to the [sample actor](../../Source/VaCuusRender/Private/VaCuusBasecamp.cpp).

```js
vacuus.emit('outfit', {index: 1});
vacuus.emit('inspect', {yaw: -42, pitch: 0, spin: 0, zoom: 1.6, panX: 0, panY: 32});
```

The sample uses eleven articulated rigid parts and a custom `AdvancePreviewPose` override. The scout blinks, breathes and looks around while hair and scarf move in the wind. The boots stay planted. This approach lets the same mesh data travel between supported Unreal versions. For an existing rigged character, use **Set Preview Character** above.

Unreal displays the live `unreal://vacuus-scout` capture at measure ID 73. Matching builds of Preview render the scout's packed triangles at the current yaw and zoom. Older builds use three transparent stills per outfit. To regenerate both the mesh data and stills from the original geometry, run `blender -b --factory-startup --python Tools/Basecamp/scout.py` from the plugin root of the source repository. Blender is only needed to regenerate these assets.

## Attach Niagara effects to UI elements

The preview accepts Unreal's `UFXSystemComponent` base class. Projects that use Niagara can pass **Niagara Component** directly. VaCuus has no Niagara module dependency. Several emitters can share a single transparent overlay and camera. For example, put the following inside a positioned panel.

```html
<button id="claim" vacuus-measure="7"
        style="position:absolute;left:200px;top:80px;width:160px;height:60px;">Claim</button>
<img src="unreal://rewards-player1" vacuus-measure="8" alt=""
     style="position:absolute;left:0;top:0;width:512px;height:256px;pointer-events:none;"/>
```

1. Create a scene preview with no **Item**, key `rewards-player1` and resolution 512 × 256. Bind the overlay with **Bind Preview Image** and image ID 8.
2. After startup call **Spawn System Attached** with **Get Preview Root** as the attachment target. The movable Niagara component must be a **direct child** of that root in the same world. Use a local-space emitter with relative location and a suitable fixed bound. Turn **Auto Destroy** off and leave **Hidden in Scene Capture** off. For a one-shot effect, disable **Auto Activate**.
3. Call **Bind Preview Effect** with this component, target ID 7 and anchor (0.5, 0.5). Check the returned boolean. Once the document has laid out, call **Activate** on the Niagara component to play the burst. Use anchor (1, 0) for the button's top-right corner. Target ID -1 anchors to the image itself.
4. Bind other emitters to their own targets. **Unbind Preview Effect** restores the original relative location and capture visibility. Your game controls activation and reset. The private world advances Niagara on visible capture frames. In shared mode the gameplay world keeps simulating effects until you stop them.

In C++, an existing `UFXSystemComponent* Sparks` can follow the button with `Preview->BindPreviewEffect(Sparks, 7, FVector2D(0.5, 0.5))`. Only game code that explicitly uses Niagara types needs the Niagara dependency. Use the same view for the overlay and all target IDs.

At zoom 1 the capture plane spans 200 Unreal units on its shorter side. In this example the button center is at (280, 110) inside a 512 × 256 overlay. The emitter sits at local (0, 18.75, 14.0625). Positive Y goes right and positive Z goes up. A missing target or a target outside the image removes that effect from the capture until it returns. Use [unique measure IDs](ui-recipes.md#read-wrapped-label-sizes-on-the-game-thread). Measurements are unclipped, axis-aligned border boxes from the latest published layout. Allow a frame for changes and avoid padding, borders, cropping or rotations on the overlay image.

### Refract the background with your own Niagara effect

The sprite can refract two things independently. Unreal's **2D Offset** input bends objects inside the preview. For pixels behind the preview, enable a displacement texture and select which Niagara components write to it. An ordinary preview allocates no such texture or camera.

#### Generate a pair of materials

Close the editor and run the material generator in a project with VaCuus enabled. Use absolute paths. The GitHub release ZIP includes the script in `docs/buyer/`. In a source checkout, use [Tools/author_preview_refraction.py](../../Tools/author_preview_refraction.py).

```sh
UnrealEditor-Cmd /path/to/Game.uproject -run=pythonscript -EnablePlugins=PythonScriptPlugin -script=/path/to/VaCuus/docs/buyer/author_preview_refraction.py -unattended -nullrhi
```

Open `/Game/VaCuusRefraction`. The generator keeps existing assets. Assign **M_VaCuusPulse** to the sprite renderer of a local-space Niagara emitter. Start with one camera-facing sprite, size 120 × 120 Unreal units, lifetime one second, white particle colour and alpha 1. Its expanding ring uses particle age, size, colour and alpha. Adjust **Strength** on a material instance. Use **M_VaCuusRefract** for the UI filter. Reference both materials and the Niagara system from cooked assets.

#### Connect the preview in Blueprint

1. After **Start Preview**, call **Enable Preview Refraction**. The default **Downsample** of 4 gives a 256 × 128 field for a 1024 × 512 preview. A larger divisor reduces the number of pixels drawn. Leave this step out for effects that only refract 3D objects.
2. Before loading the document, call **Register Preview Refraction Filter** with a unique key such as `reward-wave` and the **M_VaCuusRefract** material. This creates a private dynamic instance and assigns the field to its **NiagaraOffsets** texture parameter. A null result means registration failed. One preview owns one filter key until **Stop Preview**.
3. Attach and bind the Niagara component as above. Call **Set Preview Effect Refraction** with that component and **Enabled** checked. Repeat for each compatible component. Other effects can still draw normally. Activate the pulse when the reward appears.
4. For a live SDR game viewport, put a rectangle behind the preview image. Use the same position and size for both. The controls go after the image.

```html
<div style="position:absolute;left:0;top:0;width:512px;height:256px;
            backdrop-filter:material(reward-wave);pointer-events:none;"/>
<img src="unreal://rewards-player1" vacuus-measure="8" alt=""
     style="position:absolute;left:0;top:0;width:512px;height:256px;pointer-events:none;"/>
```

A backdrop filter sees the world and lower Slate views. To distort an RML group in the same document, apply `filter: material(reward-wave)` to the group behind the image. An element filter reads the full UI canvas and preserves its coverage. For a cropped backdrop or a preview covering part of a canvas, set **Origin** and **Extent** on the returned material instance. Use the red and green channels for left and top, then width and height, relative to the sampled rectangle. For a centred image filling half the width and height use (0.25, 0.25) and (0.5, 0.5). **Feather** sets the fade at the crop boundary in pixels.

**Set Preview Effect Refraction** with **Enabled** unchecked removes just that effect from the background field. **Unbind Preview Effect** also removes it from the preview. The next visible capture clears any leftover displacement after the last source disappears. Remove the CSS filter when idle to skip the background pass. **Stop Preview** releases the key, extra camera and texture reference.

#### Adapt an existing sprite material

Open the generated graphs for the pin layout. Both Custom nodes include `/Plugin/VaCuus/Public/VaCuusRefraction.ush`. The [shader helpers](../../Shaders/Public/VaCuusRefraction.ush) take a displacement in normalized preview UVs, positive right and down. An offset of (0.01, 0) samples one percent of the image width to the right.

Use **Unlit**, **AlphaComposite**, **Before DOF** and **2D Offset** on the sprite. Call `VaCuusRefractingSprite` with straight RGB, opacity, a displacement including its falloff and a float2 output. Connect the returned RGB and alpha to Emissive and Opacity, and the float2 output to Refraction. The helper writes additive vectors during the field pass. All renderers of a selected Niagara component must emit compatible vectors or zero in that pass. Keep unrelated renderers in a separate component.

In C++ the same setup uses a running preview, a loaded UI material and an attached particle component. Check each result before activating the emitter.

```cpp
if (Preview->EnablePreviewRefraction() &&
    Preview->RegisterPreviewRefractionFilter(TEXT("reward-wave"), FilterMaterial) &&
    Preview->BindPreviewEffect(Pulse) &&
    Preview->SetPreviewEffectRefraction(Pulse))
{
    Pulse->Activate(true);
}
```

For a custom compositor, **Get Preview Refraction Texture** returns the same linear RGBA16F texture throughout the preview. Decode a sample as `rgb.xy - rgb.zz`. The capture runs at the preview cadence with no second simulation or CPU readback.

### Capture cost and transparency

By default each active preview owns one HDR render target, one scene capture and one image key. A 512 × 512 RGBA16F target uses about 2 MiB before renderer working storage. **Max Frames Per Second** defaults to zero. A visible, animated preview can capture every game tick. Set a positive value to opt into a lower rate. Static items capture only after changes. Visible bound effects request an update at each allowed tick, including effects whose simulation has stopped. Unbind them to return to a static preview. Use **Get Capture Count** to check your setup.

To reduce jagged edges, give the image more source pixels than its screen size. Basecamp uses a 1024 × 1024 target (8 MiB) for a 680 × 680 portrait. The vault uses 1536 × 1536 (18 MiB for the colour target) for a 1056 × 1056 image at 1080p. When shrinking a scene capture, the UI shader samples four locations across each destination pixel before color conversion. At native size or larger it takes one bilinear sample. This requires no extra render target or capture pass.

The camera uses `SCS_SceneColorHDR`. VaCuus converts inverse opacity to coverage and encodes the linear color when it samples the texture. A custom capture can use the same path with `EVaCuusTextureEncoding::EncodeFromLinear` and `EVaCuusTextureAlpha::SceneCapture`. For translucent particles, test the actual material and rendering path on your target platform. An additive emitter can contribute light without changing coverage.

## Tint a silhouette from device depth

> **New in 2.5.1** ([#45](https://github.com/ufna/VaCuus/pull/45)). **Depth Surface** requires Unreal. On 2.5.0, use the [full-color preview](#try-a-rotating-item) or a pre-rendered silhouette.

For a single-color inventory preview, use a custom **Scene Capture 2D**. VaCuus shades the visible surface from depth differences, keeps empty pixels transparent and applies the image tint and opacity. The built-in Scene Preview component continues to capture scene color.

1. Choose **Orthographic** and `SCS_DeviceDepth`. Leave the near plane at zero and set **Max View Distance Override** to three times **Ortho Width**. For a width of 200 Unreal units, enter 600.
2. Use a linear RGBA8 render target with sRGB disabled and a black clear color. Keep the model between the clipping planes. Both ends of the packed depth range encode as black.
3. On **Register Texture**, expand the advanced pins and set **Encoding** to **Depth Surface**. All alpha modes use the shaded mask. The capture's alpha channel is ignored.
4. Use the same key in the document. For a static preview, capture once and leave **Live** off. Call **Mark Texture Dirty** after each subsequent capture. Unregister the key when the preview closes.

```cpp
// Subsystem is the game instance's UVaCuusSubsystem. Target holds the completed capture.
const bool bRegistered = Subsystem->RegisterTexture(TEXT("scanner"), Target, false,
    EVaCuusTextureEncoding::DepthSurface);
```

```html
<img src="unreal://scanner" alt="Scanned item"
     style="display:block;width:256px;height:256px;image-color:#68dcff;opacity:0.8;"/>
```

The filter samples outside the image rectangle. In an atlas, leave at least five empty source texels between the rectangle and neighboring content on each side. The shader uses the full texture width to scale slopes. For tiles copied from separate captures at native resolution, use `3 * OrthoWidth * tileWidth / atlasWidth` for the far distance, with both pixel widths measured before UI scaling.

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

Run the `VaCuus.Scene` Unreal automation group. **DepthSurface** checks a live orthographic capture, its half-opacity tint, transparent corners and the next ordinary draw. Run `VaCuus.Render.ExternalTexture.DepthSurface` for alpha modes, slopes, thin features and atlas padding. **PanelBudget** checks split-screen selection and timing. **WorldPanels** exercises eight real views, suspension, resize, close and teardown. **ItemPreview** checks rotation, controls, texture ownership and a measured Niagara component when that module is loaded. It also checks emitter selection, camera alignment and refraction texture ownership. On a rendering RHI it also reads back the UI surface to check an opaque model center and a transparent background. **Vault** checks the lid, reward, inspection pause, lighting transitions, effect teardown and glass transmission. It reads back both the displacement field and a striped UI layer, then deselects the emitters to check for stale distortion. On a rendering RHI it compares HDR pixels after a strong light is added to the game world, then verifies that changing the studio light relights the chest. **Character** samples a walk clip on the engine tutorial mesh and checks a hand bone, its attached prop, playback controls and the camera. **Basecamp** exercises the packaged scout data, pose changes and inventory events. On a rendering RHI it checks that the jacket changes color in the UI itself and the reduced silhouette has partial coverage along its edges. A NullRHI run omits pixel assertions.
