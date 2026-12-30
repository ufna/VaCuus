// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuusBundle.h"

#include "Curves/CurveFloat.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusBundleCreateTest, "VaCuus.Bundle.CreateAsset",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusBundleCreateTest::RunTest(const FString& Parameters)
{
	// A private mount exercises the real console command and package writer without touching project content.
	const FString Name = TEXT("VaCuusBundleTest") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Root = TEXT("/") + Name + TEXT("/");
	const FString Dir = FPaths::ProjectSavedDir() / Name / TEXT("");
	IFileManager& Files = IFileManager::Get();
	if (!TestTrue(TEXT("Create fixture directory"), Files.MakeDirectory(*Dir, true)))
	{
		return false;
	}
	FPackageName::RegisterMountPoint(Root, Dir);
	// Validation resolves the mount on the next editor tick (EditorValidatorSubsystem.cpp:1247-1252).
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Root, Dir, FirstTick = true]() mutable
	{
		if (FirstTick)
		{
			FirstTick = false;
			return false;
		}
		FPackageName::UnRegisterMountPoint(Root, Dir);
		IFileManager::Get().DeleteDirectory(*Dir, false, true);
		return true;
	}));

	auto Create = [this](const FString& Path)
	{
		TestTrue(TEXT("Bundle command is registered"), IConsoleManager::Get().ProcessUserConsoleInput(
			*(TEXT("vacuus.Bundle.CreateAsset ") + Path), *GLog, nullptr));
	};

	const FString Path = Root + TEXT("Marker");
	const FString Filename = Dir / TEXT("Marker.uasset");
	Create(Path);
	UVaCuusBundle* Bundle = FindObject<UVaCuusBundle>(nullptr, *(Path + TEXT(".Marker")));
	TArray<uint8> Original;
	if (!TestNotNull(TEXT("Created a bundle"), Bundle) ||
		!TestTrue(TEXT("Saved a marker"), FFileHelper::LoadFileToArray(Original, *Filename) && !Original.IsEmpty()))
	{
		return false;
	}
	ON_SCOPE_EXIT { Bundle->ClearFlags(RF_Standalone); };

	// An edit makes an unintended second save observable even when both calls run in the same frame.
	Bundle->SourceNote = TEXT("unsaved change");
	Create(Path);
	TArray<uint8> After;
	TestTrue(TEXT("Repeat leaves the saved marker unchanged"),
		FFileHelper::LoadFileToArray(After, *Filename) && After == Original);

	// A new package path with a real file and no UPackage in memory reproduces the next editor session (#47).
	const FString ColdPath = Root + TEXT("Cold/Marker");
	const FString ColdFile = Dir / TEXT("Cold/Marker.uasset");
	if (!TestTrue(TEXT("Prepare on-disk fixture"), FFileHelper::SaveArrayToFile(Original, *ColdFile)))
	{
		return false;
	}
	Create(ColdPath);
	TestNull(TEXT("An existing file must not acquire a partial package"), FindPackage(nullptr, *ColdPath));
	TestTrue(TEXT("Existing file intact"), FFileHelper::LoadFileToArray(After, *ColdFile) && After == Original);

	const FString OccupiedPath = Root + TEXT("Occupied");
	UPackage* Occupied = CreatePackage(*OccupiedPath);
	UCurveFloat* Other = NewObject<UCurveFloat>(Occupied, TEXT("Occupied"));
	Create(OccupiedPath);
	TestTrue(TEXT("Unsaved object preserved"), FindObject<UCurveFloat>(Occupied, TEXT("Occupied")) == Other);
	TestNull(TEXT("No marker inserted into an unsaved package"), FindObject<UVaCuusBundle>(Occupied, TEXT("Occupied")));
	TestFalse(TEXT("No implicit save of an unsaved package"), Files.FileExists(*(Dir / TEXT("Occupied.uasset"))));

	AddExpectedMessagePlain(TEXT("vacuus.Bundle.CreateAsset: expected one package path"), ELogVerbosity::Error,
		EAutomationExpectedMessageFlags::Contains, 2);
	Create(Root + TEXT("Wrong.Wrong"));
	Create(Root + TEXT("Wrong Name"));
	TestNull(TEXT("Invalid input never creates a truncated package"), FindPackage(nullptr, *(Root + TEXT("Wrong"))));
	return true;
}

#endif
