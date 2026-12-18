# VaCuus on Fab

[Listing](https://www.fab.com/listings/570382ba-6641-43b1-ada9-8fb0259f9a57) / [Short link](https://fab.com/s/6571fd1716eb)

## Publisher settings for 2.4.1

Keep the existing listing and its installation path. Choose Standard, with Personal and Professional both set to free. Confirm both price tiers after review. Keep the included MIT notice and third-party licenses in each source package. Claims about Fab availability should match the public listing.

## Short description

Build Unreal Engine menus and HUDs in HTML and CSS. Edit live, connect gameplay data and preview screens outside Unreal. Free for commercial use.

## Long description

VaCuus renders your game's interface on a dedicated UI thread. Write RML and RCSS in your editor, save a change and see it in play. Display a screen through UMG or put it on a surface in the world.

Try **Northbound Expedition** in a WebGPU browser on desktop or mobile. Select a scout, craft a beacon and cross a valley. This interactive Unreal Engine 5.9 demo showcases the plugin.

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

2.4.1 lets a document read freshly updated model values on its first evaluation. It preserves JavaScript notifications and recording order when a load fails, fixes compilation of Basecamp and Expedition without unity builds or precompiled headers, and adds a volume slider to Expedition.

2.4.0 brings MIT licensing for the original VaCuus software and WebGPU support on Unreal Engine 5.9. Northbound Expedition now adapts to phone screens and lets players rotate the scouts by dragging or swiping. Existing projects can upgrade without changing license keys or activating the plugin.
