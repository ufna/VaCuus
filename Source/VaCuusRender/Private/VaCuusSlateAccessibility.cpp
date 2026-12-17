// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "SVaCuusWidget.h"

#if WITH_ACCESSIBILITY

#include "VaCuusInputEvent.h"
#include "VaCuusInteractiveSnapshot.h"
#include "VaCuusView.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/ArrangedChildren.h"
#include "Types/PaintArgs.h"
#include "Widgets/Accessibility/SlateAccessibleMessageHandler.h"
#include "Widgets/Accessibility/SlateCoreAccessibleWidgets.h"

namespace VaCuusSlateAccessibility
{
using ERole = EVaCuusAccessibleRole;

static EAccessibleWidgetType SlateType(ERole Role)
{
	switch (Role)
	{
	case ERole::Button: return EAccessibleWidgetType::Button;
	case ERole::CheckBox: return EAccessibleWidgetType::CheckBox;
	case ERole::Link: return EAccessibleWidgetType::Hyperlink;
	case ERole::Image: return EAccessibleWidgetType::Image;
	case ERole::Edit: return EAccessibleWidgetType::TextEdit;
	case ERole::Slider: return EAccessibleWidgetType::Slider;
	case ERole::ComboBox: return EAccessibleWidgetType::ComboBox;
	case ERole::Text: return EAccessibleWidgetType::Text;
	}
	return EAccessibleWidgetType::Unknown;
}

// SlateAccessibleMessageHandler.cpp:279-300 walks actual Slate children. These
// carry geometry for the native accessibility tree and never paint or intercept input.
class SNode final : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SNode) {}
	SLATE_END_ARGS()

	void Construct(const FArguments&, const TSharedRef<SVaCuusWidget>& InOwner, UVaCuusView* InView)
	{
		Owner = InOwner;
		View = InView;
		SetVisibility(EVisibility::HitTestInvisible);
		SetAccessibleBehavior(EAccessibleBehavior::Auto);
		SetCanChildrenBeAccessible(false);
		SetCanTick(false);
	}

	void Update(const FVaCuusAccessibleNode& InNode)
	{
		const bool bGainedFocus = InNode.bFocused && !Node.bFocused;
		Node = InNode;
		SetEnabled(!Node.bDisabled);
		if (bGainedFocus && FSlateApplication::IsInitialized())
			FSlateApplication::Get().GetAccessibleMessageHandler()->OnWidgetEventRaised(
				{AsShared(), EAccessibleEvent::FocusChange, false, true});
	}

	void Activate()
	{
		check(IsInGameThread());
		const auto Host = Owner.Pin();
		UVaCuusView* Target = View.Get();
		if (!Host || !Target || !GetParentWidget().IsValid() || Node.bDisabled) return;
		if (Host->SupportsKeyboardFocus() && FSlateApplication::IsInitialized())
			FSlateApplication::Get().SetKeyboardFocus(Host, EFocusCause::SetDirectly);
		const FIntPoint Centre = Node.Rect.Min + Node.Rect.Size() / 2;
		Target->SendInput(FVaCuusInputEvent::AccessibleActivate(Centre, Node.Id));
	}

	virtual TSharedRef<FSlateAccessibleWidget> CreateAccessibleWidget() override;
	virtual TOptional<FText> GetDefaultAccessibleText(EAccessibleType) const override { return FText::FromString(Node.Name); }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D::ZeroVector; }
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32 LayerId,
		const FWidgetStyle&, bool) const override { return LayerId; }

	FVaCuusAccessibleNode Node;
private:
	TWeakPtr<SVaCuusWidget> Owner;
	TWeakObjectPtr<UVaCuusView> View;
};

class FNativeNode final : public FSlateAccessibleWidget, public IAccessibleActivatable, public IAccessibleProperty, public IAccessibleText
{
public:
	explicit FNativeNode(const TSharedRef<SNode>& InNode)
		: FSlateAccessibleWidget(InNode, SlateType(InNode->Node.Role)), Proxy(InNode) {}

	virtual IAccessibleActivatable* AsActivatable() override
	{
		return WidgetType == EAccessibleWidgetType::Text || WidgetType == EAccessibleWidgetType::Image ? nullptr : this;
	}
	virtual IAccessibleProperty* AsProperty() override
	{
		// ScreenReaderWidgetAnnouncementBuilder.cpp:68-85 guards even checkbox announcements
		// with AsProperty() before asking AsActivatable() for the actual state.
		return IsCheckable() || WidgetType == EAccessibleWidgetType::TextEdit || WidgetType == EAccessibleWidgetType::Slider ||
			WidgetType == EAccessibleWidgetType::ComboBox ? this : nullptr;
	}
	virtual IAccessibleText* AsText() override
	{
		return WidgetType == EAccessibleWidgetType::Text || WidgetType == EAccessibleWidgetType::TextEdit ? this : nullptr;
	}
	virtual void Activate() override { if (const auto P = Proxy.Pin()) P->Activate(); }
	virtual bool IsCheckable() const override { return WidgetType == EAccessibleWidgetType::CheckBox; }
	virtual bool GetCheckedState() const override { const auto P = Proxy.Pin(); return P && P->Node.bChecked; }
	virtual bool IsPassword() const override { const auto P = Proxy.Pin(); return P && P->Node.bPassword; }
	virtual FString GetValue() const override { const auto P = Proxy.Pin(); return P ? P->Node.Value : FString(); }
	virtual const FString& GetText() const override
	{
		Text = WidgetType == EAccessibleWidgetType::Text ? GetWidgetName() : GetValue();
		return Text;
	}
private:
	TWeakPtr<SNode> Proxy;
	mutable FString Text;
};

TSharedRef<FSlateAccessibleWidget> SNode::CreateAccessibleWidget()
{
	return MakeShared<FNativeNode>(SharedThis(this));
}
}

void SVaCuusWidget::SyncAccessibility(bool bRequested)
{
	using namespace VaCuusSlateAccessibility;
	check(IsInGameThread());
	UVaCuusView* Target = View.Get();
	bRequested = bRequested && Target != nullptr;
	if (bRequested != bRequestedAccessibility)
	{
		bRequestedAccessibility = bRequested;
		if (Target) Target->RequestAccessibleSnapshot(bRequested);
	}
	if (!bRequested)
	{
		if (AccessibleChildren.Num() > 0) AccessibleChildren.Reset();
		AccessibleGeneration = 0;
		return;
	}
	const auto& Snapshot = GetSnapshot();
	if (AccessibleGeneration == Snapshot.Generation) return;
	AccessibleGeneration = Snapshot.Generation;
	AccessibleViewSize = Snapshot.ViewSize;
	const auto& Nodes = Snapshot.AccessibleNodes;

	// Preserve the native id and focus of unchanged controls across frames.
	bool bSameTree = AccessibleChildren.Num() == Nodes.Num();
	for (int32 I = 0; bSameTree && I < Nodes.Num(); ++I)
	{
		const auto& Old = StaticCastSharedRef<SNode>(AccessibleChildren.GetChildAt(I))->Node;
		bSameTree = Old.Id == Nodes[I].Id && Old.Role == Nodes[I].Role;
	}
	if (!bSameTree)
	{
		TMap<uint64, TSharedRef<SNode>> Previous;
		for (int32 I = 0; I < AccessibleChildren.Num(); ++I)
		{
			const auto Old = StaticCastSharedRef<SNode>(AccessibleChildren.GetChildAt(I));
			Previous.Add(Old->Node.Id, Old);
		}
		AccessibleChildren.Reset(Nodes.Num());
		for (const auto& Node : Nodes)
		{
			const auto* Existing = Previous.Find(Node.Id);
			if (Existing && (*Existing)->Node.Role == Node.Role)
				AccessibleChildren.Add(*Existing);
			else
				AccessibleChildren.Add(SNew(SNode, SharedThis(this), Target));
		}
		if (FSlateApplication::IsInitialized())
			FSlateApplication::Get().GetAccessibleMessageHandler()->MarkDirty();
	}
	for (int32 I = 0; I < Nodes.Num(); ++I)
		StaticCastSharedRef<SNode>(AccessibleChildren.GetChildAt(I))->Update(Nodes[I]);
}

void SVaCuusWidget::OnArrangeChildren(const FGeometry& AllottedGeometry, FArrangedChildren& ArrangedChildren) const
{
	if (AccessibleChildren.Num() == 0 || AccessibleViewSize.X <= 0 || AccessibleViewSize.Y <= 0) return;
	const FVector2f Size = AllottedGeometry.GetLocalSize();
	const FVector2f Scale(Size.X / AccessibleViewSize.X, Size.Y / AccessibleViewSize.Y);
	for (int32 I = 0; I < AccessibleChildren.Num(); ++I)
	{
		const auto Child = StaticCastSharedRef<const VaCuusSlateAccessibility::SNode>(AccessibleChildren.GetChildAt(I));
		const auto& Rect = Child->Node.Rect;
		const FVector2f Origin(Rect.Min.X * Scale.X, Rect.Min.Y * Scale.Y);
		const FVector2f Extent(Rect.Width() * Scale.X, Rect.Height() * Scale.Y);
		ArrangedChildren.AddWidget(AllottedGeometry.MakeChild(ConstCastSharedRef<SWidget>(StaticCastSharedRef<const SWidget>(Child)),
			Extent, FSlateLayoutTransform(Origin)));
	}
}

void SVaCuusWidget::PaintAccessibleChildren(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Cull,
	FSlateWindowElementList& DrawElements, int32 LayerId, const FWidgetStyle& Style, bool bEnabled) const
{
	// FSlateAccessibleWidget::GetBounds reads cached screen geometry. Calling
	// Paint updates that cache, while SNode::OnPaint emits zero draw elements.
	FArrangedChildren Arranged(EVisibility::Visible);
	OnArrangeChildren(Geometry, Arranged);
	const auto ChildArgs = Args.WithNewParent(this);
	for (int32 I = 0; I < Arranged.Num(); ++I)
		Arranged[I].Widget->Paint(ChildArgs, Arranged[I].Geometry, Cull, DrawElements, LayerId, Style, bEnabled);
}

#endif
