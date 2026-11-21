// Copyright DreamMoon. All Rights Reserved.

// A crowd's people going to the city's seats hold them in the world's one table: two crowds and a player share it, nobody
// taking what another has; one put off the seat they went to goes to another; and the same seed holds the same seats.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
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

#endif
