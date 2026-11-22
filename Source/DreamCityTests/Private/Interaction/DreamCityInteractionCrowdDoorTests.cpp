// Copyright DreamMoon. All Rights Reserved.

// A crowd's people and the points they use and the doors they go through: a door's ways through no place to go to; a machine
// used a moment, not sat at; near the players, a shop's door opened for real and gone in through, and kept shut to them at
// night, when they go somewhere else.

#include "DreamCityAgents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityDoorFixture.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPlaces.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionCrowdDoorTests
{
	/** A crowd of the door town's going to Goal at every hour, all of them near the players, drawn as cylinders. */
	UDreamCityCrowdComponent* MakeCrowd(AActor& Holder, UDreamCityData& Data, const FName Goal, const bool bActors)
	{
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(&Holder);
		Crowd->City = &Data;
		Crowd->bActors = bActors;
		Crowd->MaxPeople = 40;
		Crowd->TripShare = 1.0f;
		Crowd->MinTripDistance = 0.0f;
		Crowd->MinStay = 600.0f;
		Crowd->MaxStay = 600.0f;
		Crowd->ActorRadius = 30000.0f;
		Crowd->Trips.Reset();
		Crowd->Trips.AddDefaulted_GetRef().Goals.Add(Goal, 1.0f);
		FDreamCityPersonType& Type = Crowd->People.AddDefaulted_GetRef();
		Type.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(10000.0, 7500.0, 170.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(80.0);
		Crowd->SetViewers({ Viewer });
		return Crowd;
	}

	bool IsHere(const UDreamCityCrowdComponent& Crowd, const int32 Number)
	{
		bool bHere = false;
		Crowd.GetSim()->GetPeople().ForEach([&bHere, Number](const int32, const FDreamCityPerson& Person) { bHere |= int32(Person.Number) == Number; });
		return bHere;
	}
}

namespace DreamCityInteractionCrowdDoorTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdUseTest, "DreamCity.Interact.Crowd.ADoorIsNoPlaceToGoAndAMachineIsUsedAMoment",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdUseTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	// A door's ways through are gone through, not gone to; a machine's way to use it is somewhere to go.
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	if (!TestTrue(TEXT("the town's places"), Graphs.IsValid()))
	{
		return false;
	}
	const TArray<FDreamCityPlace>& Places = Graphs.Places->GetPlaces();
	TestFalse(TEXT("no door's way through a place to go"), Places.ContainsByPredicate([](const FDreamCityPlace& Place)
	{
		return Place.Item != INDEX_NONE && Place.Tags.Contains(TEXT("door"));
	}));
	TestTrue(TEXT("a machine's a place to go"), Places.ContainsByPredicate([](const FDreamCityPlace& Place) { return Place.Item != INDEX_NONE && Place.Tags.Contains(TEXT("vending")); }));

	// People sent to the machines use one a couple of seconds, then go on: the one seen at one, gone from it soon after.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, TEXT("vending"), /*bActors*/ false);
	Crowd->MinUseStay = 2.0f;
	Crowd->MaxUseStay = 2.0f;
	Crowd->MinTripDistance = 3000.0f;
	Crowd->RegisterComponent();
	FDreamCitySpotRef Machine;
	FDreamCitySpotUser User;
	for (int32 Frame = 0; Frame < 1800 && !Machine.IsValid(); ++Frame)
	{
		World.Tick(0.1f);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Interaction->GetOccupancy().ForEach([&](const FDreamCitySpotRef& Spot, const FDreamCityOccupant& Occupant)
		{
			if (!Machine.IsValid() && Occupant.State == EDreamCitySpotState::Used && Occupant.User.Kind == EDreamCitySpotUserKind::Person)
			{
				Machine = Spot;
				User = Occupant.User;
			}
		});
	}
	if (!TestTrue(TEXT("someone at a machine"), Machine.IsValid()))
	{
		return false;
	}
	for (int32 Frame = 0; Frame < 100; ++Frame)
	{
		World.Tick(0.1f);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
	}
	const FDreamCityOccupant* Still = Interaction->FindHolder(Machine);
	TestFalse(FString::Printf(TEXT("used a moment and gone on (%s, %s)"), *Machine.ToString(), Still ? *Still->User.ToString() : TEXT("free")), Still && Still->User == User);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdPassUseTest, "DreamCity.Interact.Crowd.OnTheirWayPeopleUseAMachineTheyPass",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdPassUseTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	// Everyone sent to the shops; a machine used by none of them, unless they use one they pass.
	const auto MachineUsed = [&Data](const float Chance)
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get()))
		{
			Agents->HoldHourOfDay(12.0f);
		}
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, TEXT("shop"), /*bActors*/ false);
		Crowd->MinTripDistance = 3000.0f;
		Crowd->PassUseTags = { TEXT("vending") };
		Crowd->PassUseChance = Chance;
		Crowd->PassUseReach = 800.0f;
		Crowd->MinUseStay = 1.0f;
		Crowd->MaxUseStay = 1.0f;
		Crowd->RegisterComponent();
		bool bUsed = false;
		for (int32 Frame = 0; Frame < 1500 && !bUsed; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			Interaction->GetOccupancy().ForEach([&bUsed](const FDreamCitySpotRef&, const FDreamCityOccupant& Occupant)
			{
				bUsed |= Occupant.State == EDreamCitySpotState::Used && Occupant.User.Kind == EDreamCitySpotUserKind::Person;
			});
		}
		return bUsed;
	};
	TestFalse(TEXT("nobody passing uses one, with no chance of it"), MachineUsed(0.0f));
	TestTrue(TEXT("someone passing uses one, as sure as can be"), MachineUsed(1.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdDoorTest, "DreamCity.Interact.Crowd.NearThePlayersPeopleOpenAShopsDoorAndGoInButNotAtNight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdDoorTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	const auto Run = [this, &Data](const float Hour, const FGameplayTag& Looked, const TCHAR* What) -> TOptional<int32>
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
		if (!Interaction || !Agents)
		{
			return {};
		}
		Agents->HoldHourOfDay(Hour);
		TArray<FDreamCityAgentEvent> Told;
		const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Told](const FDreamCityAgentEvent& Event) { Told.Add(Event); });
		ON_SCOPE_EXIT
		{
			Agents->OnAgentEvent.Remove(Hearing);
		};
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, TEXT("shop"), /*bActors*/ true);
		Crowd->RegisterComponent();
		const FDreamCityDoorEvent* Seen = nullptr;
		int32 Index = 0;
		for (int32 Frame = 0; Frame < 3000 && !Seen; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			for (; Index < Told.Num() && !Seen; ++Index)
			{
				const FDreamCityDoorEvent* Door = Told[Index].Tag == Looked ? Told[Index].Payload.GetPtr<FDreamCityDoorEvent>() : nullptr;
				Seen = Door && Door->User.Kind == EDreamCitySpotUserKind::Person && Door->Kind == EDreamCityDoorKind::Shop ? Door : nullptr;
			}
		}
		if (!TestNotNull(What, Seen))
		{
			return {};
		}
		const int32 Number = Seen->User.Number;
		const int32 Door = Seen->Item;
		const bool bOpens = Looked == DreamCity::Tags::DoorOpened;
		// Going in, how far past the door's middle they walk before they are gone: through it, out of sight.
		FDreamCityDoorWay Way;
		const bool bWay = Interaction->DoorWay(*Data, Door, Way);
		double Past = TNumericLimits<double>::Lowest();
		for (int32 Frame = 0; Frame < 40; ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			if (bOpens && Frame == 4)
			{
				TestTrue(TEXT("the door open for them"), Interaction->DoorOpenOf(*Data, Door) != 0.0f);
			}
			Crowd->GetSim()->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (Person.Number == uint32(Number) && bWay)
				{
					Past = FMath::Max(Past, FVector::DotProduct(Crowd->GetSim()->TransformOf(Slot, 1.0).GetLocation() - 0.5 * (Way.Outside + Way.Inside), Way.In));
				}
			});
		}
		if (bOpens)
		{
			TestTrue(TEXT("a door's way through"), bWay && Way.Width > 50.0 && FVector::DotProduct(Way.Inside - Way.Outside, Way.In) > 50.0);
			TestTrue(FString::Printf(TEXT("walked through it before gone, %.0f cm past its middle"), Past), Past > 90.0 && Past < 140.0);
		}
		return IsHere(*Crowd, Number) ? 1 : 0;
	};
	const TOptional<int32> ByDay = Run(12.0f, DreamCity::Tags::DoorOpened, TEXT("by day, someone near the players opens a shop's door"));
	TestTrue(TEXT("and goes in through it"), ByDay.IsSet() && ByDay.GetValue() == 0);
	const TOptional<int32> ByNight = Run(23.0f, DreamCity::Tags::DoorRefused, TEXT("at night, someone is kept out of a shop"));
	TestTrue(TEXT("and stays out, to go somewhere else"), ByNight.IsSet() && ByNight.GetValue() == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractCrowdHomeDoorTest, "DreamCity.Interact.Crowd.AskingHomesDoorsPeopleOpenThemOrAreKeptOutAsAtAnyOther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractCrowdHomeDoorTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data)
	{
		return false;
	}
	// How many times someone of the crowd near the players opens a home's door, or is kept out of it, in so many frames.
	const auto Run = [this, &Data](const bool bAsk, const int32 Frames) -> TOptional<int32>
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
		if (!Agents)
		{
			return {};
		}
		Agents->HoldHourOfDay(12.0f);
		int32 Homes = 0;
		const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Homes](const FDreamCityAgentEvent& Event)
		{
			const FDreamCityDoorEvent* Door = Event.Payload.GetPtr<FDreamCityDoorEvent>();
			Homes += Door && (Event.Tag == DreamCity::Tags::DoorOpened || Event.Tag == DreamCity::Tags::DoorRefused) && Door->Kind == EDreamCityDoorKind::Home
				&& Door->User.Kind == EDreamCitySpotUserKind::Person ? 1 : 0;
		});
		ON_SCOPE_EXIT
		{
			Agents->OnAgentEvent.Remove(Hearing);
		};
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = MakeCrowd(*Holder, *Data, TEXT("home"), /*bActors*/ true);
		Crowd->bAskHomeDoors = bAsk;
		Crowd->RegisterComponent();
		for (int32 Frame = 0; Frame < Frames && (!bAsk || Homes == 0); ++Frame)
		{
			World.Tick(0.1f);
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		return Homes;
	};
	// As ever: in at a home's door, nothing opened.
	const TOptional<int32> AsEver = Run(false, 1500);
	TestTrue(TEXT("as ever, gone in at a home's door with nothing opened"), AsEver.IsSet() && AsEver.GetValue() == 0);
	// Asking: opened for those who live there, kept shut to the rest, as any other door.
	const TOptional<int32> Asking = Run(true, 3000);
	TestTrue(TEXT("asking, a home's door opened for someone or kept shut to them"), Asking.IsSet() && Asking.GetValue() > 0);
	return true;
}
}

#endif
