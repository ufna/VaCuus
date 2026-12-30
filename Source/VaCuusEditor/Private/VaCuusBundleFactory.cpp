// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "VaCuusBundleFactory.h"

#include "VaCuusBundle.h"
#include "VaCuusContentPaths.h"
#include "VaCuusDefines.h"

#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/DateTime.h"
#include "Misc/FeedbackContext.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"

namespace VaCuusBundleFactoryPrivate
{
/**
 * Written ONCE, at creation, and never by the cook: a per-cook rewrite (a fresh
 * timestamp, say) would make cooked packages nondeterministic, which is exactly the
 * churn the marker-only editor save exists to avoid. The creation timestamp is fine
 * because it is constant for the asset's whole life.
 */
static FString MakeSourceNote(const TCHAR* CreatedBy)
{
	return FString::Printf(TEXT("Created by %s at %s. Packs the DevUI roots at cook: %s"),
		CreatedBy, *FDateTime::Now().ToString(),
		*FString::Join(VaCuusContentPaths::GetDocumentRoots(), TEXT(" | ")));
}
}	 // namespace VaCuusBundleFactoryPrivate

UVaCuusBundleFactory::UVaCuusBundleFactory()
{
	// The UDataAssetFactory shape (EditorFactories.cpp:7357-7363), minus the class
	// picker it needs and this asset does not: bCreateNew puts the type in the
	// Content Browser's New menu; nothing to edit after creation, because the asset
	// is a marker (see the class comment).
	bCreateNew = true;
	bEditAfterNew = false;
	SupportedClass = UVaCuusBundle::StaticClass();
}

UObject* UVaCuusBundleFactory::FactoryCreateNew(
	UClass* Class, UObject* InParent, FName Name, EObjectFlags Flags, UObject* Context, FFeedbackContext* Warn)
{
	UVaCuusBundle* Bundle = NewObject<UVaCuusBundle>(InParent, Class, Name, Flags);
	Bundle->SourceNote = VaCuusBundleFactoryPrivate::MakeSourceNote(TEXT("UVaCuusBundleFactory"));
	return Bundle;
}

namespace VaCuusBundleCreateCommand
{
static constexpr TCHAR DefaultPath[] = TEXT("/Game/Bundles/MyUIBundle");

static void CreateBundleAsset(const TArray<FString>& Args)
{
	check(IsInGameThread());
	const FString PackagePath = Args.IsEmpty() ? FString(DefaultPath) : Args[0];
	if (Args.Num() > 1 || PackagePath.Len() >= NAME_SIZE || !FPackageName::IsValidLongPackageName(PackagePath))
	{
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.Bundle.CreateAsset: expected one package path, e.g. %s (no extension or object suffix)"),
			DefaultPath);
		return;
	}

	const FString AssetName = FPackageName::GetLongPackageAssetName(PackagePath);
	FString Filename;
	if (AssetName.Equals(TEXT("None"), ESearchCase::IgnoreCase) ||
		!FName::IsValidXName(AssetName, INVALID_OBJECTNAME_CHARACTERS) ||
		!FPackageName::TryConvertLongPackageNameToFilename(PackagePath, Filename, FPackageName::GetAssetPackageExtension()))
	{
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.Bundle.CreateAsset: invalid asset path '%s'"), *PackagePath);
		return;
	}

	// CreatePackage reuses a live package or creates an empty one without loading its file
	// (UObjectGlobals.cpp:1128-1140). Saving the former can commit unrelated edits, while
	// SavePackage2.cpp:255-270 rejects the latter as partially loaded. Check both before creating anything.
	if (FindPackage(nullptr, *PackagePath) || FPackageName::DoesPackageExist(PackagePath) ||
		IFileManager::Get().FileExists(*Filename))
	{
		UE_LOG(LogVaCuus, Display,
			TEXT("vacuus.Bundle.CreateAsset: package '%s' already exists. Left unchanged. Use an unused path for a new bundle."),
			*PackagePath);
		return;
	}

	UPackage* Package = CreatePackage(*PackagePath);
	if (!Package || !Package->IsFullyLoaded())
	{
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.Bundle.CreateAsset: could not create a new package at '%s'"), *PackagePath);
		return;
	}

	UVaCuusBundle* Bundle = NewObject<UVaCuusBundle>(Package, *AssetName, RF_Public | RF_Standalone);
	Bundle->SourceNote = VaCuusBundleFactoryPrivate::MakeSourceNote(TEXT("vacuus.Bundle.CreateAsset"));

	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	// UE 5.8 sends even save warnings to GError by default (SavePackage.h:90, SavePackage2.cpp:249).
	// On Windows that marks the editor as critically failed (WindowsErrorOutputDevice.cpp:31-38).
	SaveArgs.Error = GWarn;
	if (!UPackage::SavePackage(Package, Bundle, *Filename, SaveArgs))
	{
		Bundle->ClearFlags(RF_Standalone);
		UE_LOG(LogVaCuus, Error, TEXT("vacuus.Bundle.CreateAsset: failed to save '%s'"), *Filename);
		return;
	}

	UE_LOG(LogVaCuus, Display,
		TEXT("vacuus.Bundle.CreateAsset: saved '%s' (%s). Set [VaCuus] BundleAssetPath=%s.%s in DefaultGame.ini."),
		*PackagePath, *Filename, *PackagePath, *AssetName);
}

static FAutoConsoleCommand GCreateBundleAssetCommand(
	TEXT("vacuus.Bundle.CreateAsset"),
	TEXT("Create a bundle marker once. Usage: vacuus.Bundle.CreateAsset [/Game/Bundles/MyUIBundle]. ")
	TEXT("Existing packages are left unchanged. The UI files are packed during cooking."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&CreateBundleAsset));
}	 // namespace VaCuusBundleCreateCommand
