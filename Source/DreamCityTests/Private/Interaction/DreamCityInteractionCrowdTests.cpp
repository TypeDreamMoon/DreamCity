// Copyright DreamMoon. All Rights Reserved.

// A crowd's people going to the city's seats hold them in the world's one table: two crowds and a player share it, nobody
// taking what another has; one put off the seat they went to goes to another; and the same seed holds the same seats.

#include "Animation/AnimSequenceBase.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionCrowdTests
{
	/** A crowd of Data's going to seats at every hour and staying there long, seen from above the town. */
	UDreamCityCrowdComponent* MakeCrowd(AActor& Holder, UDreamCityData& Data, const int32 Seed)
	{
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(&Holder);
		Crowd->City = &Data;
		Crowd->bActors = false;
		Crowd->MaxPeople = 40;
		Crowd->Seed = Seed;
		Crowd->TripShare = 1.0f;
		Crowd->MinTripDistance = 0.0f;
		Crowd->MinStay = 600.0f;
		Crowd->MaxStay = 600.0f;
		Crowd->Trips.Reset();
		FDreamCityTripHours& Hours = Crowd->Trips.AddDefaulted_GetRef();
		Hours.Goals.Add(TEXT("seat"), 1.0f);
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(10000.0, 10000.0, 1000.0);
		Viewer.Forward = FVector::UpVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
		Crowd->SetViewers({ Viewer });
		Crowd->RegisterComponent();
		return Crowd;
	}

	/** Who holds which point, in the order of the points: "source/item/point kind number". */
	TArray<FString> Held(const UDreamCityInteractionSubsystem& Interaction)
	{
		TArray<FString> Out;
		Interaction.GetOccupancy().ForEach([&Out](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Holder)
		{
			Out.Add(FString::Printf(TEXT("%s %s %d"), *Spot.ToString(), *Holder.User.ToString(), int32(Holder.State)));
		});
		Out.Sort();
		return Out;
	}

	/** One run of a crowd of Seed for Frames tenths of a second, a player sat on Player's seat first; what is held then. */
	TArray<FString> Run(UDreamCityData& Data, const int32 Seed, const int32 Frames)
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, Data, Seed);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		return Interaction ? Held(*Interaction) : TArray<FString>();
	}
}

using namespace DreamCityInteractionCrowdTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdTest, "DreamCity.Interact.Crowd.PeopleHoldTheSeatsTheyGoTo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}

	// A player sat on one seat before anyone comes.
	FDreamCitySpotSearch Search;
	Search.City = Data.Get();
	Search.Query.Location = FVector(10000.0, 10000.0, 0.0);
	Search.Query.Radius = 1e7;
	Search.Query.Kinds = { DreamCity::Interaction::Seat };
	Search.Query.Max = 1;
	TArray<FDreamCityFoundSpot> Found;
	Interaction->FindSpots(Search, Found);
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	if (!TestTrue(TEXT("a seat for the player"), Found.Num() == 1 && Interaction->Occupy(Found[0].Ref, Player)))
	{
		return false;
	}
	const FDreamCitySpotRef PlayerSeat = Found[0].Ref;

	// Two crowds of the town, going to its seats.
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* First = MakeCrowd(*Holder, *Data, 1);
	UDreamCityCrowdComponent* Second = MakeCrowd(*Holder, *Data, 2);
	int32 MostFirst = 0;
	int32 MostSecond = 0;
	bool bPlayerKept = true;
	for (int32 Frame = 0; Frame < 300; ++Frame)
	{
		World.Tick(0.1f);
		First->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Second->TickComponent(0.1f, LEVELTICK_All, nullptr);
		int32 OfFirst = 0;
		int32 OfSecond = 0;
		Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Each)
		{
			OfFirst += Each.User.Kind == EDreamCitySpotUserKind::Person && Each.User.Object.Get() == First ? 1 : 0;
			OfSecond += Each.User.Kind == EDreamCitySpotUserKind::Person && Each.User.Object.Get() == Second ? 1 : 0;
		});
		MostFirst = FMath::Max(MostFirst, OfFirst);
		MostSecond = FMath::Max(MostSecond, OfSecond);
		const FDreamCityOccupant* Sat = Interaction->FindHolder(PlayerSeat);
		bPlayerKept &= Sat && Sat->User == Player;
	}
	TestTrue(FString::Printf(TEXT("the first crowd's people hold seats (%d at most)"), MostFirst), MostFirst > 0);
	TestTrue(FString::Printf(TEXT("and the second's (%d at most)"), MostSecond), MostSecond > 0);
	TestTrue(TEXT("the player's seat the player's all along"), bPlayerKept);

	// Someone on their way to a seat put off it by the player: they go to another, holding one at most.
	FDreamCitySpotRef Reserved;
	FDreamCitySpotUser Whose;
	Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Each)
	{
		if (!Reserved.IsValid() && Each.State == EDreamCitySpotState::Reserved && Each.User.Object.Get() == First)
		{
			Reserved = Spot;
			Whose = Each.User;
		}
	});
	if (Reserved.IsValid())
	{
		Interaction->Release(PlayerSeat, Player);
		TestTrue(TEXT("the player takes it"), Interaction->Reserve(Reserved, Player, 5.0));
		for (int32 Frame = 0; Frame < 30; ++Frame)
		{
			World.Tick(0.1f);
			First->TickComponent(0.1f, LEVELTICK_All, nullptr);
			Second->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		const TArray<FDreamCitySpotRef> Theirs = Interaction->GetOccupancy().HeldBy(Whose);
		TestTrue(TEXT("one put off holds one other at most"), Theirs.Num() <= 1 && !Theirs.Contains(Reserved));
		TestTrue(TEXT("the player's now"), Interaction->FindHolder(Reserved) && Interaction->FindHolder(Reserved)->User == Player);
	}
	else
	{
		AddWarning(TEXT("nobody of the first crowd on their way to a seat to put off"));
	}

	// Thrown away to be made again, a crowd lets go of all its people held; the other's as they were.
	First->Restart();
	int32 Left = 0;
	int32 Others = 0;
	Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef&, const FDreamCityOccupant& Each)
	{
		Left += Each.User.Object.Get() == First ? 1 : 0;
		Others += Each.User.Object.Get() == Second ? 1 : 0;
	});
	TestEqual(TEXT("what the crowd thrown away held let go"), Left, 0);
	TestTrue(TEXT("the other crowd's held still"), Others > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdSameTest, "DreamCity.Interact.Crowd.TheSameSeedHoldsTheSameSeats",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdSameTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	const TArray<FString> Once = Run(*Data, 3, 200);
	const TArray<FString> Again = Run(*Data, 3, 200);
	TestTrue(FString::Printf(TEXT("seats held (%d)"), Once.Num()), Once.Num() > 0);
	TestTrue(TEXT("the same seats, by the same people"), Once == Again);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdNearSitTest, "DreamCity.Interact.Crowd.NearThePlayersPeopleSitByTheirTypesPose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdNearSitTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	UStaticMesh* Figure = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UAnimSequenceBase* Loop = LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	if (!Data || !TestTrue(TEXT("a figure and a loop to sit by"), Figure && Loop))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data.Get();
	Crowd->MaxPeople = 40;
	Crowd->TripShare = 1.0f;
	Crowd->MinTripDistance = 0.0f;
	Crowd->MinStay = 600.0f;
	Crowd->MaxStay = 600.0f;
	Crowd->ActorRadius = 20000.0f;
	Crowd->Trips.Reset();
	Crowd->Trips.AddDefaulted_GetRef().Goals.Add(TEXT("seat"), 1.0f);
	// Two types alike but for how they sit: the first by a loop, the second by nothing.
	FDreamCityPersonType& Sitter = Crowd->People.AddDefaulted_GetRef();
	Sitter.Mesh = Figure;
	FDreamCityPersonPose& Pose = Sitter.Poses.AddDefaulted_GetRef();
	Pose.Kind = DreamCity::Interaction::Seat;
	Pose.Loop = Loop;
	FDreamCityPersonType& Stander = Crowd->People.AddDefaulted_GetRef();
	Stander.Mesh = Figure;
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(10000.0, 7500.0, 170.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	Crowd->SetViewers({ Viewer });
	Crowd->RegisterComponent();
	bool bSatByLoop = false;
	bool bStoodBy = false;
	for (int32 Frame = 0; Frame < 1800 && !(bSatByLoop && bStoodBy); ++Frame)
	{
		World.Tick(0.1f);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Crowd->GetSim()->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			const IDreamCityCrowdPerson* Actor = Cast<IDreamCityCrowdPerson>(Crowd->GetPersonActor(Slot));
			if (!Actor || Person.AtSpot.Stage != EDreamCityAtSpot::There)
			{
				return;
			}
			const FVector Feet = Actor->GetCrowdFeet().GetLocation();
			if (Person.Kind == 0)
			{
				bSatByLoop |= Feet.Equals(Person.AtSpot.Point.GetLocation(), 2.0);
			}
			else
			{
				bStoodBy |= FVector::Dist2D(Feet, Person.AtSpot.Way) < 2.0 && FMath::Abs(Feet.Z - Person.AtSpot.Way.Z) < 2.0;
			}
		});
	}
	TestTrue(TEXT("near the players, one with a pose for a seat sits on it, their feet at its point"), bSatByLoop);
	TestTrue(TEXT("one with none stands by it, holding it"), bStoodBy);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdHandoffTest, "DreamCity.Interact.Crowd.SatFarOffTheyAreSatNearAndBackTheSeatTheirsAllAlong",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdHandoffTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	UStaticMesh* Figure = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UAnimSequenceBase* Loop = LoadObject<UAnimSequenceBase>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	if (!Data || !TestTrue(TEXT("a figure and a loop to sit by"), Figure && Loop))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, 5);
	Crowd->bActors = true;
	Crowd->ActorRadius = 1000.0f;
	FDreamCityPersonType& Sitter = Crowd->People.AddDefaulted_GetRef();
	Sitter.Mesh = Figure;
	FDreamCityPersonPose& Pose = Sitter.Poses.AddDefaulted_GetRef();
	Pose.Kind = DreamCity::Interaction::Seat;
	Pose.Loop = Loop;
	Crowd->Restart();
	const auto Tick = [&](const int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
	};
	// Someone sat far off, nobody near them.
	int32 Slot = INDEX_NONE;
	for (int32 Tries = 0; Tries < 12 && Slot == INDEX_NONE; ++Tries)
	{
		Tick(100);
		Crowd->GetSim()->GetPeople().ForEach([&](const int32 Each, const FDreamCityPerson& Person)
		{
			Slot = Slot == INDEX_NONE && Person.AtSpot.Stage == EDreamCityAtSpot::There && !Crowd->GetPersonActor(Each) ? Each : Slot;
		});
	}
	if (!TestTrue(TEXT("someone sat far off"), Slot != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityPerson Sat = Crowd->GetSim()->GetPeople()[Slot];
	const FDreamCitySpotUser Who = FDreamCitySpotUser::OfPerson(Crowd, int32(Sat.Number));
	const FDreamCitySpotRef Seat = Interaction->HeldBy(Who);
	TestTrue(TEXT("their seat in use by them"), Seat.IsValid() && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);

	// A player comes up: they become an actor sat on it at once, the seat theirs still.
	FDreamCityViewer Viewer;
	Viewer.Location = Sat.AtSpot.Point.GetLocation() + FVector(300.0, 0.0, 120.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	Crowd->SetViewers({ Viewer });
	Tick(1);
	const IDreamCityCrowdPerson* Near = Cast<IDreamCityCrowdPerson>(Crowd->GetPersonActor(Slot));
	TestTrue(TEXT("near, an actor"), Near != nullptr);
	TestTrue(TEXT("sat as they come near, their feet at the seat"), Near && Near->GetCrowdFeet().GetLocation().Equals(Sat.AtSpot.Point.GetLocation(), 2.0));
	TestTrue(TEXT("the seat theirs as they come near"), Interaction->HeldBy(Who) == Seat && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);
	Tick(20);
	TestTrue(TEXT("and sat on"), Crowd->GetSim()->GetPeople()[Slot].AtSpot.Stage == EDreamCityAtSpot::There && Interaction->HeldBy(Who) == Seat);

	// The player goes: drawn far off sat again, the seat theirs all along.
	Viewer.Location = FVector(10000.0, 10000.0, 1000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	Crowd->SetViewers({ Viewer });
	Tick(1);
	TestTrue(TEXT("far again, no actor"), Crowd->GetPersonActor(Slot) == nullptr);
	const UInstancedStaticMeshComponent* Figures = Crowd->GetMeshes().IsEmpty() ? nullptr : Crowd->GetMeshes()[0].Get();
	bool bDrawnSat = false;
	for (int32 Instance = 0; Figures && Instance < Figures->GetInstanceCount(); ++Instance)
	{
		FTransform Placed;
		Figures->GetInstanceTransform(Instance, Placed, /*bWorldSpace*/ true);
		bDrawnSat |= FVector::Dist2D(Placed.GetLocation(), Sat.AtSpot.Point.GetLocation()) < 1.0 && Figures->PerInstanceSMCustomData[Instance * 3 + 2] == 1.0f;
	}
	TestTrue(TEXT("drawn sat at the seat"), bDrawnSat);
	TestTrue(TEXT("the seat theirs all along"), Interaction->HeldBy(Who) == Seat && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdSitTest, "DreamCity.Interact.Crowd.PeopleSitOnTheSeatsTheyHoldAndGetUpAsTheyGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdSitTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, 4);
	const auto Tick = [&](const int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
	};
	// Someone sat: at their seat's point, facing as it does, sitting, the seat in use by them.
	int32 Sitting = INDEX_NONE;
	for (int32 Tries = 0; Tries < 12 && Sitting == INDEX_NONE; ++Tries)
	{
		Tick(100);
		Crowd->GetSim()->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (Sitting == INDEX_NONE && Person.AtSpot.Stage == EDreamCityAtSpot::There && Person.AtSpot.Pose == 1)
			{
				Sitting = Slot;
			}
		});
	}
	if (!TestTrue(TEXT("someone sits"), Sitting != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityPerson Sat = Crowd->GetSim()->GetPeople()[Sitting];
	const FTransform Drawn = Crowd->GetSim()->TransformOf(Sitting, 1.0);
	TestTrue(TEXT("on the point"), Drawn.GetLocation().Equals(Sat.AtSpot.Point.GetLocation(), 0.5));
	TestTrue(TEXT("facing as it does"), Drawn.GetRotation().AngularDistance(Sat.AtSpot.Point.GetRotation()) < 0.01);
	TestTrue(TEXT("sitting, as drawn"), FDreamCityCrowdSim::PoseOf(Sat) == 1);
	TestTrue(TEXT("stood still only from when they sat"), Sat.Standing <= 10.05);
	// Far off, drawn at the seat sitting, still: the engine's figure has no frame for it, so it is a little lower.
	const UInstancedStaticMeshComponent* Figures = Crowd->GetMeshes().IsEmpty() ? nullptr : Crowd->GetMeshes()[0].Get();
	int32 Figure = INDEX_NONE;
	for (int32 Instance = 0; Figures && Instance < Figures->GetInstanceCount() && Figure == INDEX_NONE; ++Instance)
	{
		FTransform Placed;
		Figures->GetInstanceTransform(Instance, Placed, /*bWorldSpace*/ true);
		Figure = FVector::Dist2D(Placed.GetLocation(), Sat.AtSpot.Point.GetLocation()) < 1.0 ? Instance : INDEX_NONE;
	}
	if (TestTrue(TEXT("drawn far off at the seat"), Figure != INDEX_NONE) && TestEqual(TEXT("three floats an instance"), Figures->NumCustomDataFloats, 3))
	{
		FTransform Placed;
		Figures->GetInstanceTransform(Figure, Placed, /*bWorldSpace*/ true);
		const TArray<float>& Floats = Figures->PerInstanceSMCustomData;
		TestEqual(TEXT("still"), Floats[Figure * 3 + 1], 0.0f);
		TestEqual(TEXT("sitting"), Floats[Figure * 3 + 2], 1.0f);
		TestTrue(FString::Printf(TEXT("a little lower (%.2f)"), Placed.GetScale3D().Z), Placed.GetScale3D().Z < 1.75 * 0.9);
		TestTrue(TEXT("its feet on the seat"), FMath::IsNearlyEqual(Placed.GetLocation().Z, Sat.AtSpot.Point.GetLocation().Z, 60.0));
	}
	FDreamCitySpotRef Seat;
	Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Each)
	{
		if (Each.User == FDreamCitySpotUser::OfPerson(Crowd, int32(Sat.Number)))
		{
			Seat = Spot;
		}
	});
	TestTrue(TEXT("their seat in use by them"), Seat.IsValid() && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);
	FDreamCityHeldSpot Described;
	TestTrue(TEXT("as their behaviour reads it: a seat, in use, they at it"), Crowd->DescribeHeldSpot(int32(Sat.Number), Described)
		&& Described.Kind == DreamCity::Interaction::Seat && Described.bInUse && Described.bThere);
	FDreamCityFoundSpot Found;
	TestTrue(TEXT("the point they sit at that seat's"), Interaction->Resolve(Seat, Found) && Found.Spot.Transform.GetLocation().Equals(Sat.AtSpot.Point.GetLocation(), 0.5));

	// The bench knocked over: they get up, back to the walkway, the seat nobody's.
	Interaction->SetPieceOff(*Data, Seat.Item, 1, true);
	Tick(40);
	const FDreamCityPerson* After = Crowd->GetSim()->GetPeople().Find(Crowd->GetSim()->GetPeople().HandleOf(Sitting));
	TestTrue(TEXT("up and off it"), After && After->Number == Sat.Number && (After->AtSpot.Stage == EDreamCityAtSpot::None || !After->AtSpot.Point.GetLocation().Equals(Sat.AtSpot.Point.GetLocation(), 1.0)));
	TestTrue(TEXT("holding nothing of it"), Interaction->FindHolder(Seat) == nullptr);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdSatOverASaveTest, "DreamCity.Interact.Crowd.SatAsASaveIsTakenBackTheyGetUp",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdSatOverASaveTest::RunTest(const FString& Parameters)
{
	// Someone of a crowd sat on a seat of the city's as a save is taken: taken back, the crowd is as it was, they at the seat
	// at first; what they held is not kept, so the seat is theirs no more, and they get up and walk back to the walkway.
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
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, 7);
	const auto Tick = [&](const int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
	};
	const auto StageOf = [&](const uint32 Number)
	{
		EDreamCityAtSpot Stage = EDreamCityAtSpot::Leaving;
		Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			Stage = Person.Number == Number ? Person.AtSpot.Stage : Stage;
		});
		return Stage;
	};
	uint32 Sitter = MAX_uint32;
	for (int32 Tries = 0; Tries < 12 && Sitter == MAX_uint32; ++Tries)
	{
		Tick(100);
		Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			Sitter = Sitter == MAX_uint32 && Person.AtSpot.Stage == EDreamCityAtSpot::There ? Person.Number : Sitter;
		});
	}
	if (!TestTrue(TEXT("someone sits"), Sitter != MAX_uint32))
	{
		return false;
	}
	const FDreamCitySpotRef Seat = Interaction->HeldBy(FDreamCitySpotUser::OfPerson(Crowd, int32(Sitter)));
	TestTrue(TEXT("their seat in use by them"), Seat.IsValid() && Interaction->StateOf(Seat) == EDreamCitySpotState::Used);

	const FDreamCityAgentsState Kept = Agents->CaptureState();
	const int32 People = Crowd->NumPeople();
	Agents->RestoreState(Kept);
	Tick(1);
	TestEqual(TEXT("the crowd taken back as it was"), Crowd->NumPeople(), People);
	TestTrue(TEXT("they at the seat as the save was taken"), StageOf(Sitter) != EDreamCityAtSpot::None);
	const FDreamCityOccupant* Now = Seat.IsValid() ? Interaction->FindHolder(Seat) : nullptr;
	TestTrue(TEXT("the seat theirs no more"), !Now || !(Now->User == FDreamCitySpotUser::OfPerson(Crowd, int32(Sitter))));
	Tick(60);
	TestTrue(TEXT("up and back on the walkway"), StageOf(Sitter) == EDreamCityAtSpot::None || StageOf(Sitter) == EDreamCityAtSpot::Leaving);
	return true;
}

#endif
