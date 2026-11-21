// Copyright DreamMoon. All Rights Reserved.

// Points on what is put in a level by hand (UDreamCitySpotComponent): found with a city's, nearest first; a hand-placed bench
// sat on as the city's benches are; going where it goes; gone, or off, whoever held one told; and kept over a save, by path for
// one put in a level, by key for one a game makes as it runs.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCitySpotComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionSpotComponentTests
{
	/** An actor of World at Where, its root a spot component that Make sets up before it registers. */
	UDreamCitySpotComponent* PutDown(UWorld& World, const FTransform& Where, TFunctionRef<void(UDreamCitySpotComponent&)> Make)
	{
		AActor* Actor = World.SpawnActor<AActor>();
		UDreamCitySpotComponent* Spots = NewObject<UDreamCitySpotComponent>(Actor, TEXT("Spots"));
		Make(*Spots);
		Actor->SetRootComponent(Spots);
		Spots->SetWorldTransform(Where);
		Spots->RegisterComponent();
		return Spots;
	}

	/** One seat of its own, 45 cm up, facing its X. */
	void OneSeat(UDreamCitySpotComponent& Spots)
	{
		FDreamCitySpotPoint& Seat = Spots.Points.AddDefaulted_GetRef();
		Seat.Kind = DreamCity::Interaction::Seat;
		Seat.At = FVector(0.0, 0.0, 45.0);
	}

	TArray<FDreamCitySpot> SpotsOf(const UDreamCitySpotComponent& Spots)
	{
		TArray<FDreamCitySpot> Laid;
		Spots.LaySpots(Laid);
		return Laid;
	}
}

using namespace DreamCityInteractionSpotComponentTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractSpotComponentTest, "DreamCity.Interact.Spots.HandPlacedPointsAreFoundAndGoWhereTheyGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractSpotComponentTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction) || !TestNotNull(TEXT("its agents"), Agents))
	{
		return false;
	}
	Interaction->AddCity(*Data);
	TArray<FGameplayTag> Told;
	const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Told](const FDreamCityAgentEvent& Event)
	{
		if (Event.Payload.GetPtr<FDreamCitySpotEvent>())
		{
			Told.Add(Event.Tag);
		}
	});

	// A bench of the city's as it was made, unstretched: a hand-placed one of the same slot where it stands has its points.
	const FDreamCityInteractionData& Used = Data->Interaction;
	const int32 BenchTemplate = Used.Templates.IndexOfByPredicate([](const FDreamCityInteractionTemplate& Each) { return Each.Slot == TEXT("Bench"); });
	int32 Bench = INDEX_NONE;
	for (int32 Item = 0; Item < Used.Items.Num() && BenchTemplate != INDEX_NONE; ++Item)
	{
		if (Used.Items.Templates[Item] == BenchTemplate && FVector(Used.Items.Scales[Item]).Equals(FVector::OneVector, 1e-3))
		{
			Bench = Item;
			break;
		}
	}
	if (!TestTrue(TEXT("a bench of the city's"), Bench != INDEX_NONE))
	{
		return false;
	}
	UDreamCitySpotComponent* Placed = PutDown(World.Get(), Used.Items.TransformOf(Bench), [&](UDreamCitySpotComponent& Spots)
	{
		Spots.Kit = Used.Templates[BenchTemplate].Kit;
		Spots.Slot = TEXT("Bench");
	});
	const TArray<FDreamCitySpot> Theirs = DreamCityTests::Interaction::SpotsOf(*Data, Bench);
	const TArray<FDreamCitySpot> Ours = SpotsOf(*Placed);
	TestEqual(TEXT("as many points"), Ours.Num(), Theirs.Num());
	for (int32 Index = 0; Index < FMath::Min(Ours.Num(), Theirs.Num()); ++Index)
	{
		TestTrue(FString::Printf(TEXT("point %d where the city's is"), Index), Ours[Index].Transform.GetLocation().Equals(Theirs[Index].Transform.GetLocation(), 0.1));
		TestTrue(FString::Printf(TEXT("point %d facing as it does"), Index), Ours[Index].Transform.GetRotation().AngularDistance(Theirs[Index].Transform.GetRotation()) < FMath::DegreesToRadians(0.1));
		TestEqual(FString::Printf(TEXT("point %d of its kind"), Index), Ours[Index].Kind, Theirs[Index].Kind);
	}

	// A seat of its own a metre from the city's bench: found with the city's, nearest first.
	const FVector BenchSeat = Theirs[0].Transform.GetLocation();
	UDreamCitySpotComponent* Chair = PutDown(World.Get(), FTransform(BenchSeat + FVector(100.0, 0.0, -45.0)), OneSeat);
	FDreamCitySpotSearch Search;
	Search.Query.Location = BenchSeat + FVector(100.0, 0.0, 0.0);
	Search.Query.Radius = 400.0;
	Search.Query.Kinds = { DreamCity::Interaction::Seat };
	TArray<FDreamCityFoundSpot> Found;
	Interaction->FindSpots(Search, Found);
	TestTrue(TEXT("its own seat first"), !Found.IsEmpty() && Found[0].Component.Get() == Chair && Found[0].Distance < 1.0);
	TestTrue(TEXT("the city's and the other hand-placed bench's too"), Found.ContainsByPredicate([](const FDreamCityFoundSpot& Each) { return Each.City.IsValid(); })
		&& Found.ContainsByPredicate([Placed](const FDreamCityFoundSpot& Each) { return Each.Component.Get() == Placed; }));
	for (int32 Index = 1; Index < Found.Num(); ++Index)
	{
		TestTrue(TEXT("nearest first"), Found[Index - 1].Distance <= Found[Index].Distance);
	}

	// Moved, its point goes with it, and is found where it is.
	Chair->GetOwner()->SetActorLocation(Chair->GetComponentLocation() + FVector(3000.0, 0.0, 0.0));
	TestTrue(TEXT("its point moved"), SpotsOf(*Chair)[0].Transform.GetLocation().Equals(BenchSeat + FVector(3100.0, 0.0, 0.0), 0.1));
	Search.Query.Location = BenchSeat + FVector(3100.0, 0.0, 0.0);
	Search.Query.Radius = 100.0;
	Found.Reset();
	Interaction->FindSpots(Search, Found);
	TestTrue(TEXT("found where it is"), Found.ContainsByPredicate([Chair](const FDreamCityFoundSpot& Each) { return Each.Component.Get() == Chair && Each.Distance < 1.0; }));

	// Off for a reason of the game's, whoever sat there told; gone, whoever was on their way told.
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	const FDreamCitySpotRef OnBench(Placed->GetSource(), 0, 0);
	TestTrue(TEXT("sat on"), Interaction->Occupy(OnBench, Player));
	Placed->SetEnabled(2, false);
	TestTrue(TEXT("put off, told"), Interaction->StateOf(OnBench) == EDreamCitySpotState::Off && Told.Last(0) == DreamCity::Tags::SpotLost);
	Placed->SetEnabled(2, true);
	TestTrue(TEXT("on again"), Interaction->CanTake(OnBench, Player));
	const FDreamCitySpotRef OnChair(Chair->GetSource(), 0, 0);
	TestTrue(TEXT("on the way to the chair"), Interaction->Reserve(OnChair, Player, 3.0));
	Chair->GetOwner()->Destroy();
	TestTrue(TEXT("gone, told"), Told.Last(0) == DreamCity::Tags::SpotLost && Interaction->GetOccupancy().Num() == 0);
	Agents->OnAgentEvent.Remove(Hearing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractSpotSaveTest, "DreamCity.Interact.Spots.KeptOverASaveByPathOrByKey",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractSpotSaveTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction) || !TestNotNull(TEXT("its agents"), Agents))
	{
		return false;
	}
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	const FDreamCitySpotUser Aiko = FDreamCitySpotUser::OfCast(TEXT("Aiko"));

	// One as if put in the level, one a game made with a key: each kept by what it is called.
	UDreamCitySpotComponent* InLevel = PutDown(World.Get(), FTransform(FVector(0.0, 0.0, 0.0)), [](UDreamCitySpotComponent& Spots)
	{
		OneSeat(Spots);
		Spots.GetOwner()->bNetStartup = true;
	});
	UDreamCitySpotComponent* Made = PutDown(World.Get(), FTransform(FVector(500.0, 0.0, 0.0)), [](UDreamCitySpotComponent& Spots)
	{
		OneSeat(Spots);
		Spots.Key = TEXT("Plaza.Bench");
	});
	TestTrue(TEXT("each kept"), InLevel->IsKept() && Made->IsKept());
	Interaction->Occupy(FDreamCitySpotRef(InLevel->GetSource(), 0, 0), Player);
	Interaction->Reserve(FDreamCitySpotRef(Made->GetSource(), 0, 0), Aiko, 4.0);
	const FDreamCityAgentsState State = Agents->CaptureState();
	TestTrue(TEXT("the made one saved by its key"), State.Parts.ContainsByPredicate([](const FDreamCityAgentsPart& Each) { return Each.Key == TEXT("Plaza.Bench"); }));

	// Let go, and the made one gone; the save taken back: the level's at once, the made one's as the game makes it again.
	Interaction->ReleaseIf([](const FDreamCitySpotRef&, const FDreamCitySpotUser&) { return true; });
	Made->GetOwner()->Destroy();
	Agents->RestoreState(State);
	const FDreamCityOccupant* Sat = Interaction->FindHolder(FDreamCitySpotRef(InLevel->GetSource(), 0, 0));
	TestTrue(TEXT("the level's taken back"), Sat && Sat->User == Player && Sat->State == EDreamCitySpotState::Used);
	UDreamCitySpotComponent* Again = PutDown(World.Get(), FTransform(FVector(500.0, 0.0, 0.0)), [](UDreamCitySpotComponent& Spots)
	{
		OneSeat(Spots);
		Spots.Key = TEXT("Plaza.Bench");
	});
	const FDreamCityOccupant* Coming = Interaction->FindHolder(FDreamCitySpotRef(Again->GetSource(), 0, 0));
	TestTrue(TEXT("the made one's taken back as it comes"), Coming && Coming->User == Aiko && Coming->State == EDreamCitySpotState::Reserved);

	// Another of the same key is not kept, said.
	AddExpectedMessage(TEXT("DCI1006"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	UDreamCitySpotComponent* Twin = PutDown(World.Get(), FTransform(FVector(900.0, 0.0, 0.0)), [](UDreamCitySpotComponent& Spots)
	{
		OneSeat(Spots);
		Spots.Key = TEXT("Plaza.Bench");
	});
	TestFalse(TEXT("the twin not kept"), Twin->IsKept());
	TestTrue(TEXT("the first still"), Again->IsKept());
	return true;
}

#endif
