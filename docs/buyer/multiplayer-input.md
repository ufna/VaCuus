# Local multiplayer, touch and VR input

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

Use one **VaCuus Player Screen** per local controller. Each screen owns a VaCuus View with its own document, layout, text field, focus and pointer capture. Both players can open the same document file and change it independently. Ordinary online multiplayer clients only create screens for their own local players.

## Create a screen for each player

1. Enable split screen in the project and create the local players. In each local Player Controller, call **Create Widget**, choose **VaCuus Player Screen** and supply that controller as **Owning Player**. Keep the returned screen on the controller.
2. On the screen, call **Get Surface**. Set **Document** to your UI path, for example `menus/player.rml`. Leave **Restrict Input To Owning Player** enabled. For a passive HUD, turn off **Takes Keyboard Focus**.
3. Call **Add to Player Screen** on the screen. Unreal lays the UI out inside that player's viewport. A full-screen canvas or hardcoded half-window offsets would give the wrong coordinates when the layout changes.
4. For a gamepad menu, call **Set User Focus** on the surface with the same controller. Choose the game's input mode separately. If your game uses CommonUI, let its [screen stack](common-ui.md) manage focus.
5. On close or player removal, call **Remove from Parent** on that player's screen. Return focus to the appropriate widget or game viewport for that user.

If you already have a Widget Blueprint, put **VaCuus View** inside it and follow the same ownership and placement steps. A widget with no owning local player accepts all users. Disable **Restrict Input To Owning Player** for an intentionally shared menu and put that menu on the full viewport. These settings are read when Slate builds the widget. Rebuild the screen if you change its owning player.

### C++

Add `UMG`, `VaCuus` and `VaCuusRender` to your module dependencies. This helper returns a screen you can store in a `UPROPERTY` on the local controller.

```cpp
#include "GameFramework/PlayerController.h"
#include "VaCuusPlayerScreen.h"
#include "VaCuusUMGWidget.h"

UVaCuusPlayerScreen* OpenPlayerMenu(APlayerController* PC)
{
    if (!PC || !PC->IsLocalPlayerController() || !PC->GetLocalPlayer())
        return nullptr;

    auto* Screen = CreateWidget<UVaCuusPlayerScreen>(PC);
    if (!Screen || !Screen->GetSurface())
        return nullptr;

    UVaCuusWidget* Surface = Screen->GetSurface();
    Surface->DocumentPath = TEXT("menus/player.rml");
    if (!Screen->AddToPlayerScreen() || !Surface->GetView())
    {
        Screen->RemoveFromParent();
        return nullptr;
    }
    Surface->SetUserFocus(PC);
    return Screen;
}
```

To bind player data or [input prompts](game-input.md) first, set `Surface->bAutoLoadDocument = false` before adding the screen. Bind to `Surface->GetView()` after adding it, then call `Surface->LoadDocument(Path)`. Pass the same controller to player-specific models and [world markers](markers.md).

With a custom Slate host, create a separate element and view per player. Use `SNew(SVaCuusWidget, View, Element).InputPlayer(Player)` and `Viewport->AddViewportWidgetForPlayer(Player, Widget, ZOrder)`, where `Player` is the matching `ULocalPlayer*`. Pair it with `RemoveViewportWidgetForPlayer`, `Widget->DetachView()` and `Subsystem->DestroyView(View)` on teardown.

## How input is assigned

VaCuus follows Unreal's controller-to-Slate-user mapping. An event from another user cannot type, navigate, press, hover or capture a pointer in this view. The focused player's navigation override leaves other users' Slate navigation alone. Controller reassignment cancels the previous user's gestures and held stick on the next widget tick. Refocus the reassigned controller's menu.

The game decides which devices belong to each Slate user. A single physical mouse or touchscreen may send every event as user zero. Moving a pointer into another pane does not assign that device to its owner. Use separate mapped devices for independent control. Touch IDs combine user and finger, so two users can both hold finger zero. Mobile text entry uses the platform keyboard, which may be shared across the device. Only one on-screen keyboard should be expected at a time.

## Tracked controller rays

For a **VaCuus World Panel**, trace from your controller's world position along its forward direction. Apply the game's reach, occlusion and permission checks to choose the first visible panel. Call **Send Panel Ray** on that component with the world origin, direction, phase and two nonnegative indices. Use a distinct user index per player and a distinct pointer index per hand, such as 0 and 1.

| Phase | When to send it |
| --- | --- |
| Press | On trigger down. Keep the panel only if the call returns true. The ray must hit an interactive region on the front (+X) face. |
| Move | While held, send to the captured panel even if the ray crosses its edge. A lost intersection cancels the contact and returns false. |
| Release | On trigger up, send to the captured panel with the same indices, then forget it. |
| Cancel | On tracking loss, controller removal or interruption. The origin and direction are ignored. |

The component converts the ray to document pixels using its transform, draw size and pivot. Rays use touch gestures, including drag and scroll. They provide no hover before a press. A shared world panel has one document and caret. Use separate panels for private state. The API accepts rays supplied by the game and requires no XR plugin. It does not choose a headset, trace the scene or suppress another input source that sends the same gesture.

## Verify the integration

Run `Automation RunTests VaCuus.Input.Multiplayer` in the Unreal console. These tests use synthetic input and can run with NullRHI.

| Test | What it checks |
| --- | --- |
| `PlayerScreens` | Two controllers, virtual Slate users and UMG surfaces in unequal panes. Simultaneous capture, independent field values, foreign input rejection, focus, navigation restoration and controller remapping. |
| `MobileTouchKeyboard` | Touch in a nonzero user's view, simulated virtual keyboard text, focus loss and return, and late callbacks after remapping or detach. |
| `VRPanelRays` | A rotated, scaled panel with a custom pivot, real document focus, misses, concurrent hands and users, out-of-bounds movement, cancellation and close. |

For a game-level check, launch a single game instance with two local players and two mapped gamepads. Open both menus, hold a direction on one pad and select a different item on the other. Close the first menu while the second is active. The second player should retain their selection and keep navigating. Switch between horizontal and vertical splits and verify both menus fit their new panes.

On your target phone, tap a text field, edit it, switch focus and dismiss the keyboard. Check that the other view stays unchanged. On the target headset, drag beyond a panel edge with one hand while pressing with the other, then interrupt tracking. Verify that only the interrupted contact stops and that restoring tracking starts no click. The automation cases do not verify device drivers, native keyboard presentation, stereo rendering or physical tracking.
