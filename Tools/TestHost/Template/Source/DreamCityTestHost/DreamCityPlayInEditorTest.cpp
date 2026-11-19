// Copyright DreamMoon. All Rights Reserved.

// Play in the editor over a sample city: its traffic, trains and people, given it as the shot tour gives them, run in the
// play world -- each there and moving -- and the library's example behaviour trees compile. Needs the host's maps, so it
// lives here, not in the plugin's tests (DreamCityHost.*).

#include "CoreMinimal.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityActor.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrains.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityVehicleSim.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "Misc/AutomationTest.h"
#include "StateTree.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditingSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace DreamCityPlayInEditorTest
{
	/** Where each vehicle, train and person of the play world was, by slot. */
	struct FState
	{
		TMap<int32, FVector> Vehicles;
		TMap<int32, double> Trains;
		TMap<int32, FVector> People;
		int32 Taken = 0;
	};

	void Gather(UWorld& World, FState& Out)
	{
		Out.Vehicles.Reset();
		Out.Trains.Reset();
		Out.People.Reset();
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (const UDreamCityTrafficComponent* Traffic = It->FindComponentByClass<UDreamCityTrafficComponent>(); Traffic && Traffic->GetSim())
			{
				const FDreamCityVehicleSim& Sim = *Traffic->GetSim();
				Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle&) { Out.Vehicles.Add(Slot, Sim.TransformOf(Slot, 1.0).GetLocation()); });
			}
			if (const UDreamCityTrainsComponent* Trains = It->FindComponentByClass<UDreamCityTrainsComponent>())
			{
				for (int32 Number = 0; Number < Trains->NumTrains(); ++Number)
				{
					FDreamCityTrainPlace Place;
					int32 Line = INDEX_NONE;
					int32 Train = INDEX_NONE;
					if (Trains->PlaceOfTrain(Number, Place, Line, Train))
					{
						Out.Trains.Add(Number, Place.Along);
					}
				}
			}
			if (const UDreamCityCrowdComponent* Crowd = It->FindComponentByClass<UDreamCityCrowdComponent>(); Crowd && Crowd->GetSim())
			{
				const FDreamCityCrowdSim& Sim = *Crowd->GetSim();
				Sim.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson&) { Out.People.Add(Slot, Sim.TransformOf(Slot, 1.0).GetLocation()); });
			}
		}
		++Out.Taken;
	}

	template <typename T, typename FMoved>
	int32 CountMoved(const TMap<int32, T>& Before, const TMap<int32, T>& After, FMoved Moved)
	{
		int32 Count = 0;
		for (const TPair<int32, T>& Each : After)
		{
			const T* Was = Before.Find(Each.Key);
			Count += Was && Moved(*Was, Each.Value) ? 1 : 0;
		}
		return Count;
	}
}

/** Takes where everything is in the play world once it has one; the first snapshot into Before, the next into After. */
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDreamCityTakePlayState, DreamCityPlayInEditorTest::FState*, State, FAutomationTestBase*, Test);
bool FDreamCityTakePlayState::Update()
{
	UWorld* Play = GEditor ? GEditor->PlayWorld.Get() : nullptr;
	if (!Play)
	{
		if (FPlatformTime::Seconds() - StartTime > 60.0)
		{
			Test->AddError(TEXT("no play world after a minute"));
			return true;
		}
		return false;
	}
	DreamCityPlayInEditorTest::Gather(*Play, *State);
	return true;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FDreamCityCheckPlayState, DreamCityPlayInEditorTest::FState*, Before, DreamCityPlayInEditorTest::FState*, After, FAutomationTestBase*, Test);
bool FDreamCityCheckPlayState::Update()
{
	using namespace DreamCityPlayInEditorTest;
	const int32 Cars = CountMoved(Before->Vehicles, After->Vehicles, [](const FVector& A, const FVector& B) { return FVector::Dist(A, B) > 100.0; });
	const int32 Trains = CountMoved(Before->Trains, After->Trains, [](const double A, const double B) { return FMath::Abs(A - B) > 100.0; });
	const int32 People = CountMoved(Before->People, After->People, [](const FVector& A, const FVector& B) { return FVector::Dist(A, B) > 50.0; });
	Test->AddInfo(FString::Printf(TEXT("vehicles %d (%d moved), trains %d (%d moved), people %d (%d moved)"),
		After->Vehicles.Num(), Cars, After->Trains.Num(), Trains, After->People.Num(), People));
	Test->TestTrue(TEXT("both snapshots taken in the play world"), Before->Taken == 1 && After->Taken == 1);
	Test->TestTrue(TEXT("vehicles on the roads, and moving"), After->Vehicles.Num() > 0 && Cars > 0);
	Test->TestTrue(TEXT("trains on the lines, and moving"), After->Trains.Num() > 0 && Trains > 0);
	Test->TestTrue(TEXT("people on the walks, and moving"), After->People.Num() > 0 && People > 0);
	delete Before;
	delete After;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlayInEditorTest, "DreamCityHost.PlayInEditor.ACitysTrafficTrainsAndPeopleRunInPlay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlayInEditorTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlayInEditorTest;
	if (!GEditor || !UEditorLoadingAndSavingUtils::LoadMap(TEXT("/Game/DreamCity/Tokyo_Map")))
	{
		AddError(TEXT("the Tokyo sample's map did not open"));
		return false;
	}
	UWorld* World = GEditor->GetEditorWorldContext().World();
	int32 Cities = 0;
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		++Cities;
		if (!It->FindComponentByClass<UDreamCityTrafficComponent>())
		{
			UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(*It, TEXT("PlayTraffic"));
			const TPair<const TCHAR*, EDreamCityVehicleRole> Types[] = {
				{ TEXT("/Game/Vehicle/vehCar_vehicle02/Mesh/SM_vehCar_vehicle02.SM_vehCar_vehicle02"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehBus_vehicle10/Mesh/SM_vehBus_vehicle10.SM_vehBus_vehicle10"), EDreamCityVehicleRole::Bus },
			};
			for (const TPair<const TCHAR*, EDreamCityVehicleRole>& Type : Types)
			{
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Type.Key))
				{
					FDreamCityVehicleType& Vehicle = Traffic->Vehicles.AddDefaulted_GetRef();
					Vehicle.Mesh = Mesh;
					Vehicle.Role = Type.Value;
				}
			}
			Traffic->SetupAttachment(It->GetRootComponent());
			It->AddInstanceComponent(Traffic);
			Traffic->RegisterComponent();
		}
		if (!It->FindComponentByClass<UDreamCityTrainsComponent>())
		{
			UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(*It, TEXT("PlayTrains"));
			Trains->SetupAttachment(It->GetRootComponent());
			It->AddInstanceComponent(Trains);
			Trains->RegisterComponent();
		}
		if (!It->FindComponentByClass<UDreamCityCrowdComponent>())
		{
			UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(*It, TEXT("PlayCrowd"));
			Crowd->bActors = false;
			Crowd->SetupAttachment(It->GetRootComponent());
			It->AddInstanceComponent(Crowd);
			Crowd->RegisterComponent();
		}
	}
	if (!TestEqual(TEXT("one city in the map"), Cities, 1))
	{
		return false;
	}
	FState* Before = new FState();
	FState* After = new FState();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityTakePlayState(Before, this));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(8.0f));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityTakePlayState(After, this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityCheckPlayState(Before, After, this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExampleTreesTest, "DreamCityHost.PlayInEditor.TheExampleBehaviourTreesCompile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityExampleTreesTest::RunTest(const FString& Parameters)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TEXT("/DreamCity/Behaviours"), Assets, /*bRecursive=*/true);
	int32 Trees = 0;
	for (const FAssetData& Asset : Assets)
	{
		UStateTree* Tree = Cast<UStateTree>(Asset.GetAsset());
		if (!Tree)
		{
			continue;
		}
		++Trees;
		FStateTreeCompilerLog Log;
		TestTrue(FString::Printf(TEXT("%s compiles"), *Asset.AssetName.ToString()), UStateTreeEditingSubsystem::CompileStateTree(Tree, Log));
	}
	TestTrue(FString::Printf(TEXT("the library's trees (%d)"), Trees), Trees >= 5);
	return true;
}

#endif
