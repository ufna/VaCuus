# Push VaCuus documents onto a CommonUI stack

Use the optional **VaCuus CommonUI** plugin when your game already switches screens with `UCommonActivatableWidgetStack`. A document and a regular `UCommonActivatableWidget` can share the same stack. For example, a native confirmation dialog can cover an RML inventory and then return to the same inventory view.

For a HUD or a panel inside an existing UMG screen, keep using `UVaCuusWidget`. The main VaCuus plugin has no CommonUI dependency.

## Install from source

1. Download the [CommonUI source ZIP for VaCuus 2.4.1](https://github.com/ufna/VaCuus/releases/download/v2.4.1/VaCuus-2.4.1-CommonUI.zip) and extract `VaCuusCommonUI/` into your C++ project's `Plugins/` directory. For a Git checkout, copy [Integrations/VaCuusCommonUI](https://github.com/ufna/VaCuus/tree/v2.4.1/Integrations/VaCuusCommonUI) there. Keep it alongside `Plugins/VaCuus`. Unreal stops looking for plugins beneath an existing plugin descriptor. The companion ships separately from the Fab package.
2. Enable **Common UI**, **VaCuus** and **VaCuus CommonUI** in the project and rebuild its editor target. The companion defaults to disabled.
3. Keep your project's CommonUI viewport client and Back action. If setting up CommonUI for the first time, select `CommonGameViewportClient` or a subclass as the Game Viewport Client Class. Set **Common Input Settings** to use an input data class with a default Back action. For Enhanced Input, enable CommonUI's Enhanced Input support, assign the enhanced Back action and supply its mapping context.
4. Put the stack in the local player's root widget. Use that player's controller as the owning player when creating the root. Push after the stack has been constructed.

The viewport setting in `DefaultEngine.ini` for the standard client is

```ini
[/Script/Engine.Engine]
GameViewportClientClassName=/Script/CommonUI.CommonGameViewportClient
```

## Push and close

In Blueprints call **Push VaCuus Document** with the stack and a VFS path relative to `Content/DevUI`. Leave **Screen Class** empty for the built-in screen. For an existing C++ menu, add `VaCuusCommonUI`, `VaCuus`, `CommonUI` and `UMG` to the calling module's dependencies.

```cpp
#include "VaCuusActivatableScreen.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

UVaCuusActivatableScreen* OpenInventory(UCommonActivatableWidgetStack* Stack)
{
    return UVaCuusActivatableScreen::PushDocument(Stack, TEXT("Menus/inventory.rml"));
}
```

The example expects `Content/DevUI/Menus/inventory.rml`. A null return means the screen could not be pushed. A successful push starts an asynchronous load on activation. Subscribe to `UVaCuusView::OnLoadCompleted` in C++ to handle a missing or invalid document.

For per-screen data, derive from `UVaCuusActivatableScreen` and pass that class to **Push VaCuus Document**. Leave the widget tree empty so the screen can create its own VaCuus View. Keep **Auto Activate** off. Use **Prepare VaCuus View** to create models and bind events before the first load. The C++ override is `PrepareVaCuusView_Implementation(UVaCuusView* View)`. Preparation runs once per view, including when Slate rebuilds it.

For an in-document close button, emit `vacuus.emit("close", {})` from its script. Bind the view's **On Js Event** in **Prepare VaCuus View**, check the event name and call **Request Back** on the screen. This calls the same handler as the CommonUI action. By default it deactivates the top screen, which pops it. Override **On Handle Back Action** and return true to handle a confirmation step yourself.

## Focus and overlapping screens

| Situation | Behavior |
| --- | --- |
| The screen becomes active | CommonUI receives the document surface as its desired focus target. The default input config requests Menu mode without viewport mouse capture. Override **Get Desired Input Config** or enable **Inherit Input Config** to use the enclosing screen's policy. |
| A form field has focus | The surface lets Back key presses and releases bubble to the viewport. It leaves them out of the document input queue. CommonUI owns the binding and decides which active screen receives it. |
| A second screen covers the first | The lower surface disables input, releases its own pointer captures and gives up only its own users' focus. The outgoing texture remains available during the switch. The document hides once the stack changes its displayed widget. |
| The top screen closes | The original view and models survive. The screen shows its document and offers the same surface for focus without loading the file again. A late **Request Back** on an inactive screen returns false. |
| A screen is removed | CommonUI can retain its Slate tree for one frame for hit testing. The UMG surface retires its view when Slate releases the tree. Each **Push VaCuus Document** creates a fresh screen, even for a pop and push within one frame. |

Use **Additional Common UI Keys** for project shortcuts that must pass through a focused document. Back keys are read on activation from the project's Enhanced Input mappings or its legacy Back row for keyboard and the current gamepad. Call **Refresh Common UI Keys** after a mapping rebuild or gamepad profile change while the screen is active. The companion also reserves the gamepad right face button and the platform Back key. Escape is already a VaCuus pass-through key.

The screen consumes unhandled pointer presses that reach it. It leaves the global input mode and action mapping lifecycle to CommonUI. For a modal that must block parent actions, use CommonUI's **Is Modal** option. Separate stacks can have active screens at the same time. Configure their priority and action domains in the project. A transparent region in a full-screen menu does not click through to a sibling.

For the standard **Push Widget** node, set **Document** on a screen subclass. That path uses CommonUI's normal widget pool. It hides the document on deactivation because it lacks the explicit stack reference used to defer hiding during exit animations. Prefer **Push VaCuus Document** for a different file or different model bindings on every push.

## Verification

Run the editor automation test `VaCuus.CommonUI.ActivatableStack` with the companion enabled. It constructs a real stack with instant transitions, focuses an RML element, checks Back at the Slate boundary, invokes the CommonUI Back handler and verifies cover, restore, a same-frame push, a native overlay and view cleanup.

The standalone test has no local player. It checks the desired focus target and the Back handler separately. To verify the game's own viewport routing, push two screens in Play mode, focus a field and press the mapped Back button. Only the top screen should close. Repeat with a native dialog and the project's transition duration. In split-screen, verify that the other player's focus stays on their own screen.

The automation test passed on UE 5.9. Coverage for UE 5.6.1, 5.7.4 and 5.8.1 is limited to source API review. UE 5.6 uses the legacy virtual Back key. UE 5.7 and newer resolve the virtual gamepad key. Legacy input rows expose extra keys through `GetAllKeys()` starting in UE 5.8.
