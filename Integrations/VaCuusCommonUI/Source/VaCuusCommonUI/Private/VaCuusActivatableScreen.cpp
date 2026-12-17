// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusActivatableScreen.h"

#include "Blueprint/WidgetTree.h"
#include "CommonInputModeTypes.h"
#include "CommonInputSettings.h"
#include "CommonInputSubsystem.h"
#include "CommonUITypes.h"
#include "Engine/EngineBaseTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Application/SlateUser.h"
#include "ICommonInputModule.h"
#include "Misc/EngineVersionComparison.h"
#include "SVaCuusWidget.h"
#include "VaCuusUMGWidget.h"
#include "VaCuusView.h"
#include "Widgets/CommonActivatableWidgetContainer.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(VaCuusActivatableScreen)

namespace
{
TSharedPtr<SVaCuusWidget> GetSlateSurface(UVaCuusWidget* Surface)
{
	// A failed build returns a spacer instead (VaCuusUMGWidget.cpp:53-90).
	const TSharedPtr<SWidget> Slate = Surface ? Surface->GetCachedWidget() : nullptr;
	if (Slate && Slate->GetType() == FName(TEXT("SVaCuusWidget")))
	{
		return StaticCastSharedPtr<SVaCuusWidget>(Slate);
	}
	return nullptr;
}

void ReleaseSurfaceInput(const TSharedRef<SVaCuusWidget>& SlateSurface)
{
	SlateSurface->ReleaseOwnPointerCapture(TEXT("VaCuus screen deactivated"));
	if (!FSlateApplication::IsInitialized())
	{
		return;
	}

	// A covered widget stays alive. Give its users a valid key path while the next
	// screen animates in, without resetting another player's focus (SVaCuusWidget.cpp:1903-1939).
	FSlateApplication& Slate = FSlateApplication::Get();
	TArray<int32, TInlineAllocator<4>> Users;
	Slate.ForEachUser([&](FSlateUser& User)
	{
		if (User.GetFocusedWidget().Get() == &SlateSurface.Get())
		{
			Users.Add(User.GetUserIndex());
		}
	}, true);
	for (int32 Index : Users)
	{
		if (Slate.GetGameViewport().IsValid())
		{
			Slate.SetUserFocusToGameViewport(Index, EFocusCause::SetDirectly);
		}
		else
		{
			Slate.ClearUserFocus(Index, EFocusCause::SetDirectly);
		}
	}
}

void AppendBackKeys(const ULocalPlayer* Player, TArray<FKey>& Keys)
{
	// Follow the same choice of input source as CommonActivatableWidget.cpp:38-54.
	const UCommonInputSettings& Settings = ICommonInputModule::GetSettings();
	if (CommonUI::IsEnhancedInputSupportEnabled() && Settings.GetEnhancedInputBackAction())
	{
		CommonUI::GetEnhancedInputActionKeys(Player, Settings.GetEnhancedInputBackAction(), Keys);
		return;
	}

	const FDataTableRowHandle Row = Settings.GetDefaultBackAction();
	if (!Row.IsNull())
	{
		if (const FCommonInputActionDataBase* Data = CommonUI::GetInputActionData(Row))
		{
			const UCommonInputSubsystem* Input = UCommonInputSubsystem::Get(Player);
			const FName Pad = Input ? Input->GetCurrentGamepadName() : NAME_None;
			for (ECommonInputType Type : {ECommonInputType::MouseAndKeyboard, ECommonInputType::Gamepad})
			{
				const FCommonInputTypeInfo& Binding = Data->GetInputTypeInfo(Type, Pad);
#if UE_VERSION_OLDER_THAN(5, 8, 0)
				Keys.Add(Binding.GetKey());
#else
				Keys.Append(Binding.GetAllKeys());
#endif
			}
		}
	}
}
}

UVaCuusActivatableScreen::UVaCuusActivatableScreen(const FObjectInitializer& Initializer)
	: Super(Initializer)
{
	bIsBackHandler = true;
	SetConsumePointerInput(true);
}

UVaCuusActivatableScreen* UVaCuusActivatableScreen::PushDocument(UCommonActivatableWidgetStack* Stack,
	const FString& DocumentPath, TSubclassOf<UVaCuusActivatableScreen> ScreenClass)
{
	// Before RebuildWidget the stack records a list entry but never creates a slot
	// for it (CommonActivatableWidgetContainer.cpp:368-376).
	if (!IsValid(Stack) || !Stack->GetCachedWidget() || !Stack->GetTypedOuter<UUserWidget>() || DocumentPath.IsEmpty())
	{
		return nullptr;
	}
	if (!ScreenClass)
	{
		ScreenClass = StaticClass();
	}
	if (ScreenClass->HasAnyClassFlags(CLASS_Abstract))
	{
		return nullptr;
	}

	// The pool can hand out the previous instance while the hit-test grid still
	// holds its Slate tree (CommonActivatableWidgetContainer.cpp:243-262). A fresh
	// instance keeps even same-frame pushes isolated from the old view's models.
	UVaCuusActivatableScreen* Screen = CreateWidget<UVaCuusActivatableScreen>(Stack, ScreenClass);
	if (Screen)
	{
		Screen->Document = DocumentPath;
		Screen->OwningStack = Stack;
		Stack->AddWidgetInstance(*Screen);
	}
	return Screen;
}

TSharedRef<SWidget> UVaCuusActivatableScreen::RebuildWidget()
{
	if (!WidgetTree)
	{
		Initialize();
	}
	if (!WidgetTree->RootWidget)
	{
		WidgetTree->RootWidget = WidgetTree->ConstructWidget<UVaCuusWidget>(UVaCuusWidget::StaticClass(), TEXT("VaCuusSurface"));
	}
	Surface = Cast<UVaCuusWidget>(WidgetTree->RootWidget);
	if (ensureMsgf(Surface, TEXT("A VaCuus activatable screen needs an empty widget tree or a VaCuus View as root.")))
	{
		Surface->bAutoLoadDocument = false;
		Surface->bTakesKeyboardFocus = true;
		Surface->SetIsEnabled(false);
		Surface->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	// A playerless stack never runs CommonInputSubsystem.cpp:192-200. The
	// inherited Back registration still reads input data in NativeConstruct
	// (CommonActivatableWidget.cpp:38-54, CommonInputSettings.cpp:126-128).
	if (!IsDesignTime() && bIsBackHandler && !GetOwningLocalPlayer())
	{
		ICommonInputModule::GetSettings().LoadData();
	}
	InstalledKeys.Reset();
	return Super::RebuildWidget();
}

UVaCuusView* UVaCuusActivatableScreen::GetVaCuusView() const
{
	return Surface ? Surface->GetView() : nullptr;
}

void UVaCuusActivatableScreen::PrepareVaCuusView_Implementation(UVaCuusView* View)
{
}

UWidget* UVaCuusActivatableScreen::NativeGetDesiredFocusTarget() const
{
	if (!IsActivated() || !GetVaCuusView())
	{
		return nullptr;
	}
	return Surface;
}

TOptional<FUIInputConfig> UVaCuusActivatableScreen::GetDesiredInputConfig() const
{
	const TOptional<FUIInputConfig> Override = Super::GetDesiredInputConfig();
	if (Override.IsSet() || bInheritInputConfig)
	{
		return Override;
	}
	return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, false);
}

void UVaCuusActivatableScreen::RefreshCommonUIKeys()
{
	const TSharedPtr<SVaCuusWidget> SlateSurface = GetSlateSurface(Surface);
	if (!SlateSurface || !IsActivated())
	{
		return;
	}

	// Preserve the widget's own pass-through keys, including Escape.
	for (const FKey& Key : InstalledKeys)
	{
		SlateSurface->RemovePassThroughKey(Key);
	}
	InstalledKeys.Reset();
	TArray<FKey> Keys;
	if (bIsBackHandler)
	{
		AppendBackKeys(GetOwningLocalPlayer(), Keys);
		// In the default VaCuus map this sends a document blur and can swallow Back
		// before it reaches the viewport (SVaCuusWidget.cpp:1533-1536,1561-1571).
		Keys.Add(EKeys::Gamepad_FaceButton_Right);
#if UE_VERSION_OLDER_THAN(5, 7, 0)
		Keys.Add(EKeys::Virtual_Back);
#else
		Keys.Add(EKeys::Virtual_Gamepad_Back.GetVirtualKey());
#endif
	}
	Keys.Append(AdditionalCommonUIKeys);
	for (const FKey& Key : Keys)
	{
		if (Key.IsValid() && !SlateSurface->GetPassThroughKeys().Contains(Key))
		{
			SlateSurface->AddPassThroughKey(Key);
			InstalledKeys.Add(Key);
		}
	}
}

void UVaCuusActivatableScreen::NativeOnActivated()
{
	if (UVaCuusView* View = GetVaCuusView())
	{
		Surface->SetIsEnabled(true);
		Surface->SetVisibility(ESlateVisibility::Visible);
		if (PreparedView.Get() != View)
		{
			PreparedView = View;
			PrepareVaCuusView(View);
			if (!Document.IsEmpty())
			{
				Surface->LoadDocument(Document);
			}
		}
		else
		{
			View->SetVisible(true);
		}
	}

	// CommonUI applies the screen's mapping context in Super (CommonActivatableWidget.cpp:301).
	Super::NativeOnActivated();
	RefreshCommonUIKeys();
}

void UVaCuusActivatableScreen::NativeOnDeactivated()
{
	if (Surface)
	{
		Surface->SetIsEnabled(false);
		Surface->SetVisibility(ESlateVisibility::HitTestInvisible);
		if (const TSharedPtr<SVaCuusWidget> SlateSurface = GetSlateSurface(Surface))
		{
			ReleaseSurfaceInput(SlateSurface.ToSharedRef());
		}
	}

	// The outgoing screen still paints until the switch. Hiding the document
	// immediately would clear the texture under its exit animation (VaCuusRmlDocumentHost.cpp:344-350).
	if (UCommonActivatableWidgetStack* Stack = OwningStack.Get(); Stack && Stack->GetActiveWidget() == this)
	{
		if (!HideHandle.IsValid())
		{
			HideHandle = Stack->OnDisplayedWidgetChanged().AddUObject(this, &ThisClass::HideAfterSwitch);
		}
	}
	else
	{
		HideAfterSwitch(nullptr);
	}

	// This broadcasts to the stack and can synchronously activate the next screen.
	Super::NativeOnDeactivated();
}

void UVaCuusActivatableScreen::HideAfterSwitch(UCommonActivatableWidget* Displayed)
{
	if (UCommonActivatableWidgetStack* Stack = OwningStack.Get())
	{
		Stack->OnDisplayedWidgetChanged().Remove(HideHandle);
		HideHandle.Reset();
	}
	if (Displayed != this && !IsActivated())
	{
		if (UVaCuusView* View = GetVaCuusView())
		{
			View->SetVisible(false);
		}
	}
}

bool UVaCuusActivatableScreen::NativeOnHandleBackAction()
{
	return IsActivated() && Super::NativeOnHandleBackAction();
}

bool UVaCuusActivatableScreen::RequestBack()
{
	return NativeOnHandleBackAction();
}
