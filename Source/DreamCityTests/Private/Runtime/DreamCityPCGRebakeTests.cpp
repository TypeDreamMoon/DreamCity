// Copyright DreamMoon. All Rights Reserved.

#include "Data/PCGBasePointData.h"
#include "Data/PCGPolygon2DData.h"
#include "DreamCityBuildings.h"
#include "DreamCityCityLots.h"
#include "DreamCityExpandBuilding.h"
#include "DreamCityLotData.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGSettings.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPCGRebakeTests
{
	/** An ordinary PCG context, stepped with no time budget so a test can rebake between preparation and execution. */
	struct FSteppedElement
	{
		FPCGElementPtr Element;
		FPCGContext* Context = nullptr;

		FSteppedElement(UPCGSettings& Settings, const FPCGDataCollection& Inputs, UPCGComponent& Source)
		{
			FPCGDataCollection InputData = Inputs;
			DreamCityTests::AddInput(InputData, TEXT("Settings"), &Settings);
			Element = Settings.GetElement();
			Context = Element->Initialize(FPCGInitializeElementParams(&InputData, &Source, nullptr));
			Context->InitializeSettings();
			Context->AsyncState.NumAvailableTasks = 1;
			Context->AsyncState.EndTime = 0;
		}

		~FSteppedElement()
		{
			FPCGContext::Release(Context);
		}

		bool Prepare()
		{
			for (int32 Step = 0; Step < 8 && Context->CurrentPhase < EPCGExecutionPhase::Execute; ++Step)
			{
				if (Context->bIsPaused) { return false; }
				Element->Execute(Context);
			}
			return Context->CurrentPhase == EPCGExecutionPhase::Execute;
		}

		bool Finish(const int32 MaximumSteps)
		{
			for (int32 Step = 0; Step < MaximumSteps; ++Step)
			{
				if (Context->bIsPaused) { return false; }
				if (Element->Execute(Context)) { return true; }
			}
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPCGLotsRebakeTest, "DreamCity.Runtime.Expand.CityLotsFreezesItsSelectionBeforeWorkerExecution",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPCGLotsRebakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FBakedTown Town;
	if (!Town.Make(*this)) { return false; }
	TArray<FDreamCityLot> Expected;
	for (const int32 Index : DreamCity::LotsInBounds(*Town.Data, FBox(ForceInit)))
	{
		Expected.Add(Town.Data->Lots[Index]);
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const TStrongObjectPtr<UPCGComponent> Source(NewObject<UPCGComponent>(World->SpawnActor<AActor>()));
	Source->SetIsPartitioned(false);
	const TStrongObjectPtr<UDreamCityCityLotsSettings> Settings(NewObject<UDreamCityCityLotsSettings>());
	Settings->City = Town.Data.Get();
	Settings->bInBounds = false;
	Settings->bSynchronousLoad = true;
	DreamCityPCGRebakeTests::FSteppedElement Run(*Settings, {}, *Source);
	if (!TestTrue(TEXT("prepared the node before it executes"), Run.Prepare())) { return false; }
	Town.Data->Lots.Empty();
	Town.Data->Detached.Empty();
	++Town.Data->Revision;
	if (!TestTrue(TEXT("the prepared node finishes after its source lots were replaced"), Run.Finish(8))) { return false; }
	const TArray<FPCGTaggedData> Outputs = Run.Context->OutputData.GetInputsByPin(UDreamCityCityLotsSettings::LotsPin);
	if (!TestEqual(TEXT("the prepared selection is unchanged"), Outputs.Num(), Expected.Num())) { return false; }
	for (int32 Index = 0; Index < Outputs.Num(); ++Index)
	{
		FDreamCityLot Actual;
		const UPCGPolygon2DData* Polygon = Cast<UPCGPolygon2DData>(Outputs[Index].Data);
		TestTrue(TEXT("the original lot fields survive the rebake"), Polygon && DreamCity::PolygonToLot(*Polygon, Actual)
			&& FDreamCityLot::StaticStruct()->CompareScriptStruct(&Expected[Index], &Actual, PPF_None));
	}
	DreamCityPCGRebakeTests::FSteppedElement Next(*Settings, {}, *Source);
	TestTrue(TEXT("a new execution prepares the new empty revision"), Next.Prepare() && Next.Finish(8));
	TestTrue(TEXT("a new execution does not reuse the old selection"), Next.Context->OutputData.TaggedData.IsEmpty());
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPCGExpansionRebakeTest, "DreamCity.Runtime.Expand.TimeSlicesKeepOneExpansionAcrossSourceRebakes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPCGExpansionRebakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FBakedTown Town;
	if (!Town.Make(*this)) { return false; }
	const TArray<FDreamCityLot> Lots = Town.Data->Lots;
	TArray<int32> Expected;
	TArray<TStrongObjectPtr<UPCGPolygon2DData>> Polygons;
	FPCGDataCollection Inputs;
	for (const FDreamCityLot& Lot : Lots)
	{
		Expected.Add(Town.Data->IsDetached(Lot.Id) ? 0 : DreamCity::GrowBuilding(Lot, Town.Data->Expansion).Pieces.Num());
		Polygons.Emplace(DreamCity::LotToPolygon(Lot));
		AddInput(Inputs, UDreamCityExpandBuildingSettings::LotsPin, Polygons.Last().Get());
	}
	if (!TestTrue(TEXT("enough inputs to continue on another time slice"), Lots.Num() > 1)) { return false; }
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const TStrongObjectPtr<UPCGComponent> Source(NewObject<UPCGComponent>(World->SpawnActor<AActor>()));
	Source->SetIsPartitioned(false);
	const TStrongObjectPtr<UDreamCityExpandBuildingSettings> Settings(NewObject<UDreamCityExpandBuildingSettings>());
	Settings->City = Town.Data.Get();
	Settings->bSynchronousLoad = true;
	DreamCityPCGRebakeTests::FSteppedElement Run(*Settings, Inputs, *Source);
	if (!TestTrue(TEXT("prepared the original expansion"), Run.Prepare())) { return false; }
	Run.Element->Execute(Run.Context);
	TestEqual(TEXT("one lot grew before the rebake"), Run.Context->OutputData.TaggedData.Num(), 1);
	// Keep a nonempty but different grammar revision, avoiding a missing-grammar diagnostic while proving that later
	// slices do not consult it. Also detach every lot: the prepared set must remain the original detached set.
	for (FDreamCityGrammarIR& Grammar : Town.Data->Expansion.Grammars)
	{
		Grammar.Rules.Empty();
	}
	Town.Data->Detached.Empty();
	for (const FDreamCityLot& Lot : Lots)
	{
		Town.Data->Detached.AddDefaulted_GetRef().Lot = Lot.Id;
	}
	++Town.Data->Revision;
	if (!TestTrue(TEXT("all slices finish using the prepared revision"), Run.Finish(Lots.Num() + 8))) { return false; }
	const TArray<FPCGTaggedData> Outputs = Run.Context->OutputData.GetInputsByPin(UDreamCityExpandBuildingSettings::PiecesPin);
	if (!TestEqual(TEXT("one output for every input lot"), Outputs.Num(), Expected.Num())) { return false; }
	for (int32 Index = 0; Index < Outputs.Num(); ++Index)
	{
		const UPCGBasePointData* Points = Cast<UPCGBasePointData>(Outputs[Index].Data);
		TestTrue(TEXT("every slice used the original grammar and detached identities"), Points && Points->GetNumPoints() == Expected[Index]);
	}
	DreamCityPCGRebakeTests::FSteppedElement Next(*Settings, Inputs, *Source);
	TestTrue(TEXT("a subsequent execution sees the new revision"), Next.Prepare() && Next.Finish(Lots.Num() + 8));
	for (const FPCGTaggedData& Output : Next.Context->OutputData.TaggedData)
	{
		const UPCGBasePointData* Points = Cast<UPCGBasePointData>(Output.Data);
		TestTrue(TEXT("the new revision has detached every lot"), Points && Points->GetNumPoints() == 0);
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPCGSkewedBakeTest, "DreamCity.Runtime.Expand.ABakeBetweenCityLotsAndExpandBuildingIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPCGSkewedBakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FBakedTown Town;
	if (!Town.Make(*this)) { return false; }
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	const TStrongObjectPtr<UPCGComponent> Source(NewObject<UPCGComponent>(World->SpawnActor<AActor>()));
	Source->SetIsPartitioned(false);

	// City Lots takes the lots of the asset as it is at its bake.
	const TStrongObjectPtr<UDreamCityCityLotsSettings> LotsSettings(NewObject<UDreamCityCityLotsSettings>());
	LotsSettings->City = Town.Data.Get();
	LotsSettings->bInBounds = false;
	LotsSettings->bSynchronousLoad = true;
	DreamCityPCGRebakeTests::FSteppedElement Lots(*LotsSettings, {}, *Source);
	if (!TestTrue(TEXT("City Lots ran"), Lots.Prepare() && Lots.Finish(8))) { return false; }
	const TArray<FPCGTaggedData> Handed = Lots.Context->OutputData.GetInputsByPin(UDreamCityCityLotsSettings::LotsPin);
	if (!TestTrue(TEXT("and handed lots on"), Handed.Num() > 0)) { return false; }
	FPCGDataCollection Inputs;
	for (const FPCGTaggedData& Lot : Handed)
	{
		int32 Revision = INDEX_NONE;
		FString Path;
		TestTrue(TEXT("each lot says which bake it is of"), DreamCity::RevisionOfTags(Lot.Tags, Revision, Path) && Revision == Town.Data->Revision && Path == Town.Data->GetPathName());
		FPCGTaggedData& Tagged = Inputs.TaggedData.Emplace_GetRef();
		Tagged.Data = Lot.Data;
		Tagged.Pin = UDreamCityExpandBuildingSettings::LotsPin;
		Tagged.Tags = Lot.Tags;
	}

	// The asset is baked again before Expand Building takes it: said once, whatever the number of lots.
	++Town.Data->Revision;
	AddExpectedMessage(TEXT("baked again while the graph ran"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	const TStrongObjectPtr<UDreamCityExpandBuildingSettings> ExpandSettings(NewObject<UDreamCityExpandBuildingSettings>());
	ExpandSettings->City = Town.Data.Get();
	ExpandSettings->bSynchronousLoad = true;
	DreamCityPCGRebakeTests::FSteppedElement Expand(*ExpandSettings, Inputs, *Source);
	TestTrue(TEXT("Expand Building still grows the lots"), Expand.Prepare() && Expand.Finish(Handed.Num() + 8));
	TestEqual(TEXT("one output for every lot"), Expand.Context->OutputData.GetInputsByPin(UDreamCityExpandBuildingSettings::PiecesPin).Num(), Handed.Num());
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
