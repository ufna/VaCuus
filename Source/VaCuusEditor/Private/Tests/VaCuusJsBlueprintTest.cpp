// Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "VaCuus.h"
#include "VaCuusJsLibrary.h"
#include "VaCuusSubsystem.h"
#include "VaCuusTestNullDocumentHost.h"
#include "VaCuusUIThread.h"
#include "VaCuusView.h"

#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/GameInstance.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_MakeArray.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/StructOnScope.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FVaCuusJsBlueprintTest, "VaCuus.Js.CallFunction.Blueprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FVaCuusJsBlueprintTest::RunTest(const FString& Parameters)
{
	// A C++ call bypasses both Blueprint visibility and the wildcard array pin that a user must wire.
	const FName Name = MakeUniqueObjectName(GetTransientPackage(), UBlueprint::StaticClass(), TEXT("BP_VaCuusJsTest"));
	TStrongObjectPtr<UBlueprint> BP(FKismetEditorUtilities::CreateBlueprint(
		UObject::StaticClass(), GetTransientPackage(), Name, BPTYPE_Normal));
	if (!TestNotNull(TEXT("Transient Blueprint"), BP.Get()))
	{
		return false;
	}
	UEdGraph* Graph = FBlueprintEditorUtils::CreateNewGraph(BP.Get(), TEXT("SendArguments"),
		UEdGraph::StaticClass(), UEdGraphSchema_K2::StaticClass());
	FBlueprintEditorUtils::AddFunctionGraph<UClass>(BP.Get(), Graph, true, nullptr);
	TArray<UK2Node_FunctionEntry*> Entries;
	Graph->GetNodesOfClass(Entries);
	if (!TestEqual(TEXT("One entry"), Entries.Num(), 1))
	{
		return false;
	}
	auto Call = [Graph](UFunction* Function)
	{
		FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
		UK2Node_CallFunction* Node = Creator.CreateNode();
		Node->SetFromFunction(Function);
		Creator.Finalize();
		return Node;
	};
	const UEdGraphSchema* Schema = Graph->GetSchema();
	FEdGraphPinType ViewType;
	ViewType.PinCategory = UEdGraphSchema_K2::PC_Object;
	ViewType.PinSubCategoryObject = UVaCuusView::StaticClass();
	UEdGraphPin* Target = Entries[0]->CreateUserDefinedPin(TEXT("View"), ViewType, EGPD_Output);
	UFunction* CallJs = UVaCuusView::StaticClass()->FindFunctionByName(GET_FUNCTION_NAME_CHECKED(UVaCuusView, CallJs));
	if (!TestTrue(TEXT("Call Js is on the view"), CallJs && CallJs->HasAnyFunctionFlags(FUNC_BlueprintCallable)))
	{
		return false;
	}
	UK2Node_CallFunction* Send = Call(CallJs);
	Schema->TrySetDefaultValue(*Send->FindPinChecked(TEXT("FunctionPath")), TEXT("vacuus.receive"));

	FGraphNodeCreator<UK2Node_MakeArray> ArrayCreator(*Graph);
	UK2Node_MakeArray* Array = ArrayCreator.CreateNode();
	Array->NumInputs = 4;
	ArrayCreator.Finalize();
	if (!TestTrue(TEXT("Exec"), Schema->TryCreateConnection(Entries[0]->FindPinChecked(UEdGraphSchema_K2::PN_Then),
			Send->FindPinChecked(UEdGraphSchema_K2::PN_Execute))) ||
		!TestTrue(TEXT("Target"), Schema->TryCreateConnection(Target, Send->FindPinChecked(UEdGraphSchema_K2::PN_Self))) ||
		!TestTrue(TEXT("Make Array to Args"), Schema->TryCreateConnection(Array->GetOutputPin(), Send->FindPinChecked(TEXT("Args")))))
	{
		return false;
	}

	auto Connect = [&](int32 Index, FName FunctionName, const TCHAR* Literal)
	{
		UFunction* Function = UVaCuusJsLibrary::StaticClass()->FindFunctionByName(FunctionName);
		if (!TestTrue(FunctionName.ToString(), Function && Function->HasAllFunctionFlags(
				FUNC_Static | FUNC_BlueprintPure | FUNC_BlueprintCallable)))
		{
			return false;
		}
		UK2Node_CallFunction* Node = Call(Function);
		if (Literal)
		{
			Schema->TrySetDefaultValue(*Node->FindPinChecked(TEXT("Value")), Literal);
		}
		return TestTrue(FunctionName.ToString(), Schema->TryCreateConnection(
			Node->FindPinChecked(UEdGraphSchema_K2::PN_ReturnValue), Array->FindPinChecked(Array->GetPinName(Index))));
	};
	if (!Connect(0, TEXT("MakeJsString"), TEXT("O'Brien")) || !Connect(1, TEXT("MakeJsNumber"), TEXT("42.5")) ||
		!Connect(2, TEXT("MakeJsBool"), TEXT("true")) || !Connect(3, TEXT("MakeJsNull"), nullptr))
	{
		return false;
	}
	FKismetEditorUtilities::CompileBlueprint(BP.Get());
	if (!TestTrue(TEXT("The wired Blueprint compiled"), BP->Status == BS_UpToDate))
	{
		return false;
	}
	TStrongObjectPtr<UObject> Instance(NewObject<UObject>(GetTransientPackage(), BP->GeneratedClass));
	UFunction* Run = Instance->FindFunction(Graph->GetFName());
	if (!TestNotNull(TEXT("Compiled function"), Run))
	{
		return false;
	}

	FObjectPropertyBase* ViewParameter = FindFProperty<FObjectPropertyBase>(Run, TEXT("View"));
	if (!TestNotNull(TEXT("Compiled View parameter"), ViewParameter))
	{
		return false;
	}

	FVaCuusModule& Module = FVaCuusModule::Get();
	if (!TestNull(TEXT("Test needs its own UI thread"), Module.GetUIThread()))
	{
		return false;
	}
	FVaCuusUIThread* Thread = Module.GetOrStartUIThread();
	if (!TestNotNull(TEXT("UI thread"), Thread))
	{
		return false;
	}
	ON_SCOPE_EXIT { Module.StopUIThread(); };
	TStrongObjectPtr<UGameInstance> Game(NewObject<UGameInstance>(GetTransientPackage()));
	TStrongObjectPtr<UVaCuusSubsystem> Subsystem(NewObject<UVaCuusSubsystem>(Game.Get()));
	UVaCuusView* View = Subsystem->CreateView(MakeUnique<FVaCuusTestNullDocumentHost>(), FIntPoint(320, 200));
	if (!TestNotNull(TEXT("View"), View))
	{
		return false;
	}
	ON_SCOPE_EXIT { Subsystem->DestroyView(View); };

	// Read back from QuickJS so a wrong kind, dropped null or reordered argument fails the test.
	AddExpectedMessagePlain(TEXT("BP arguments [\"O'Brien\",42.5,true,null]"), ELogVerbosity::Display,
		EAutomationExpectedMessageFlags::Contains, 1);
	// JSON.stringify would also write an undefined array element as null.
	View->ExecuteScript(TEXT("vacuus.receive = (...args) => { if (args[3] === null) ")
		TEXT("console.log('BP arguments', JSON.stringify(args)); };"));
	FStructOnScope Args(Run);
	ViewParameter->SetObjectPropertyValue_InContainer(Args.GetStructMemory(), View);
	Instance->ProcessEvent(Run, Args.GetStructMemory());
	const uint64 Before = Thread->GetFrameCount();
	Thread->Trigger();
	return TestTrue(TEXT("Call dispatched"), Thread->WaitForFrameCount(Before + 1, 5.0));
}

#endif // WITH_DEV_AUTOMATION_TESTS
