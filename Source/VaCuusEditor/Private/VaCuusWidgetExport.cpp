// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusDefines.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/ButtonSlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/OverlaySlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBoxSlot.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "WidgetBlueprint.h"

namespace VaCuusWidgetExport
{
using FObject = TSharedRef<FJsonObject>;
using FValues = TArray<TSharedPtr<FJsonValue>>;

static FValues Margin(const FMargin& M)
{
	return {MakeShared<FJsonValueNumber>(M.Top), MakeShared<FJsonValueNumber>(M.Right),
		MakeShared<FJsonValueNumber>(M.Bottom), MakeShared<FJsonValueNumber>(M.Left)};
}

static FString Color(const FLinearColor& C)
{
	return FString(TEXT("#")) + C.ToFColorSRGB().ToHex();
}

// Export designer templates directly. Constructing a user widget could run Blueprint code
// and replace the text, tree and visibility with a particular player's data.
static TSharedPtr<FJsonObject> Node(UWidget* W, int32 Depth, int32& Count)
{
	if (!W || Depth > 96 || ++Count > 4096) return nullptr;

	const FObject Out = MakeShared<FJsonObject>();
	Out->SetStringField(TEXT("type"), W->GetClass()->GetName());
	Out->SetStringField(TEXT("name"), W->GetName());
	Out->SetNumberField(TEXT("opacity"), W->GetRenderOpacity());
	Out->SetBoolField(TEXT("enabled"), W->GetIsEnabled());
	Out->SetStringField(TEXT("visibility"), StaticEnum<ESlateVisibility>()->GetNameStringByValue(int64(W->GetVisibility())));
	if (const auto* Slot = Cast<UCanvasPanelSlot>(W->Slot))
	{
		const FAnchors Anchors = Slot->GetAnchors();
		const FVector2D Align = Slot->GetAlignment();
		const FObject Canvas = MakeShared<FJsonObject>();
		Canvas->SetNumberField(TEXT("minX"), Anchors.Minimum.X);
		Canvas->SetNumberField(TEXT("minY"), Anchors.Minimum.Y);
		Canvas->SetNumberField(TEXT("maxX"), Anchors.Maximum.X);
		Canvas->SetNumberField(TEXT("maxY"), Anchors.Maximum.Y);
		Canvas->SetNumberField(TEXT("alignX"), Align.X);
		Canvas->SetNumberField(TEXT("alignY"), Align.Y);
		Canvas->SetArrayField(TEXT("offsets"), Margin(Slot->GetOffsets()));
		Canvas->SetNumberField(TEXT("z"), Slot->GetZOrder());
		Canvas->SetBoolField(TEXT("autoSize"), Slot->GetAutoSize());
		Out->SetObjectField(TEXT("canvas"), Canvas);
	}
	auto SetBox = [&Out](FMargin Padding, FSlateChildSize Size)
	{
		Out->SetArrayField(TEXT("margin"), Margin(Padding));
		if (Size.SizeRule == ESlateSizeRule::Fill) Out->SetNumberField(TEXT("grow"), Size.Value);
	};
	if (auto* S = Cast<UHorizontalBoxSlot>(W->Slot)) SetBox(S->GetPadding(), S->GetSize());
	if (auto* S = Cast<UVerticalBoxSlot>(W->Slot)) SetBox(S->GetPadding(), S->GetSize());
	if (auto* S = Cast<UButtonSlot>(W->Slot)) Out->SetArrayField(TEXT("margin"), Margin(S->GetPadding()));
	if (auto* S = Cast<UOverlaySlot>(W->Slot)) Out->SetArrayField(TEXT("margin"), Margin(S->GetPadding()));
	if (auto* Text = Cast<UTextBlock>(W))
	{
		Out->SetStringField(TEXT("text"), Text->GetText().ToString());
		Out->SetNumberField(TEXT("fontSize"), Text->GetFont().Size);
		if (Text->GetColorAndOpacity().IsColorSpecified())
			Out->SetStringField(TEXT("color"), Color(Text->GetColorAndOpacity().GetSpecifiedColor()));
	}
	if (auto* Button = Cast<UButton>(W))
		Out->SetStringField(TEXT("background"), Color(Button->GetBackgroundColor()));
	if (auto* Border = Cast<UBorder>(W))
	{
		Out->SetArrayField(TEXT("padding"), Margin(Border->GetPadding()));
		Out->SetStringField(TEXT("background"), Color(Border->GetBrushColor()));
	}
	if (auto* Image = Cast<UImage>(W))
	{
		Out->SetStringField(TEXT("asset"), GetPathNameSafe(Image->GetBrush().GetResourceObject()));
		Out->SetStringField(TEXT("tint"), Color(Image->GetColorAndOpacity()));
	}
	if (auto* Box = Cast<USizeBox>(W))
	{
		if (Box->IsWidthOverride()) Out->SetNumberField(TEXT("width"), Box->GetWidthOverride());
		if (Box->IsHeightOverride()) Out->SetNumberField(TEXT("height"), Box->GetHeightOverride());
	}
	if (auto* Scroll = Cast<UScrollBox>(W))
		Out->SetBoolField(TEXT("horizontal"), Scroll->GetOrientation() == Orient_Horizontal);

	FValues Children;
	if (auto* Panel = Cast<UPanelWidget>(W))
	{
		for (int32 I = 0; I < Panel->GetChildrenCount(); ++I)
		{
			auto Child = Node(Panel->GetChildAt(I), Depth + 1, Count);
			if (!Child) return nullptr;
			Children.Add(MakeShared<FJsonValueObject>(Child));
		}
	}
	Out->SetArrayField(TEXT("children"), Children);
	return Out;
}

static void Export(const TArray<FString>& Args)
{
	check(IsInGameThread());
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("VaCuus/Widgets");
	if (Args.Num() != 1 || !FPackageName::IsValidObjectPath(Args[0]))
	{
		UE_LOG(LogVaCuus, Error, TEXT("Use vacuus.ExportWidget /Game/UI/WBP_Menu.WBP_Menu"));
		return;
	}
	const FString Output = Directory / (FPackageName::ObjectPathToObjectName(Args[0]) + TEXT(".json"));
	auto& Files = IFileManager::Get();
	if (!Files.MakeDirectory(*Directory, true) || !Files.Delete(*Output))
	{
		UE_LOG(LogVaCuus, Error, TEXT("Cannot prepare widget export '%s'"), *Output);
		return;
	}
	UWidgetBlueprint* Blueprint = LoadObject<UWidgetBlueprint>(nullptr, *Args[0]);
	int32 Count = 0;
	auto Root = Blueprint && Blueprint->WidgetTree ? Node(Blueprint->WidgetTree->RootWidget, 0, Count) : nullptr;
	if (!Root)
	{
		UE_LOG(LogVaCuus, Error, TEXT("Expected a Widget Blueprint with a local root, depth <= 96 and <= 4096 widgets at %s"), *Args[0]);
		return;
	}
	const FObject Doc = MakeShared<FJsonObject>();
	Doc->SetStringField(TEXT("format"), TEXT("vacuus-umg-1"));
	Doc->SetStringField(TEXT("source"), Args[0]);
	Doc->SetObjectField(TEXT("root"), Root);
	Doc->SetNumberField(TEXT("animations"), Blueprint->Animations.Num());
	FValues Bindings;
	for (const auto& Binding : Blueprint->Bindings)
		Bindings.Add(MakeShared<FJsonValueString>(Binding.ObjectName + TEXT(".") + Binding.PropertyName.ToString()));
	Doc->SetArrayField(TEXT("bindings"), Bindings);
	FString Json;
	if (!FJsonSerializer::Serialize(Doc, TJsonWriterFactory<>::Create(&Json))
		|| !FFileHelper::SaveStringToFile(Json, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Files.Delete(*Output);
		UE_LOG(LogVaCuus, Error, TEXT("Could not write '%s'"), *Output);
		return;
	}
	UE_LOG(LogVaCuus, Display, TEXT("vacuus.ExportWidget wrote %d templates to %s"), Count, *Output);
}

static FAutoConsoleCommand GExportWidget(
	TEXT("vacuus.ExportWidget"),
	TEXT("Export a Widget Blueprint template to Saved/VaCuus/Widgets for vacuus import-ui umg."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&Export));
} // namespace VaCuusWidgetExport

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusWidgetExportTest, "VaCuus.Editor.WidgetExport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusWidgetExportTest::RunTest(const FString& Parameters)
{
	UWidgetTree* Tree = NewObject<UWidgetTree>();
	auto* Canvas = Tree->ConstructWidget<UCanvasPanel>();
	Tree->RootWidget = Canvas;
	auto* Button = Tree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("PlayButton"));
	auto* Slot = Canvas->AddChildToCanvas(Button);
	Slot->SetPosition(FVector2D(30, 42));
	Slot->SetSize(FVector2D(210, 54));
	Button->SetIsEnabled(false);
	auto* Label = Tree->ConstructWidget<UTextBlock>();
	Label->SetText(FText::FromString(TEXT("A & B")));
	Button->AddChild(Label);
	int32 Count = 0;
	auto Root = VaCuusWidgetExport::Node(Canvas, 0, Count);
	if (!TestTrue(TEXT("Exported the three nodes"), Root && Count == 3)) return false;
	const auto& Children = Root->GetArrayField(TEXT("children"));
	if (!TestEqual(TEXT("One canvas child"), Children.Num(), 1)) return false;
	const auto Child = Children[0]->AsObject();
	TestEqual(TEXT("Designer identifier"), Child->GetStringField(TEXT("name")), FString(TEXT("PlayButton")));
	TestFalse(TEXT("Disabled"), Child->GetBoolField(TEXT("enabled")));
	const auto& Offsets = Child->GetObjectField(TEXT("canvas"))->GetArrayField(TEXT("offsets"));
	if (!TestEqual(TEXT("Four canvas coordinates"), Offsets.Num(), 4)) return false;
	TestEqual(TEXT("Top"), Offsets[0]->AsNumber(), 42.);
	TestEqual(TEXT("Size X"), Offsets[1]->AsNumber(), 210.);
	const auto& Nested = Child->GetArrayField(TEXT("children"));
	if (!TestEqual(TEXT("One button child"), Nested.Num(), 1)) return false;
	TestEqual(TEXT("Nested label"), Nested[0]->AsObject()->GetStringField(TEXT("text")), FString(TEXT("A & B")));
	Count = 4095;
	TestFalse(TEXT("Refuses partial export at node limit"), VaCuusWidgetExport::Node(Canvas, 0, Count).IsValid());
	return true;
}
#endif
