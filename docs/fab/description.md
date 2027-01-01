# VaCuus on Fab

[Listing](https://www.fab.com/listings/570382ba-6641-43b1-ada9-8fb0259f9a57) / [Short link](https://fab.com/s/6571fd1716eb)

## Publisher settings for 2.7.0

Use [the Material Lab card](gallery/card-materials.png) immediately after the main HUD image and [the Prism capture](../../site/public/features/prism.webp) beside the glass example. [Material Lab video](https://vacuus.ufna.dev/northbound/lab.mp4) runs for 30 seconds and has no audio.

Keep the existing listing and its installation path. Choose Standard, with Personal and Professional both set to free. Confirm both price tiers after review. Keep the included MIT notice and third-party licenses in each source package. Claims about Fab availability should match the public listing.

## Short description

Build Unreal HUDs in HTML and CSS. Animate native UI materials from gameplay, preview screens with your agent and test them in Unreal.

## Long description

Give a shield, a loot frame or a hologram its own Unreal material. Reference it by name in your stylesheet and drive its power and colour from game data. One material can also filter an entire group of controls or the scene behind a panel. See six animated examples in [Material Lab](https://vacuus.ufna.dev/#materials).

VaCuus renders your game's interface on a dedicated UI thread. Write RML and RCSS in your editor, save a change and see it in play. Display a screen through UMG or put it on a surface in the world.

Try **Northbound Expedition** in a WebGPU browser on desktop or mobile. Select a scout, craft a beacon and cross a valley. This interactive Unreal Engine 5.9 demo showcases the plugin.

- Register UI materials in a Style Set, expose parameters to scripts and let your agent discover them over MCP. Preview uses local presets. Unreal renders the actual graphs.
- Bind Blueprint or C++ properties to UI controls. Use JavaScript or TypeScript with Preact for richer behavior.
- Build responsive layouts with Grid and Flexbox, animate transitions and render SVG and Lottie assets.
- Connect mouse, keyboard, touch and controller input. Test focus paths and replay interactions with the standalone Preview tool.
- Bring your coding agent into the loop with text sources, diagnostics and screenshot checks.

The original VaCuus code is available under MIT, including commercial use. Fab downloads are subject to Fab terms. Third-party components retain their own licenses. The plugin needs no key or activation.

## Technical information

- Supported engines include Unreal Engine 5.6 through 5.9. The WebGPU sample requires UE 5.9 with Wasm support.
- Development platforms include Windows, macOS and Linux. Runtime targets also include Android and iOS.
- Runtime modules are VaCuusRml, VaCuus, VaCuusRender and VaCuusJs. VaCuusEditor provides live reload.
- The package includes source, test fixtures and examples. Preview and the CommonUI, GAS and MVVM companions are separate optional downloads.
- RML and RCSS use RmlUi syntax. See the [property matrix](https://vacuus.ufna.dev/docs/rcss-matrix) for the exact subset.
- [Documentation](https://vacuus.ufna.dev/docs/setup) / [Playable demo](https://vacuus.ufna.dev/play/) / [Issues](https://github.com/ufna/VaCuus/issues)

## Changelog

2.7.0 adds button animations, layered panels and Blueprint controls for attaching effects to world-space UI. Try [Gear Relay](https://vacuus.ufna.dev/docs/advanced-game-ui#gear-relay) in the editor. It also fixes SVG rendering when multiple views share the same artwork.

2.6.1 fixes a UE 5.8 editor crash when creating a UI bundle and resolves Windows compilation errors in Aurora Vault. The bundle command now defaults to /Game/Bundles/MyUIBundle and leaves existing assets untouched.

2.6.0 adds independently lit 3D previews and Niagara refraction across the model, UI and game world. Try Aurora Vault in the UE 5.9 editor. Active previews now follow the game frame rate by default. Set Max Frames Per Second for a lower capture rate.

2.5.1 adds Blueprint constructors for JavaScript arguments, one-channel image masks and depth-based silhouettes. It fixes TSX project setup and source mapping for mixed JavaScript traces.

2.5.0 adds Material Lab, filters for UI groups and live backdrops, bindings for scalar and vector parameters, static brushes and a material catalog shared with Preview.

2.4.1 lets a document read freshly updated model values on its first evaluation. It preserves JavaScript notifications and recording order when a load fails, fixes compilation of Basecamp and Expedition without unity builds or precompiled headers, and adds a volume slider to Expedition.

2.4.0 brings MIT licensing for the original VaCuus software and WebGPU support on Unreal Engine 5.9. Northbound Expedition now adapts to phone screens and lets players rotate the scouts by dragging or swiping. Existing projects can upgrade without changing license keys or activating the plugin.
