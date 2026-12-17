// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusWorldInputProcessor.h"

#include "VaCuusDefines.h"
#include "VaCuusEngineCompat.h"
#include "VaCuusInputEvent.h"
#include "VaCuusStats.h"
#include "VaCuusView.h"
#include "VaCuusWorldComponent.h"
#include "VaCuusWorldSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Layout/WidgetPath.h"
#include "Widgets/SViewport.h"

// ---------------------------------------------------------------------------
// FVaCuusWorldHitMath
// ---------------------------------------------------------------------------

FVector2D FVaCuusWorldHitMath::LocalHitToWidget(
	const FTransform& ComponentTransform, const FVector& WorldHit, FIntPoint DrawSize, FVector2D Pivot)
{
	// UWidgetComponent::GetLocalHitLocation (WidgetComponent.cpp:2036-2054), plane
	// branch, line for line; the header explains the omitted no-op tail. The scale
	// division inside InverseTransformPosition is also why a world-scaled panel needs
	// no pixel correction: the quad's world size scales with the component, so the
	// local-space hit is back in pixel units regardless of scale.
	const FVector ComponentHitLocation = ComponentTransform.InverseTransformPosition(WorldHit);

	FVector2D OutWidget(-ComponentHitLocation.Y, -ComponentHitLocation.Z);
	OutWidget.X += DrawSize.X * Pivot.X;
	OutWidget.Y += DrawSize.Y * Pivot.Y;
	return OutWidget;
}

bool FVaCuusWorldHitMath::IsFrontFacing(const FVector& ComponentForward, const FVector& ImpactPoint, const FVector& TraceStart)
{
	// WidgetComponent.cpp:186-189: the trace must have arrived AGAINST the quad's +X
	// normal, i.e. from the face the UI is drawn on.
	return FVector::DotProduct(ComponentForward, ImpactPoint - TraceStart) < 0.0f;
}

bool FVaCuusWorldHitMath::RayToWidget(const FTransform& ComponentTransform, const FVector& RayOrigin,
	const FVector& RayDirection, FIntPoint DrawSize, FVector2D Pivot, FVector2D& OutWidget)
{
	// Into component space, where the quad's plane is exactly X = 0 (every proxy
	// vertex, VaCuusWorldComponent.cpp:99-102). InverseTransformVector carries the
	// component's (possibly non-uniform) scale into the direction, so the parameter t
	// below is consistent with the transformed origin.
	const FVector LocalOrigin = ComponentTransform.InverseTransformPosition(RayOrigin);
	const FVector LocalDirection = ComponentTransform.InverseTransformVector(RayDirection);

	if (FMath::IsNearlyZero(LocalDirection.X))
	{
		// Parallel to the plane: no intersection worth inventing.
		return false;
	}

	const double T = -LocalOrigin.X / LocalDirection.X;
	if (T < 0.0)
	{
		// The plane is behind the ray: the camera turned past the panel mid-drag.
		return false;
	}

	const FVector LocalHit = LocalOrigin + LocalDirection * T;
	OutWidget = FVector2D(-LocalHit.Y, -LocalHit.Z);
	OutWidget.X += DrawSize.X * Pivot.X;
	OutWidget.Y += DrawSize.Y * Pivot.Y;
	return true;
}

// ---------------------------------------------------------------------------
// FVaCuusPointerPress
// ---------------------------------------------------------------------------

FVaCuusPointerPress FVaCuusPointerPress::FromEvent(const FPointerEvent& Event)
{
	// Three accessors, no derivation: whatever the event says it is, the press is.
	// GetEffectingButton is the ONE button this event is about, which is what makes a
	// press and its release name the same thing -- as opposed to GetPressedButtons,
	// which is a snapshot of something else entirely (see FVaCuusPointerLatch).
	FVaCuusPointerPress Out;
	Out.UserIndex = Event.GetUserIndex();
	Out.PointerIndex = Event.GetPointerIndex();
	Out.Button = Event.GetEffectingButton();
	return Out;
}

// ---------------------------------------------------------------------------
// Install refcount
// ---------------------------------------------------------------------------

namespace VaCuusWorldInput
{
static int32 GInstallRefCount = 0;
static TSharedPtr<FVaCuusWorldInputProcessor> GProcessor;

/** FInputEvent's five observable modifiers; the same conversion the Slate widget makes (SVaCuusWidget.cpp:708-716). */
static FVaCuusModifierState ToModifiers(const FInputEvent& Event)
{
	FVaCuusModifierState State;
	State.bControlDown = Event.IsControlDown();
	State.bShiftDown = Event.IsShiftDown();
	State.bAltDown = Event.IsAltDown();
	State.bCommandDown = Event.IsCommandDown();
	State.bCapsLock = Event.AreCapsLocked();
	return State;
}

/**
 * The forwarded pointer event, IN THE VOCABULARY OF THE DEVICE THAT PRODUCED IT (bead
 * VaCuus-ujm).
 *
 * WHY THE PROCESSOR HAS TO ASK AT ALL, when the Slate widget gets the question answered for
 * it: IInputProcessor has no touch hook -- its complete surface is IInputProcessor.h:20-53 --
 * and FSlateApplication funnels every touch through the MOUSE processing entry points
 * (ProcessTouchStartedEvent -> ProcessMouseButtonDownEvent, SlateApplication.cpp:6800;
 * ProcessTouchMovedEvent -> ProcessMouseMoveEvent, :6829; ProcessTouchEndedEvent ->
 * ProcessMouseButtonUpEvent, :6858). So a finger arrives at these handlers wearing a mouse's
 * name, and the ONLY thing that distinguishes it is FPointerEvent::IsTouchEvent(). That is
 * the same fact bead VaCuus-61d turned on, from the other end.
 *
 * WHY IT MATTERS: forwarded as a mouse press, a finger reaches RmlUi through
 * ProcessMouseButtonDown, which has no per-finger state and no scroll container -- so a world
 * panel's list could never drag-scroll, however hard the finger pulled. Forwarded as a touch
 * it reaches ProcessTouchStart/Move/End, where all of that lives (Context.cpp:1008-1460).
 *
 * NO DOUBLE-DELIVERY QUESTION HERE, unlike the Slate widget's: a preprocessor is offered each
 * event exactly once, before all routing, and there is no fallback path that re-offers it.
 *
 * THE ONE HONEST GAP, stated rather than papered over: a finger whose press did not resolve
 * onto a panel gets no ProcessTouchStart, and RmlUi's ProcessTouchMove then returns before it
 * does anything -- including before its trailing ProcessPointerMove at :1044 (the early return is Context.cpp:1053-1055). So a
 * finger that misses a panel on the press and crosses onto one mid-drag updates nothing until
 * it lifts. That is the correct outcome for a gesture that began somewhere else; the mouse
 * path differs only because a mouse can hover with no button down at all.
 */
static FVaCuusInputEvent MakeForwardedMove(const FPointerEvent& Event, FIntPoint Pixel)
{
	if (Event.IsTouchEvent())
	{
		return FVaCuusInputEvent::Touch(EVaCuusInputEventKind::TouchMove,
			FVaCuusInputEvent::MakeTouchId(Event.GetUserIndex(), Event.GetPointerIndex()), Pixel, ToModifiers(Event));
	}

	return FVaCuusInputEvent::MouseMove(Pixel, ToModifiers(Event));
}

static FVaCuusInputEvent MakeForwardedPress(const FPointerEvent& Event, FIntPoint Pixel, bool bDown)
{
	if (Event.IsTouchEvent())
	{
		// GetEffectingButton is deliberately not consulted: it is LeftMouseButton for every
		// finger (Events.h:939-940) and RmlUi's touch verbs hard-code button 0 anyway.
		return FVaCuusInputEvent::Touch(bDown ? EVaCuusInputEventKind::TouchStart : EVaCuusInputEventKind::TouchEnd,
			FVaCuusInputEvent::MakeTouchId(Event.GetUserIndex(), Event.GetPointerIndex()), Pixel, ToModifiers(Event));
	}

	return FVaCuusInputEvent::MouseButton(bDown, Pixel, Event.GetEffectingButton(), ToModifiers(Event));
}

/** The FWidget3DHitTester player resolution (WidgetComponent.cpp:171-173): local player 0's controller. */
static APlayerController* ResolvePlayerController(const UGameViewportClient* ViewportClient)
{
	UWorld* World = ViewportClient ? ViewportClient->GetWorld() : nullptr;
	ULocalPlayer* Player = (World && GEngine) ? GEngine->GetLocalPlayerFromControllerId(World, 0) : nullptr;
	return Player ? Player->PlayerController : nullptr;
}
}	 // namespace VaCuusWorldInput

void FVaCuusWorldInputProcessor::AddInstallRef()
{
	check(IsInGameThread());

	if (++VaCuusWorldInput::GInstallRefCount > 1)
	{
		return;
	}

	if (!FSlateApplication::IsInitialized())
	{
		// Dedicated server or commandlet: the refcount still pairs (so a later
		// release stays balanced) but there is no input pipeline to join.
		return;
	}

	VaCuusWorldInput::GProcessor = MakeShared<FVaCuusWorldInputProcessor>();

	// PreGame: after the Engine/Editor buckets so PIE editor shortcuts stay ahead of
	// us, before the Game bucket (SlateApplication.h:189-208 -- ascending order is
	// earlier evaluation; the CommonUI shape, CommonUIActionRouterBase.cpp:353-358).
	// Routed through the engine-version seam because the registration-key overload is
	// the newest of 5.8's four (VaCuusEngineCompat.h hotspot 2, M6 spec §2(f)).
	VaCuusCompat::RegisterInputPreProcessor_PreGame(FSlateApplication::Get(), VaCuusWorldInput::GProcessor);

	UE_LOG(LogVaCuus, Log, TEXT("World input processor installed (PreGame; first panel registered)"));
}

void FVaCuusWorldInputProcessor::ReleaseInstallRef()
{
	check(IsInGameThread());

	if (!ensureMsgf(VaCuusWorldInput::GInstallRefCount > 0, TEXT("World input processor ref over-released")))
	{
		return;
	}
	if (--VaCuusWorldInput::GInstallRefCount > 0)
	{
		return;
	}

	if (VaCuusWorldInput::GProcessor.IsValid())
	{
		// The IsInitialized guard: the last panel can unregister during application
		// teardown, after Slate is gone (the precedent's exact guard,
		// CommonUIActionRouterBase.cpp:367-380).
		if (FSlateApplication::IsInitialized())
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(VaCuusWorldInput::GProcessor);
		}
		VaCuusWorldInput::GProcessor.Reset();
		UE_LOG(LogVaCuus, Log, TEXT("World input processor uninstalled (last panel unregistered)"));
	}
}

TSharedPtr<FVaCuusWorldInputProcessor> FVaCuusWorldInputProcessor::Get()
{
	return VaCuusWorldInput::GProcessor;
}

// ---------------------------------------------------------------------------
// The occlusion rule and the trace
// ---------------------------------------------------------------------------

FVaCuusWorldInputProcessor::FEngagement FVaCuusWorldInputProcessor::QueryEngagement(
	FSlateApplication& SlateApp, const FPointerEvent& Event)
{
	FEngagement Out;

	UGameViewportClient* ViewportClient = GEngine ? GEngine->GameViewport : nullptr;
	const TSharedPtr<SViewport> ViewportWidget = ViewportClient ? ViewportClient->GetGameViewportWidget() : nullptr;

	// (b), cached per (frame, position) -- the engine hit tester's key
	// (WidgetComponent.cpp:259-279). One hit-grid lookup when it misses; Slate's own
	// router repeats the identical query right after us either way.
	const FVector2D ScreenPos = Event.GetScreenSpacePosition();
	bool bTerminatesAtViewport = false;
	if (ViewportWidget.IsValid())
	{
		if (GFrameNumber != CachedPathFrame || CachedPathScreenPos != ScreenPos)
		{
			CachedPathFrame = GFrameNumber;
			CachedPathScreenPos = ScreenPos;

			const FWidgetPath Path = SlateApp.LocateWindowUnderMouse(
				ScreenPos, SlateApp.GetInteractiveTopLevelWindows(), /*bIgnoreEnabledStatus=*/false, Event.GetUserIndex());

			// DEEPEST-equals, not contains -- the header's argument: UMG-in-viewport
			// widgets are INSIDE the SViewport subtree, so containment would engage
			// under an overlaying button.
			bCachedPathTerminatesAtViewport = Path.IsValid() && &Path.GetLastWidget().Get() == ViewportWidget.Get();
			CachedViewportGeometry = bCachedPathTerminatesAtViewport ? Path.Widgets.Last().Geometry : FGeometry();
		}
		bTerminatesAtViewport = bCachedPathTerminatesAtViewport;
	}

	// (a) is deliberately OUTSIDE the cache: capture changes between events inside
	// one frame (the down we decline is what lets a widget take it).
	if (!ShouldEngage(SlateApp.HasAnyMouseCaptor(), bTerminatesAtViewport))
	{
		return Out;
	}

	Out.bEngaged = true;
	Out.ViewportGeometry = CachedViewportGeometry;
	Out.ViewportClient = ViewportClient;
	return Out;
}

FVaCuusWorldInputProcessor::FPanelHit FVaCuusWorldInputProcessor::ResolvePanelHit(
	const FEngagement& Engagement, const FPointerEvent& Event, bool bForceRetrace)
{
	FPanelHit Out;

	APlayerController* PlayerController = VaCuusWorldInput::ResolvePlayerController(Engagement.ViewportClient);
	if (PlayerController == nullptr)
	{
		return Out;
	}

	// Desktop -> viewport render pixels: AbsoluteToLocal then * Scale, against the
	// geometry the located path carried -- the FWidget3DHitTester conversion
	// (WidgetComponent.cpp:175).
	const FVector2D ScreenPos = Event.GetScreenSpacePosition();
	const FVector2D ViewportPos =
		FVector2D(Engagement.ViewportGeometry.AbsoluteToLocal(ScreenPos)) * Engagement.ViewportGeometry.Scale;

	// The trace, (frame, position)-cached like the engine's
	// (GetHitResultAtScreenPositionAndCache, WidgetComponent.cpp:259-279); button
	// events pass bForceRetrace and refuse the cache -- WS-STALE-RAY, priced in the
	// header. ECC_Visibility is the FWidget3DHitTester channel (:270): profile "UI"
	// blocks exactly it (BaseEngine.ini:3120), and anything else that blocks
	// Visibility occludes a panel by being hit first, which is the wanted semantics.
	if (bForceRetrace || GFrameNumber != CachedTraceFrame || CachedTraceScreenPos != ScreenPos)
	{
		CachedTraceFrame = GFrameNumber;
		CachedTraceScreenPos = ScreenPos;
		bCachedTraceHasHit =
			PlayerController->GetHitResultAtScreenPosition(ViewportPos, ECC_Visibility, /*bTraceComplex=*/true, CachedTraceHit);
	}

	if (!bCachedTraceHasHit)
	{
		return Out;
	}

	UPrimitiveComponent* HitComponent = CachedTraceHit.Component.Get();
	UWorld* World = Engagement.ViewportClient ? Engagement.ViewportClient->GetWorld() : nullptr;
	UVaCuusWorldSubsystem* Roster = World ? World->GetSubsystem<UVaCuusWorldSubsystem>() : nullptr;
	if (HitComponent == nullptr || Roster == nullptr)
	{
		return Out;
	}

	// Roster membership decides "is this a VaCuus panel", THEN the cast narrows the
	// type -- the roster is typed UPrimitiveComponent by module layering and the
	// render side casts (VaCuusWorldSubsystem.h:20-24).
	const bool bInRoster = Roster->GetWorldComponents().ContainsByPredicate(
		[HitComponent](const TWeakObjectPtr<UPrimitiveComponent>& Entry) { return Entry.Get() == HitComponent; });
	UVaCuusWorldComponent* Panel = bInRoster ? Cast<UVaCuusWorldComponent>(HitComponent) : nullptr;
	if (Panel == nullptr || Panel->GetView() == nullptr || Panel->GetPanelUpdateRate() < 0)
	{
		return Out;
	}

	if (!FVaCuusWorldHitMath::IsFrontFacing(Panel->GetForwardVector(), CachedTraceHit.ImpactPoint, CachedTraceHit.TraceStart))
	{
		return Out;
	}

	const FVector2D Widget = FVaCuusWorldHitMath::LocalHitToWidget(
		Panel->GetComponentTransform(), CachedTraceHit.ImpactPoint, Panel->GetCurrentDrawSize(), Panel->Pivot);

	Panel->RequestPanelFrame();
	Out.Component = Panel;
	Out.Pixel = FVaCuusWorldHitMath::WidgetToPixel(Widget);
	return Out;
}

bool FVaCuusWorldInputProcessor::ResolveLatchedPixel(
	const FPointerEvent& Event, UVaCuusWorldComponent* Panel, FIntPoint& OutPixel)
{
	UGameViewportClient* ViewportClient = GEngine ? GEngine->GameViewport : nullptr;
	const TSharedPtr<SViewport> ViewportWidget = ViewportClient ? ViewportClient->GetGameViewportWidget() : nullptr;
	APlayerController* PlayerController = VaCuusWorldInput::ResolvePlayerController(ViewportClient);
	if (!ViewportWidget.IsValid() || PlayerController == nullptr)
	{
		return false;
	}

	// While latched the cursor may be over ANY widget (that is what the latch is
	// for), so there is no located path to take geometry from; the viewport's
	// persistent cached geometry from its last paint serves instead.
	const FGeometry Geometry = ViewportWidget->GetCachedGeometry();
	const FVector2D ViewportPos = FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) * Geometry.Scale;

	// A fresh trace first: exact while the ray still crosses the panel's box, and it
	// keeps the latched release on WS-STALE-RAY's fresh-geometry footing.
	FHitResult Hit;
	if (PlayerController->GetHitResultAtScreenPosition(ViewportPos, ECC_Visibility, /*bTraceComplex=*/true, Hit) &&
		Hit.Component.Get() == Panel &&
		FVaCuusWorldHitMath::IsFrontFacing(Panel->GetForwardVector(), Hit.ImpactPoint, Hit.TraceStart))
	{
		OutPixel = FVaCuusWorldHitMath::WidgetToPixel(FVaCuusWorldHitMath::LocalHitToWidget(
			Panel->GetComponentTransform(), Hit.ImpactPoint, Panel->GetCurrentDrawSize(), Panel->Pivot));
		return true;
	}

	// Off the quad (or something now occludes it): project the ray onto the panel's
	// own unbounded plane -- the capture analog the header argues for.
	FVector RayOrigin, RayDirection;
	if (!PlayerController->DeprojectScreenPositionToWorld(ViewportPos.X, ViewportPos.Y, RayOrigin, RayDirection))
	{
		return false;
	}

	FVector2D Widget;
	if (!FVaCuusWorldHitMath::RayToWidget(
			Panel->GetComponentTransform(), RayOrigin, RayDirection, Panel->GetCurrentDrawSize(), Panel->Pivot, Widget))
	{
		return false;
	}

	OutPixel = FVaCuusWorldHitMath::WidgetToPixel(Widget);
	return true;
}

void FVaCuusWorldInputProcessor::SendLeaveIfHovering(const UVaCuusWorldComponent* ExceptFor)
{
	UVaCuusWorldComponent* Panel = HoveredPanel.Get();
	if (Panel == nullptr)
	{
		HoveredPanel = nullptr;
		return;
	}
	if (Panel == ExceptFor)
	{
		return;
	}

	// Mandatory, or `:hover` sticks forever -- the widget's OnMouseLeave contract
	// (SVaCuusWidget.cpp:1309-1321; Context.cpp:914-921). The next MouseMove re-arms
	// the context on its own.
	if (UVaCuusView* View = Panel->GetView())
	{
		View->SendInput(FVaCuusInputEvent::MouseLeave());
		Panel->RequestPanelFrame();
		++NumLeavesSent;
	}
	HoveredPanel = nullptr;
}

// ---------------------------------------------------------------------------
// IInputProcessor handlers
// ---------------------------------------------------------------------------

bool FVaCuusWorldInputProcessor::HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	check(IsInGameThread());

	// The same per-EVENT budget scope as the Slate widget's handlers (SVaCuusWidget
	// .cpp:404-415's argument): the path query, the trace and the enqueue are all
	// game-thread input cost the M2 budget line is stated against.
	VACUUS_PERF_SCOPE(Input);

	if (Latch.IsHeld())
	{
		UVaCuusWorldComponent* Panel = Latch.GetPanel();
		if (Panel != nullptr && Panel->GetView() != nullptr)
		{
			FIntPoint Pixel;
			if (ResolveLatchedPixel(MouseEvent, Panel, Pixel))
			{
				Panel->RequestPanelFrame();
				Panel->GetView()->SendInput(VaCuusWorldInput::MakeForwardedMove(MouseEvent, Pixel));
			}
			// Consumed regardless of coverage while latched -- the widget's capture
			// rule (SVaCuusWidget.cpp:880-885): a drag that started on a scrollbar
			// keeps being ours after the pointer wanders off it.
			++NumConsumed;
			return true;
		}
		// The panel died mid-drag (level streaming, Destroy): nothing to release to.
		Latch.Drop();
	}

	const FEngagement Engagement = QueryEngagement(SlateApp, MouseEvent);
	if (!Engagement.bEngaged)
	{
		SendLeaveIfHovering();
		++NumDeferredToSlate;
		return false;
	}

	const FPanelHit Hit = ResolvePanelHit(Engagement, MouseEvent, /*bForceRetrace=*/false);
	if (Hit.Component == nullptr)
	{
		SendLeaveIfHovering();
		++NumPassedToGame;
		return false;
	}

	// Crossing directly from one panel to another leaves the old one first.
	SendLeaveIfHovering(Hit.Component);
	HoveredPanel = Hit.Component;

	UVaCuusView* View = Hit.Component->GetView();
	View->SendInput(VaCuusWorldInput::MakeForwardedMove(MouseEvent, Hit.Pixel));

	if (View->GetSnapshot().Contains(Hit.Pixel))
	{
		++NumConsumed;
		return true;
	}
	++NumPassedToGame;
	return false;
}

bool FVaCuusWorldInputProcessor::HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	check(IsInGameThread());
	VACUUS_PERF_SCOPE(Input);

	if (Latch.IsHeld())
	{
		UVaCuusWorldComponent* Panel = Latch.GetPanel();
		if (Panel != nullptr && Panel->GetView() != nullptr)
		{
			// A second button (or a second finger) pressed mid-drag is part of the
			// gesture: forwarded, consumed, and RECORDED -- the latch runs until every
			// press it recorded has come back up, so a press it never saw would be a
			// release it could never account for.
			Latch.NotePress(Panel, FVaCuusPointerPress::FromEvent(MouseEvent));

			FIntPoint Pixel;
			if (ResolveLatchedPixel(MouseEvent, Panel, Pixel))
			{
				Panel->RequestPanelFrame();
				Panel->GetView()->SendInput(VaCuusWorldInput::MakeForwardedPress(MouseEvent, Pixel, /*bDown=*/true));
			}
			++NumConsumed;
			return true;
		}
		Latch.Drop();
	}

	const FEngagement Engagement = QueryEngagement(SlateApp, MouseEvent);
	if (!Engagement.bEngaged)
	{
		++NumDeferredToSlate;
		return false;
	}

	// WS-STALE-RAY: a press re-traces rather than reusing the frame's cached move
	// hit; the fresh pixel reaches RmlUi's hover before the press because the UI
	// dispatcher replays a move at the event's own position first
	// (VaCuusUIThread.cpp:153-172).
	const FPanelHit Hit = ResolvePanelHit(Engagement, MouseEvent, /*bForceRetrace=*/true);
	if (Hit.Component == nullptr)
	{
		++NumPassedToGame;
		return false;
	}

	SendLeaveIfHovering(Hit.Component);
	HoveredPanel = Hit.Component;

	// Sent BEFORE the verdict -- the widget's own order (SVaCuusWidget.cpp:895-900):
	// RmlUi sees the press either way (it may close a dropdown); coverage only
	// decides whether the game ALSO hears it.
	UVaCuusView* View = Hit.Component->GetView();
	View->SendInput(VaCuusWorldInput::MakeForwardedPress(MouseEvent, Hit.Pixel, /*bDown=*/true));

	if (View->GetSnapshot().Contains(Hit.Pixel))
	{
		// The latch engages on the FIRST consumed press and ends when that press (and
		// any that joined it) comes back up -- the widget's capture idiom without
		// Slate capture (there is nothing routed to capture: we consumed pre-routing).
		Latch.NotePress(Hit.Component, FVaCuusPointerPress::FromEvent(MouseEvent));
		++NumConsumed;
		return true;
	}
	++NumPassedToGame;
	return false;
}

bool FVaCuusWorldInputProcessor::HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	check(IsInGameThread());
	VACUUS_PERF_SCOPE(Input);

	if (Latch.IsHeld())
	{
		UVaCuusWorldComponent* Panel = Latch.GetPanel();
		if (Panel != nullptr && Panel->GetView() != nullptr)
		{
			FIntPoint Pixel;
			if (ResolveLatchedPixel(MouseEvent, Panel, Pixel))
			{
				Panel->RequestPanelFrame();
				Panel->GetView()->SendInput(VaCuusWorldInput::MakeForwardedPress(MouseEvent, Pixel, /*bDown=*/false));
			}
		}

		// THE RELEASE. This event names exactly one press -- its own -- and the latch
		// ends when the last press it recorded is gone. Nothing here reads the event's
		// button SET, which is the bug this replaced: a touch up carries a constant
		// {LeftMouseButton} and could never satisfy IsEmpty() (bead VaCuus-61d; the
		// engine lines are cited on FVaCuusPointerLatch).
		//
		// A two-button mouse drag still survives releasing one button, because the
		// OTHER button's press is still in the set -- the property the old predicate
		// was reaching for, now held by construction rather than by the caller's
		// bookkeeping happening to be in the right order.
		Latch.NoteRelease(FVaCuusPointerPress::FromEvent(MouseEvent));

		// The press was ours, so its release must be too.
		++NumConsumed;
		return true;
	}

	const FEngagement Engagement = QueryEngagement(SlateApp, MouseEvent);
	if (!Engagement.bEngaged)
	{
		++NumDeferredToSlate;
		return false;
	}

	const FPanelHit Hit = ResolvePanelHit(Engagement, MouseEvent, /*bForceRetrace=*/true);
	if (Hit.Component == nullptr)
	{
		++NumPassedToGame;
		return false;
	}

	SendLeaveIfHovering(Hit.Component);
	HoveredPanel = Hit.Component;

	// An unlatched up means the press was not ours (it passed through, or predates
	// the processor). Forwarded, and consumed only on coverage -- the widget's
	// no-capture rule (SVaCuusWidget.cpp:1106-1113): swallowing a release whose press
	// the game heard would leave the game holding a button down forever.
	UVaCuusView* View = Hit.Component->GetView();
	View->SendInput(VaCuusWorldInput::MakeForwardedPress(MouseEvent, Hit.Pixel, /*bDown=*/false));

	if (View->GetSnapshot().Contains(Hit.Pixel))
	{
		++NumConsumed;
		return true;
	}
	++NumPassedToGame;
	return false;
}

bool FVaCuusWorldInputProcessor::HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent)
{
	// Slate delivers the SECOND press of a double-click as this event whenever no
	// widget holds capture (SlateApplication.cpp:6046-6050 rewrites it into a down
	// only for a captor) -- and this processor never holds Slate capture. Forwarded
	// as a plain press: RmlUi synthesises its own `dblclick` from consecutive
	// presses, so it needs the press, not a special event -- the widget's argument
	// verbatim (SVaCuusWidget.cpp:1116-1128).
	return HandleMouseButtonDownEvent(SlateApp, MouseEvent);
}

bool FVaCuusWorldInputProcessor::HandleMouseWheelOrGestureEvent(
	FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent)
{
	check(IsInGameThread());
	VACUUS_PERF_SCOPE(Input);

	// Gesture halves with no wheel motion (trackpad pans arrive here with the
	// gesture pointer set, slate-input.md:227) are not v1's problem: the screen
	// widget never sees them either (SWidget has no gesture hook it overrides).
	if (FMath::IsNearlyZero(InWheelEvent.GetWheelDelta()))
	{
		return Latch.IsHeld();
	}

	if (Latch.IsHeld())
	{
		UVaCuusWorldComponent* Panel = Latch.GetPanel();
		if (Panel != nullptr && Panel->GetView() != nullptr)
		{
			FIntPoint Pixel;
			if (ResolveLatchedPixel(InWheelEvent, Panel, Pixel))
			{
				Panel->RequestPanelFrame();
				Panel->GetView()->SendInput(FVaCuusInputEvent::MouseWheel(
					Pixel, InWheelEvent.GetWheelDelta(), VaCuusWorldInput::ToModifiers(InWheelEvent)));
			}
			++NumConsumed;
			return true;
		}
		Latch.Drop();
	}

	const FEngagement Engagement = QueryEngagement(SlateApp, InWheelEvent);
	if (!Engagement.bEngaged)
	{
		++NumDeferredToSlate;
		return false;
	}

	const FPanelHit Hit = ResolvePanelHit(Engagement, InWheelEvent, /*bForceRetrace=*/false);
	if (Hit.Component == nullptr)
	{
		++NumPassedToGame;
		return false;
	}

	SendLeaveIfHovering(Hit.Component);
	HoveredPanel = Hit.Component;

	// UE's sign and unit carried through unchanged; the flip to RmlUi's convention
	// happens at dispatch (VaCuusUIThread.cpp:175-192). Consume on coverage, not on
	// "is anything scrollable" -- the widget's wheel rule and its stated visible
	// consequence (SVaCuusWidget.cpp:1139-1151).
	UVaCuusView* View = Hit.Component->GetView();
	View->SendInput(FVaCuusInputEvent::MouseWheel(
		Hit.Pixel, InWheelEvent.GetWheelDelta(), VaCuusWorldInput::ToModifiers(InWheelEvent)));

	if (View->GetSnapshot().Contains(Hit.Pixel))
	{
		++NumConsumed;
		return true;
	}
	++NumPassedToGame;
	return false;
}
