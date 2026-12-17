// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#pragma once

#include "CommonActivatableWidget.h"
#include "InputCoreTypes.h"

#include "VaCuusActivatableScreen.generated.h"

class UCommonActivatableWidgetStack;
class UVaCuusView;
class UVaCuusWidget;

/** One document per screen. CommonUI owns activation, user focus and the Back binding. */
UCLASS(Blueprintable, meta = (DisplayName = "VaCuus Activatable Screen"))
class VACUUSCOMMONUI_API UVaCuusActivatableScreen : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UVaCuusActivatableScreen(const FObjectInitializer& Initializer);

	/** Push onto an already constructed stack. Leave ScreenClass empty to use the native screen. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|CommonUI", meta = (DisplayName = "Push VaCuus Document", AdvancedDisplay = "ScreenClass"))
	static UVaCuusActivatableScreen* PushDocument(UCommonActivatableWidgetStack* Stack, const FString& DocumentPath,
		TSubclassOf<UVaCuusActivatableScreen> ScreenClass = nullptr);

	/** Available after the Slate surface has been built, including while another screen covers this one. */
	UFUNCTION(BlueprintPure, Category = "VaCuus|CommonUI")
	UVaCuusView* GetVaCuusView() const;

	/** The same handler as the CommonUI Back binding, for a close button inside the document. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|CommonUI")
	bool RequestBack();

	/** Call after rebinding a CommonUI action while this screen is active. */
	UFUNCTION(BlueprintCallable, Category = "VaCuus|CommonUI")
	void RefreshCommonUIKeys();

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	/** VFS path for screens pushed by class through the standard CommonUI Push Widget node. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VaCuus")
	FString Document;

	/** Additional key presses to let bubble past a focused document, such as a project-wide menu shortcut. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VaCuus|CommonUI")
	TArray<FKey> AdditionalCommonUIKeys;

	/** Leave input mode selection to the enclosing screen unless a Blueprint supplies a config. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "VaCuus|CommonUI")
	bool bInheritInputConfig = false;

	/** Bind models and subscribe to view events before the first load. Runs once per new view. */
	UFUNCTION(BlueprintNativeEvent, Category = "VaCuus")
	void PrepareVaCuusView(UVaCuusView* View);

	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual bool NativeOnHandleBackAction() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UVaCuusWidget> Surface;

	TWeakObjectPtr<UVaCuusView> PreparedView;
	TWeakObjectPtr<UCommonActivatableWidgetStack> OwningStack;
	FDelegateHandle HideHandle;
	TArray<FKey> InstalledKeys;

	void HideAfterSwitch(UCommonActivatableWidget* Displayed);
};
