# World panels after tonemapping

Enable **After Tonemap** on a VaCuus World Panel when the document should
keep its display colours as camera exposure and lighting change. The default
uses the world material. Both modes use the same document, render target,
pivot, collision and input routing.

```cpp
// Panel is an existing UVaCuusWorldComponent on the game thread.
Panel->SetAfterTonemap(true);
Panel->SetTwoSided(false);
```

Blueprint exposes the same **Set After Tonemap** node. Call
`SetAfterTonemap(false)` to return to the material path. A switch keeps
the current view and its bindings alive.

## Which path draws the panel?

| Situation | Behaviour |
|---|---|
| After Tonemap off | The panel draws with its material, including any override. |
| After Tonemap on, desktop game view with post-processing and tonemapping | The view extension samples the panel texture directly after tonemapping. Material overrides have no effect on this draw. |
| Scene capture, reflection, stereo, mobile feature levels or disabled post-processing | The material draws the panel. |
| A view family was created before the extension registered | The material draws until the family includes the extension. |
| The render target or single-sample depth texture is unavailable during the pass | The renderer leaves the scene unchanged and tries again on the next frame. |

The late pass compares each panel pixel with opaque scene depth. A closer
wall hides the panel. Transparent objects that do not write depth cannot
occlude it. Multiple panels draw back to front by distance from the camera
to their pivots. Intersecting translucent panels can therefore overlap in
the wrong order. Later post-processing passes, such as FXAA, can still
affect the image.

## Reproduce

Run `vacuus.WorldDemo 1024 512 0.15 0.5 m1_hud.rml 1` in a game world
to spawn the demonstration panel. Run `vacuus.WorldDemo` again to remove
it. Repeat with a final `0` for the ordinary material path.

The automation test `VaCuus.Render.World.AfterTonemap` checks the projected
axes and pivot. With a GPU it checks occlusion and premultiplied blending
using a half-resolution depth buffer and a viewport offset inside the output.
