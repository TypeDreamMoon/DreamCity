// Copyright DreamMoon. All Rights Reserved.

// Play in the editor over a sample city: its traffic, trains and people, given it as the shot tour gives them, run in the
// play world -- each there and moving; its cars made Chaos vehicles, the one the view is brought beside is a body of its
// own and drives on its wheels; and the library's example behaviour trees compile and open in their editor. Needs the
// host's maps, so it lives here, not in the plugin's tests (DreamCityHost.*).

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
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "StateTree.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditingSubsystem.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"

namespace DreamCityPlayInEditorTest
{
	/** Where each vehicle, train and person of the play world was, by slot; and when, on the play world's clock. */
	struct FState
	{
		TMap<int32, FVector> Vehicles;
		TMap<int32, double> Trains;
		TMap<int32, FVector> People;
		int32 Taken = 0;
		double At = 0.0;
		uint64 Frame = 0;
	};

	/** How long, on the machine's clock, the play world is waited for -- to come, for its first vehicles, trains and people,
	 *  and for its own clock to run on -- before a test gives up: long, as a machine busy with other work plays slowly. */
	constexpr double WaitAtMost = 240.0;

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
		Out.At = World.GetTimeSeconds();
		Out.Frame = GFrameCounter;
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

	/** The car the vehicle tool makes of its test car (Tools/TestHost/README.md, A packaged game): a Chaos vehicle. */
	const TCHAR* const ChaosCar = TEXT("/Game/DreamCitySmoke/Vehicles/BP_Veh_TestCar.BP_Veh_TestCar_C");
	const TCHAR* const ChaosCarMesh = TEXT("/Game/DreamCitySmoke/Vehicles/SM_Veh_TestCar.SM_Veh_TestCar");

	/** Gives each city of World traffic of Cars, trains and people, as the shot tour does, where it has none; how many
	 *  cities there are. */
	int32 GiveCitiesPlay(UWorld& World, const TArray<FDreamCityVehicleType>& Cars)
	{
		int32 Cities = 0;
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			++Cities;
			if (!It->FindComponentByClass<UDreamCityTrafficComponent>())
			{
				UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(*It, TEXT("PlayTraffic"));
				Traffic->Vehicles = Cars;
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
		return Cities;
	}

	/** A type of the traffic's vehicles: Mesh far off, Actor near the players where given. */
	FDreamCityVehicleType TypeOf(UStaticMesh* Mesh, const EDreamCityVehicleRole Role, UClass* Actor = nullptr)
	{
		FDreamCityVehicleType Type;
		Type.Mesh = Mesh;
		Type.Role = Role;
		Type.Actor = Actor;
		return Type;
	}

	/** The car the view follows in play: its traffic and slot, how long it has been followed, how long a body of its own,
	 *  where it was as it became one and the furthest from there it has gone since, the fastest it went as one, and how upright
	 *  it stood at worst. */
	struct FFollowed
	{
		TWeakObjectPtr<UDreamCityTrafficComponent> Traffic;
		int32 Slot = INDEX_NONE;
		double Fastest = 0.0;
		double Followed = 0.0;
		double AsBody = 0.0;
		TOptional<FVector> BodyFrom;
		double Furthest = 0.0;
		double LeastUp = 1.0;

		/** The play world's clock when last looked at: what is followed is counted on it, frames that played no time adding none. */
		double LastAt = -1.0;
	};

	/** The play world's city traffic with a car of Class the traffic has made an actor; that car's slot. */
	UDreamCityTrafficComponent* CarOf(UWorld& World, const UClass* Class, int32& OutSlot)
	{
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			UDreamCityTrafficComponent* Traffic = It->FindComponentByClass<UDreamCityTrafficComponent>();
			if (!Traffic || !Traffic->GetSim())
			{
				continue;
			}
			for (int32 Slot = 0; Slot < Traffic->GetSim()->GetVehicles().Slots(); ++Slot)
			{
				const AActor* Actor = Traffic->GetSim()->GetVehicles().IsAlive(Slot) ? Traffic->GetVehicleActor(Slot) : nullptr;
				if (Actor && Actor->IsA(Class) && Traffic->GetSim()->GetVehicles()[Slot].Speed > 300.0)
				{
					OutSlot = Slot;
					return Traffic;
				}
			}
		}
		return nullptr;
	}
}

/** Takes where everything is in the play world once it has one -- and, bFirst, once its first vehicles, trains and people
 *  are out, or 30 s of its own clock have gone by: what is taken before anything is out has nothing to have moved. The first
 *  snapshot into Before, the next into After. */
DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FDreamCityTakePlayState, DreamCityPlayInEditorTest::FState*, State, bool, bFirst, FAutomationTestBase*, Test);

bool FDreamCityTakePlayState::Update()
{
	using namespace DreamCityPlayInEditorTest;
	UWorld* Play = GEditor ? GEditor->PlayWorld.Get() : nullptr;
	const bool bLate = FPlatformTime::Seconds() - StartTime > WaitAtMost;
	if (!Play)
	{
		if (bLate)
		{
			Test->AddError(FString::Printf(TEXT("no play world after %.0f s"), WaitAtMost));
			return true;
		}
		return false;
	}
	FState Now;
	Gather(*Play, Now);
	const bool bOut = !Now.Vehicles.IsEmpty() && !Now.Trains.IsEmpty() && !Now.People.IsEmpty();
	if (bFirst && !bOut && Play->GetTimeSeconds() < 30.0 && !bLate)
	{
		return false;
	}
	const int32 Taken = State->Taken;
	*State = MoveTemp(Now);
	State->Taken = Taken + 1;
	return true;
}

/** Waits for the play world's own clock to run Seconds on from Since's snapshot: what a busy machine plays slower, it waits the
 *  longer for, as its frames come fewer. */
DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FDreamCityWaitPlayTime, DreamCityPlayInEditorTest::FState*, Since, double, Seconds, FAutomationTestBase*, Test);

bool FDreamCityWaitPlayTime::Update()
{
	using namespace DreamCityPlayInEditorTest;
	const UWorld* Play = GEditor ? GEditor->PlayWorld.Get() : nullptr;
	if (Play && Play->GetTimeSeconds() - Since->At >= Seconds)
	{
		return true;
	}
	if (FPlatformTime::Seconds() - StartTime > WaitAtMost)
	{
		Test->AddError(FString::Printf(TEXT("the play world's clock ran %.1f s of %.0f in %.0f s"), Play ? Play->GetTimeSeconds() - Since->At : 0.0, Seconds, WaitAtMost));
		return true;
	}
	return false;
}

DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FDreamCityCheckPlayState, DreamCityPlayInEditorTest::FState*, Before, DreamCityPlayInEditorTest::FState*, After, FAutomationTestBase*, Test);
bool FDreamCityCheckPlayState::Update()
{
	using namespace DreamCityPlayInEditorTest;
	const int32 Cars = CountMoved(Before->Vehicles, After->Vehicles, [](const FVector& A, const FVector& B) { return FVector::Dist(A, B) > 100.0; });
	const int32 Trains = CountMoved(Before->Trains, After->Trains, [](const double A, const double B) { return FMath::Abs(A - B) > 100.0; });
	const int32 People = CountMoved(Before->People, After->People, [](const FVector& A, const FVector& B) { return FVector::Dist(A, B) > 50.0; });
	// How far the play ran between the two looks: a play stalled -- loading, streaming, compiling shaders -- says so here.
	Test->AddInfo(FString::Printf(TEXT("vehicles %d (%d moved), trains %d (%d moved), people %d (%d moved), over %.1f s of play in %llu frames"),
		After->Vehicles.Num(), Cars, After->Trains.Num(), Trains, After->People.Num(), People, After->At - Before->At, After->Frame - Before->Frame));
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
	TArray<FDreamCityVehicleType> Cars;
	const TPair<const TCHAR*, EDreamCityVehicleRole> Types[] = {
		{ TEXT("/Game/Vehicle/vehCar_vehicle02/Mesh/SM_vehCar_vehicle02.SM_vehCar_vehicle02"), EDreamCityVehicleRole::Car },
		{ TEXT("/Game/Vehicle/vehBus_vehicle10/Mesh/SM_vehBus_vehicle10.SM_vehBus_vehicle10"), EDreamCityVehicleRole::Bus },
	};
	for (const TPair<const TCHAR*, EDreamCityVehicleRole>& Type : Types)
	{
		if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Type.Key))
		{
			Cars.Add(TypeOf(Mesh, Type.Value));
		}
	}
	if (!TestEqual(TEXT("one city in the map"), GiveCitiesPlay(*GEditor->GetEditorWorldContext().World(), Cars), 1))
	{
		return false;
	}
	FState* Before = new FState();
	FState* After = new FState();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityTakePlayState(Before, true, this));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityWaitPlayTime(Before, 8.0, this));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityTakePlayState(After, false, this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityCheckPlayState(Before, After, this));
	return true;
}

/** Brings the play world's view beside one of the traffic's cars of Class going along, and keeps it there, following, for
 *  Seconds: what the car does meanwhile into Followed. */
DEFINE_LATENT_AUTOMATION_COMMAND_FOUR_PARAMETER(FDreamCityFollowCar, DreamCityPlayInEditorTest::FFollowed*, Followed, UClass*, Class, double, Seconds, FAutomationTestBase*, Test);
bool FDreamCityFollowCar::Update()
{
	using namespace DreamCityPlayInEditorTest;
	UWorld* Play = GEditor ? GEditor->PlayWorld.Get() : nullptr;
	APlayerController* Player = Play ? Play->GetFirstPlayerController() : nullptr;
	APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	UDreamCityTrafficComponent* Traffic = Followed->Traffic.Get();
	const bool bStill = Pawn && Traffic && Traffic->GetSim() && Traffic->GetSim()->GetVehicles().IsAlive(Followed->Slot) && Traffic->GetVehicleActor(Followed->Slot);
	if (!bStill)
	{
		// None followed yet, or the one followed gone: another going along, wherever the view is.
		int32 Slot = INDEX_NONE;
		Traffic = Pawn ? CarOf(*Play, Class, Slot) : nullptr;
		if (!Traffic)
		{
			if (FPlatformTime::Seconds() - StartTime > WaitAtMost)
			{
				Test->AddError(FString::Printf(TEXT("no car of the traffic's an actor going along within %.0f s of play"), WaitAtMost));
				return true;
			}
			if (!Pawn)
			{
				return false;
			}
			// Where the play starts no car may be near enough to be an actor: the view to one going along, as numbers.
			for (TActorIterator<ADreamCityActor> It(Play); It; ++It)
			{
				const UDreamCityTrafficComponent* Any = It->FindComponentByClass<UDreamCityTrafficComponent>();
				const FDreamCityVehicleSim* Sim = Any ? Any->GetSim() : nullptr;
				int32 Going = INDEX_NONE;
				if (Sim)
				{
					Sim->GetVehicles().ForEach([&Going](const int32 Each, const FDreamCityVehicle& Vehicle) { Going = Going == INDEX_NONE && Vehicle.Speed > 300.0 ? Each : Going; });
				}
				if (Going != INDEX_NONE)
				{
					Pawn->SetActorLocation(Sim->TransformOf(Going, 1.0).GetLocation() + FVector(0.0, 0.0, 1000.0), false, nullptr, ETeleportType::TeleportPhysics);
					break;
				}
			}
			return false;
		}
		*Followed = FFollowed();
		Followed->Traffic = Traffic;
		Followed->Slot = Slot;
	}
	// The view 8 m to the car's side, 3 m up, looking at it.
	const AActor* Car = Traffic->GetVehicleActor(Followed->Slot);
	const FTransform Frame = Car->GetActorTransform();
	const FVector View = Frame.GetLocation() + Frame.GetUnitAxis(EAxis::Y) * 800.0 + FVector(0.0, 0.0, 300.0);
	Pawn->SetActorLocation(View, false, nullptr, ETeleportType::TeleportPhysics);
	Player->SetControlRotation((Frame.GetLocation() - View).Rotation());
	// By the play world's own clock: a world not ticking keeps its last step, which counted each frame would follow nothing.
	const double Step = Followed->LastAt < 0.0 ? 0.0 : Play->GetTimeSeconds() - Followed->LastAt;
	Followed->LastAt = Play->GetTimeSeconds();
	if (FPlatformTime::Seconds() - StartTime > WaitAtMost)
	{
		Test->AddError(FString::Printf(TEXT("the play world's clock ran %.1f s of %.0f following a car in %.0f s"), Followed->Followed, Seconds, WaitAtMost));
		return true;
	}
	Followed->Followed += Step;
	if (Traffic->GetVehicleMode(Followed->Slot) == EDreamCityVehicleMode::Physics)
	{
		Followed->AsBody += Step;
		if (!Followed->BodyFrom.IsSet())
		{
			Followed->BodyFrom = Frame.GetLocation();
		}
		Followed->Furthest = FMath::Max(Followed->Furthest, FVector::Dist2D(Frame.GetLocation(), Followed->BodyFrom.GetValue()));
		Followed->Fastest = FMath::Max(Followed->Fastest, Car->GetVelocity().Size2D());
		Followed->LeastUp = FMath::Min(Followed->LeastUp, Frame.GetUnitAxis(EAxis::Z).Z);
	}
	return Followed->Followed >= Seconds;
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FDreamCityCheckFollowedCar, DreamCityPlayInEditorTest::FFollowed*, Followed, FAutomationTestBase*, Test);
bool FDreamCityCheckFollowedCar::Update()
{
	Test->AddInfo(FString::Printf(TEXT("followed %.1f s, %.1f s of them a body, which went %.1f m at up to %.0f km/h; upright %.2f at worst"), Followed->Followed,
		Followed->AsBody, Followed->Furthest / 100.0, Followed->Fastest * 0.036, Followed->LeastUp));
	Test->TestTrue(FString::Printf(TEXT("beside the view, the car was a body of its own: %.1f s of %.1f"), Followed->AsBody, Followed->Followed), Followed->AsBody > 2.0);
	Test->TestTrue(FString::Printf(TEXT("and drove along as one: %.1f m"), Followed->Furthest / 100.0), Followed->Furthest > 300.0);
	Test->TestTrue(FString::Printf(TEXT("on its wheels: upright %.2f at worst"), Followed->LeastUp), Followed->LeastUp > 0.9);
	delete Followed;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlayInEditorChaosTest, "DreamCityHost.PlayInEditor.BesideTheViewATrafficCarIsAChaosBodyThatDrives",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlayInEditorChaosTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlayInEditorTest;
	UClass* Class = LoadObject<UClass>(nullptr, ChaosCar, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, ChaosCarMesh, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Class || !Mesh)
	{
		AddInfo(TEXT("the vehicle tool has not made its test car in this host (/Game/DreamCitySmoke/Vehicles): no Chaos car to drive"));
		return true;
	}
	if (!GEditor || !UEditorLoadingAndSavingUtils::LoadMap(TEXT("/Game/DreamCity/Tokyo_Map")))
	{
		AddError(TEXT("the Tokyo sample's map did not open"));
		return false;
	}
	if (!TestEqual(TEXT("one city in the map"), GiveCitiesPlay(*GEditor->GetEditorWorldContext().World(), { TypeOf(Mesh, EDreamCityVehicleRole::Car, Class) }), 1))
	{
		return false;
	}
	FFollowed* Followed = new FFollowed();
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityFollowCar(Followed, Class, 8.0, this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FDreamCityCheckFollowedCar(Followed, this));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExampleTreesOpenTest, "DreamCityHost.PlayInEditor.TheExampleBehaviourTreesOpenInTheirEditor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityExampleTreesOpenTest::RunTest(const FString& Parameters)
{
	UAssetEditorSubsystem* Editors = GEditor ? GEditor->GetEditorSubsystem<UAssetEditorSubsystem>() : nullptr;
	if (!TestNotNull(TEXT("the editor's asset editors"), Editors))
	{
		return false;
	}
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
		// Opened as a person opens it, an error it logs fails the test; closed again.
		const bool bOpened = Editors->OpenEditorForAsset(Tree);
		IAssetEditorInstance* Editor = Editors->FindEditorForAsset(Tree, /*bFocusIfOpen*/ false);
		TestTrue(FString::Printf(TEXT("%s opens in its editor (%s)"), *Asset.AssetName.ToString(), Editor ? *Editor->GetEditorName().ToString() : TEXT("none")), bOpened && Editor);
		Editors->CloseAllEditorsForAsset(Tree);
	}
	TestTrue(FString::Printf(TEXT("the library's trees (%d)"), Trees), Trees >= 5);
	return true;
}

#endif
