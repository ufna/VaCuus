// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING && !UE_BUILD_TEST
#include "VaCuusAgentSnapshot.h"
#include "VaCuusModelLayoutTestTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusAgentSnapshotTest, "VaCuus.Agent.TypedFixture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusAgentSnapshotTest::RunTest(const FString& Parameters)
{
	FVaCuusArrayTestModel Data;
	Data.Numbers = { -42, 0 };
	Data.Labels = { TEXT("false"), TEXT("07") };
	Data.Panel.Items.Add(121);
	auto& Row = Data.Killfeed.AddDefaulted_GetRef();
	Row.Killer = TEXT("North");
	Row.Impact.X = 3.25f;
	const FVaCuusModelLayout Layout(FVaCuusArrayTestModel::StaticStruct());
	VaCuusAgent::FSnapshot Snapshot;
	const auto Root = MakeShared<FJsonObject>();
	if (!TestTrue(TEXT("Capture applied values"), Snapshot.Read(Layout, &Data, Root))) return false;
	const auto& Feed = Root->GetArrayField(TEXT("Killfeed"));
	if (!TestEqual(TEXT("One struct row"), Feed.Num(), 1)) return false;
	const auto First = Feed[0]->AsObject();
	if (!TestTrue(TEXT("Row stays structured"), First.IsValid())) return false;
	TestTrue(TEXT("Booleans are not descriptions"), First->HasTypedField<EJson::Boolean>(TEXT("bHeadshot")));
	TestFalse(TEXT("False survives"), First->GetBoolField(TEXT("bHeadshot")));
	TestEqual(TEXT("Dotted fields become objects"), First->GetObjectField(TEXT("Impact"))->GetNumberField(TEXT("X")), 3.25);
	TestEqual(TEXT("Scalar array in struct"), Root->GetObjectField(TEXT("Panel"))->GetArrayField(TEXT("Items"))[0]->AsNumber(), 121.);
	TestTrue(TEXT("Never coerce a numeric string"), Root->GetArrayField(TEXT("Labels"))[1]->AsString().Equals(TEXT("07")));
	TestEqual(TEXT("Signed number"), Root->GetArrayField(TEXT("Numbers"))[0]->AsNumber(), -42.);
	TestTrue(TEXT("Keep empty arrays"), Root->GetArrayField(TEXT("Ratios")).IsEmpty());
	Snapshot.RemainingNodes = 1;
	TestFalse(TEXT("Do not silently truncate"), Snapshot.Read(Layout, &Data, MakeShared<FJsonObject>()));
	return true;
}
#endif
