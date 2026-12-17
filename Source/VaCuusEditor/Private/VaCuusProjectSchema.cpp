// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusDefines.h"
#include "VaCuusModelLayout.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "StructUtils/UserDefinedStruct.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "VaCuusWorldMarkers.h"

#include "Kismet2/StructureEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UserDefinedStructure/UserDefinedStructEditorData.h"
#endif

namespace VaCuusProjectSchema
{
// Match the JS bridge, including enum names and the single numeric type (VaCuusWriteRouter.cpp:273-359).
static const TCHAR* Scalar(EVaCuusFieldKind Kind)
{
	switch (Kind)
	{
	case EVaCuusFieldKind::Bool:
		return TEXT("boolean");
	case EVaCuusFieldKind::SignedInt:
	case EVaCuusFieldKind::UnsignedInt:
	case EVaCuusFieldKind::FloatingPoint:
		return TEXT("number");
	case EVaCuusFieldKind::String:
	case EVaCuusFieldKind::Utf8String:
	case EVaCuusFieldKind::AnsiString:
	case EVaCuusFieldKind::Name:
	case EVaCuusFieldKind::Text:
	case EVaCuusFieldKind::Enum:
	case EVaCuusFieldKind::ObjectPath:
		return TEXT("string");
	case EVaCuusFieldKind::Array:
		break;
	}
	checkNoEntry();
	return TEXT("");
}

static TSharedRef<FJsonObject> ReadableFields(const FVaCuusModelLayout& Layout)
{
	auto Fields = MakeShared<FJsonObject>();
	for (const FVaCuusModelField& Field : Layout.GetFields())
	{
		if (Field.Kind != EVaCuusFieldKind::Array)
		{
			Fields->SetStringField(Field.WireName, Scalar(Field.Kind));
			continue;
		}

		// A bare array and a whole struct row are both unreadable. The bridge accepts one
		// bracket pair and a dotted row path (VaCuusWriteRouter.cpp:591-711).
		Fields->SetStringField(Field.WireName + TEXT(".size"), TEXT("number"));
		const FVaCuusModelArrayDesc& Array = *Field.ArrayDesc;
		if (Array.IsStructElement())
		{
			for (const FVaCuusModelField& Member : Array.ElementLayout->GetFields())
			{
				Fields->SetStringField(Field.WireName + TEXT("[].") + Member.WireName, Scalar(Member.Kind));
			}
		}
		else
		{
			Fields->SetStringField(Field.WireName + TEXT("[]"), Scalar(Array.ElementKind));
		}
	}
	return Fields;
}

static bool BuildSchema(const FJsonObject& Config, FJsonObject& Schema, FString& Error)
{
	check(IsInGameThread());
	const TSharedPtr<FJsonObject>* Models = nullptr;
	if (!Config.TryGetObjectField(TEXT("models"), Models) || (*Models)->Values.IsEmpty())
	{
		Error = TEXT("Expected a non-empty models object mapping view model names to struct paths");
		return false;
	}

	auto Reflected = MakeShared<FJsonObject>();
	TSet<FName> Names;
	for (const auto& Pair : (*Models)->Values)
	{
		const FString Name(*Pair.Key);
		// Check before interning untrusted config names. An oversized FName asserts in
		// Development Editor (UnrealNames.cpp:3280-3293).
		if (Name.Len() >= NAME_SIZE || Name.TrimStartAndEnd().IsEmpty())
		{
			Error = TEXT("Model names must be nonempty and fit in an Unreal name");
			return false;
		}
		const FName Key(*Name);
		if (Key.IsNone() || Names.Contains(Key))
		{
			Error = FString::Printf(TEXT("Reserved or duplicate model name '%s' (case insensitive)"), *Name);
			return false;
		}
		Names.Add(Key);

		FString Path;
		if (Pair.Value->Type != EJson::String || !Pair.Value->TryGetString(Path)
			|| Path.Len() >= NAME_SIZE || !Path.Contains(TEXT(".")) || !FPackageName::IsValidObjectPath(Path))
		{
			Error = FString::Printf(TEXT("Model '%s' requires a full object path, e.g. /Script/VaCuus.VaCuusMarkerFrame"), *Name);
			return false;
		}

		const UScriptStruct* Type = LoadObject<UScriptStruct>(nullptr, *Path);
		const UUserDefinedStruct* Blueprint = Cast<UUserDefinedStruct>(Type);
		if (!Type || (Blueprint && Blueprint->Status != UDSS_UpToDate))
		{
			Error = FString::Printf(TEXT("Model '%s' could not load a compiled struct at '%s'"), *Name, *Path);
			return false;
		}

		// Reuse the production exposure rules and Blueprint authored names. Never retain
		// the layout's property pointers across another asset load or a struct recompile.
		const FVaCuusModelLayout Layout(Type);
		if (Layout.GetFields().IsEmpty())
		{
			Error = FString::Printf(TEXT("Model '%s' (%s) has no bindable fields. Check Edit or Blueprint visibility"), *Name, *Path);
			return false;
		}
		auto Model = MakeShared<FJsonObject>();
		Model->SetStringField(TEXT("struct"), Path);
		Model->SetObjectField(TEXT("fields"), ReadableFields(Layout));
		Model->SetNumberField(TEXT("refused"), Layout.GetNumRefused());
		Reflected->SetObjectField(Name, Model);
	}

	Schema.SetNumberField(TEXT("format"), 1);
	Schema.SetObjectField(TEXT("models"), Reflected);
	// The engine sees event names and payload keys only when JS emits them. Keep declarations
	// alongside the portable schema so an offline TypeScript build needs just one input.
	if (Config.HasField(TEXT("events")))
	{
		Schema.SetField(TEXT("events"), Config.TryGetField(TEXT("events")));
	}
	return true;
}

static void Export()
{
	check(IsInGameThread());
	const FString ConfigPath = FPaths::ProjectConfigDir() / TEXT("VaCuusBindings.json");
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("VaCuus");
	const FString Output = Directory / TEXT("bindings.json");
	IFileManager& Files = IFileManager::Get();
	// A console command cannot set the editor process exit code. A failed refresh must
	// leave no old success for the next CI step to consume.
	if (!Files.MakeDirectory(*Directory, true) || !Files.Delete(*Output))
	{
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.ExportSchema cannot prepare '%s'"), *Output);
		return;
	}

	FString Source;
	TSharedPtr<FJsonObject> Config;
	if (!FFileHelper::LoadFileToString(Source, *ConfigPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source), Config) || !Config)
	{
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.ExportSchema expected a JSON object at '%s'"), *ConfigPath);
		return;
	}

	auto Schema = MakeShared<FJsonObject>();
	FString Error;
	if (!BuildSchema(*Config, *Schema, Error))
	{
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.ExportSchema %s: %s"), *ConfigPath, *Error);
		return;
	}

	FString Json;
	if (!FJsonSerializer::Serialize(Schema, TJsonWriterFactory<>::Create(&Json))
		|| !FFileHelper::SaveStringToFile(Json, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		Files.Delete(*Output);
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.ExportSchema could not write '%s'"), *Output);
		return;
	}
	UE_LOG(LogVaCuus, Display, TEXT("vacuus.ExportSchema wrote '%s'"), *Output);
}

static FAutoConsoleCommand GExportSchemaCommand(
	TEXT("vacuus.ExportSchema"),
	TEXT("Reflect Config/VaCuusBindings.json into Saved/VaCuus/bindings.json for vacuus types."),
	FConsoleCommandDelegate::CreateStatic(&Export));
} // namespace VaCuusProjectSchema

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusProjectSchemaTest, "VaCuus.Editor.ProjectSchema",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusProjectSchemaTest::RunTest(const FString& Parameters)
{
	FJsonObject Config;
	auto Models = MakeShared<FJsonObject>();
	Models->SetStringField(TEXT("hud"), TEXT("/Script/VaCuus.VaCuusMarkerFrame"));
	Models->SetStringField(TEXT("options"), FVaCuusMarkerOptions::StaticStruct()->GetPathName());
	Config.SetObjectField(TEXT("models"), Models);
	Config.SetObjectField(TEXT("events"), MakeShared<FJsonObject>());
	FJsonObject Schema;
	FString Error;
	if (!VaCuusProjectSchema::BuildSchema(Config, Schema, Error))
	{
		AddError(Error);
		return false;
	}

	TestTrue(TEXT("explicit event declarations survive export"), Schema.HasField(TEXT("events")));
	const auto Reflected = Schema.GetObjectField(TEXT("models"));
	const auto Hud = Reflected->GetObjectField(TEXT("hud"))->GetObjectField(TEXT("fields"));
	TestEqual(TEXT("array length"), Hud->GetStringField(TEXT("Markers.size")), FString(TEXT("number")));
	TestEqual(TEXT("struct array string"), Hud->GetStringField(TEXT("Markers[].Label")), FString(TEXT("string")));
	TestEqual(TEXT("struct array bool"), Hud->GetStringField(TEXT("Markers[].Visible")), FString(TEXT("boolean")));
	TestFalse(TEXT("no aggregate reads"), Hud->HasField(TEXT("Markers")) || Hud->HasField(TEXT("Markers[]")));
	const auto Options = Reflected->GetObjectField(TEXT("options"))->GetObjectField(TEXT("fields"));
	TestEqual(TEXT("nested struct"), Options->GetStringField(TEXT("EdgePadding.X")), FString(TEXT("number")));
	TestEqual(TEXT("enum crosses by name"), Options->GetStringField(TEXT("OcclusionChannel")), FString(TEXT("string")));

	Models->SetStringField(TEXT("invalid"), TEXT("shortName"));
	TestFalse(TEXT("a bad path fails the whole export"), VaCuusProjectSchema::BuildSchema(Config, Schema, Error));
	auto Oversized = MakeShared<FJsonObject>();
	Oversized->SetStringField(FString::ChrN(NAME_SIZE, TEXT('x')), TEXT("/Script/VaCuus.VaCuusMarkerFrame"));
	Config.SetObjectField(TEXT("models"), Oversized);
	TestFalse(TEXT("reject oversized names before FName conversion"), VaCuusProjectSchema::BuildSchema(Config, Schema, Error));

	if (FStructureEditorUtils::UserDefinedStructEnabled())
	{
		TStrongObjectPtr<UUserDefinedStruct> Struct(FStructureEditorUtils::CreateUserDefinedStruct(GetTransientPackage(),
			MakeUniqueObjectName(GetTransientPackage(), UUserDefinedStruct::StaticClass(), TEXT("VaCuusSchemaTest")), RF_Transient));
		if (!TestTrue(TEXT("created Blueprint struct"), Struct.IsValid()))
		{
			return false;
		}
		const auto& Variables = FStructureEditorUtils::GetVarDesc(Struct.Get());
		if (!TestEqual(TEXT("default member"), Variables.Num(), 1)
			|| !TestTrue(TEXT("renamed member"), FStructureEditorUtils::RenameVariable(Struct.Get(), Variables[0].VarGuid, TEXT("Unlocked"))))
		{
			return false;
		}
		const auto Fields = VaCuusProjectSchema::ReadableFields(FVaCuusModelLayout(Struct.Get()));
		TestEqual(TEXT("Blueprint authored name without GUID"), Fields->GetStringField(TEXT("Unlocked")), FString(TEXT("boolean")));
	}
	return true;
}
#endif
