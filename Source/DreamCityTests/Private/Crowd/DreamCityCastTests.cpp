// Copyright DreamMoon. All Rights Reserved.

// The people the city keeps: someone come along a home is one of its residents, no two of them out at once; someone of the
// cast is at home, out to where their day has them and in there, and home again, however far the players are; and what the
// city's agents keep over a save -- the clock, the parked cars, where the cast are -- comes back as it was, the cars and
// people on the roads going on from there as they would have; and what the vehicles and people near a player do -- actors,
// people out of the way of cars -- is the same at any frame rate, and with bodies in the physics scene, the same every run
// at the same frames.

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCast.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdPolicy.h"
#include "DreamCityData.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicle.h"
#include "DreamCityVehicleSim.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCastTests
{
	/** A town of homes, shops and offices round four streets, cars parked along them; one home is Rin's. */
	const TCHAR* const CastTown = TEXT(R"DCT(city Cast(Seed = 9)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        West  = line((-100m, -160m), (-100m, 160m), Class = Street);
        East  = line((100m, -160m), (100m, 160m), Class = Street);
        South = line((-210m, -60m), (210m, -60m), Class = Street);
        North = line((-210m, 60m), (210m, 60m), Class = Street);
        class Street { Width = 12m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; Parking = 2.5m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use  = { Home: 3, Shop: 1, Office: 1 };
    }
}
)DCT");

	/** The town baked, the home nearest the city's middle Rin's. */
	UDreamCityData* BakeTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Cast.dct"), CastTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Cast.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		int32 Nearest = INDEX_NONE;
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Data->Lots.Num(); ++Index)
		{
			const double Distance = Data->Lots[Index].Polygon.IsEmpty() ? Least : Data->Lots[Index].Polygon[0].Size();
			if (Data->Lots[Index].Use == TEXT("Home") && Distance < Least)
			{
				Least = Distance;
				Nearest = Index;
			}
		}
		if (Nearest != INDEX_NONE)
		{
			Data->Lots[Nearest].Story = TEXT("home");
			++Data->Revision;
		}
		return Data;
	}

	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	/** Rin: at home, but in a shop from nine to noon. */
	UDreamCityCast* MakeCast()
	{
		UDreamCityCast* Cast = NewObject<UDreamCityCast>(GetTransientPackage(), NAME_None, RF_Transient);
		FDreamCityCastMember& Rin = Cast->Members.AddDefaulted_GetRef();
		Rin.Name = TEXT("Rin");
		Rin.Home = TEXT("home");
		FDreamCityCastStop& Shopping = Rin.Day.AddDefaulted_GetRef();
		Shopping.FromHour = 9.0f;
		Shopping.ToHour = 12.0f;
		Shopping.Goal = TEXT("Shop");
		return Cast;
	}

	/** A world with the town's crowd and traffic in it, ticked by hand. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityCrowdComponent* Crowd = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;

		FTown(UDreamCityData& City, UDreamCityCast* Cast, const FVector& Viewer)
		{
			AActor* Holder = World.Get().SpawnActor<AActor>();
			Traffic = NewObject<UDreamCityTrafficComponent>(Holder, TEXT("Traffic"));
			Traffic->City = &City;
			Traffic->bActors = false;
			Traffic->MaxVehicles = 30;
			Traffic->ActorRadius = 1000.0f;
			Traffic->MinTripDistance = 3000.0f;
			Crowd = NewObject<UDreamCityCrowdComponent>(Holder, TEXT("Crowd"));
			Crowd->City = &City;
			Crowd->bActors = false;
			Crowd->MaxPeople = 80;
			Crowd->Characters = Cast;
			Traffic->SetViewers({ ViewerAt(Viewer) });
			Crowd->SetViewers({ ViewerAt(Viewer) });
			Holder->SetRootComponent(Traffic);
			Traffic->RegisterComponent();
			Crowd->RegisterComponent();
			Agents = UDreamCityAgentsSubsystem::Get(Crowd);
		}

		void Run(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.1)
			{
				Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
				Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			}
		}

		/** Runs until Done says so, at most Seconds; whether it did. */
		bool RunUntil(const double Seconds, TFunctionRef<bool()> Done) const
		{
			for (double Spent = 0.0; Spent < Seconds; Spent += 1.0)
			{
				if (Done())
				{
					return true;
				}
				Run(1.0);
			}
			return Done();
		}
	};
}

namespace DreamCityCastTests
{
	/** Nobody reacts to a hit: how someone reacts is their actor's own, on the world's frames. */
	class FNoHits : public FDreamCityCrowdPolicy
	{
	public:
		virtual TOptional<EDreamCityHit> TakeHit(const FDreamCityHitChoice& Choice) override
		{
			return {};
		}
	};

	/** What the town's traffic and crowd are, near a player at a junction with what is near them actors -- and within
	 *  PhysicsRadius, bodies -- run Seconds of the city's clock at Frame a frame: their digest at each whole second of it, how
	 *  many got out of the way of a car, and how many vehicles were bodies at once at most. */
	struct FNearRun
	{
		TArray<uint32> Digests;
		int32 Dodged = 0;
		int32 Bodies = 0;
	};

	FNearRun RunNear(UDreamCityData& City, const float Frame, const double Seconds, const float PhysicsRadius)
	{
		FNearRun Out;
		FTown Town(City, nullptr, FVector(10000.0, 6000.0, 300.0));
		Town.Traffic->bActors = true;
		Town.Traffic->ActorRadius = 8000.0f;
		Town.Traffic->PhysicsRadius = PhysicsRadius;
		Town.Traffic->MaxVehicles = 60;
		Town.Crowd->bActors = true;
		Town.Crowd->ActorRadius = 5000.0f;
		// Everyone crossing straight over into the least of gaps: cars come at them. Out of the way of one three seconds off, not
		// the second and a half by default: at that, in this town, a car came at someone once in a run or not at all.
		Town.Crowd->JaywalkShare = 1.0f;
		Town.Crowd->JaywalkGap = 0.5f;
		Town.Crowd->DodgeTime = 3.0f;
		Town.Traffic->Density = 40.0f;
		Town.Crowd->SetPolicy(MakeShared<FNoHits>());
		const FDelegateHandle Hearing = Town.Agents->OnAgentEvent.AddLambda([&Out](const FDreamCityAgentEvent& Event)
		{
			Out.Dodged += Event.Tag == DreamCity::Tags::PersonDodged ? 1 : 0;
		});
		int64 Second = 0;
		for (int32 Ticks = 0; Out.Digests.Num() < Seconds && Ticks < Seconds * 400.0; ++Ticks)
		{
			Town.Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			Town.Crowd->TickComponent(Frame, LEVELTICK_All, nullptr);
			Town.World.Tick(Frame);
			int32 Bodies = 0;
			for (TActorIterator<ADreamCityVehicle> It(&Town.World.Get()); It; ++It)
			{
				Bodies += It->GetMode() == EDreamCityVehicleMode::Physics ? 1 : 0;
			}
			Out.Bodies = FMath::Max(Out.Bodies, Bodies);
			// At each step that takes the city's clock past a whole second: no frame here takes more than one.
			const int64 Now = FMath::FloorToInt64(Town.Crowd->GetSim()->GetTime() + 1e-6);
			if (Now > Second)
			{
				Second = Now;
				uint32 Digest = HashCombine(Town.Traffic->GetSim()->Digest(), Town.Crowd->GetSim()->Digest());
				for (int32 Slot = 0; Slot < Town.Crowd->GetSim()->GetPeople().Slots(); ++Slot)
				{
					Digest = HashCombine(Digest, GetTypeHash(Town.Crowd->GetPersonActor(Slot) != nullptr));
				}
				Out.Digests.Add(Digest);
			}
		}
		Town.Agents->OnAgentEvent.Remove(Hearing);
		return Out;
	}
}

namespace DreamCityCastTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityResidentsTest, "DreamCity.Crowd.Cast.SomeoneComeAlongAHomeIsOneOfItsResidents",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityResidentsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const FTown Town(*City, nullptr, FVector(0.0, 0.0, 1000.0));
	Town.Run(60.0);
	const FDreamCityCrowdSim* Sim = Town.Crowd->GetSim();
	int32 Residents = 0;
	TSet<TPair<FDreamCityId, int32>> Who;
	bool bOnce = true;
	Sim->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		FDreamCityId Lot;
		int32 Resident = INDEX_NONE;
		if (Town.Crowd->GetResident(int32(Person.Number), Lot, Resident))
		{
			++Residents;
			bool bAlready = false;
			Who.Add(TPair<FDreamCityId, int32>(Lot, Resident), &bAlready);
			bOnce &= !bAlready;
		}
	});
	TestTrue(FString::Printf(TEXT("people come along homes are their residents: %d of %d"), Residents, Sim->GetPeople().Num()), Residents > 0);
	TestTrue(TEXT("none out twice"), bOnce);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCastDayTest, "DreamCity.Crowd.Cast.SomeoneOfTheCastGoesWhereTheirDayHasThemHoweverFarThePlayersAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCastDayTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const TStrongObjectPtr<UDreamCityCast> Cast(MakeCast());
	// The players a long way off: the town is nobody's but the cast's.
	const FTown Town(*City, Cast.Get(), FVector(500000.0, 0.0, 1000.0));
	if (!TestNotNull(TEXT("the world has its city agents"), Town.Agents))
	{
		return true;
	}
	Town.Agents->SetHourOfDay(8.0f);
	Town.Run(1.0);
	FVector Where = FVector::ZeroVector;
	bool bInside = false;
	AActor* Actor = nullptr;
	if (!TestTrue(TEXT("Rin is there"), Town.Crowd->FindCastMember(TEXT("Rin"), Where, bInside, Actor)))
	{
		return true;
	}
	const FDreamCityPlaces* Places = Town.Crowd->GetPlaces();
	const TConstArrayView<int32> Home = Places->OfStory(TEXT("home"));
	if (!TestTrue(TEXT("at home, in it"), bInside && !Home.IsEmpty() && Where.Equals(Places->GetPlaces()[Home[0]].Location, 1.0)))
	{
		return true;
	}
	TestFalse(TEXT("someone else's name finds nobody"), Town.Crowd->FindCastMember(TEXT("Aiden"), Where, bInside, Actor));

	// Nine: out to a shop, and in.
	Town.Agents->SetHourOfDay(9.0f);
	Town.Run(1.0);
	Town.Crowd->FindCastMember(TEXT("Rin"), Where, bInside, Actor);
	TestFalse(TEXT("at nine she goes out"), bInside);
	const bool bShopped = Town.RunUntil(900.0, [&]()
	{
		Town.Crowd->FindCastMember(TEXT("Rin"), Where, bInside, Actor);
		return bInside && Places->OfUse(TEXT("Shop")).ContainsByPredicate([&](const int32 Shop) { return Where.Equals(Places->GetPlaces()[Shop].Location, 1.0); });
	});
	TestTrue(TEXT("and goes into a shop, however far the players are"), bShopped);

	// Noon: home again.
	Town.Agents->SetHourOfDay(12.5f);
	const bool bHome = Town.RunUntil(900.0, [&]()
	{
		Town.Crowd->FindCastMember(TEXT("Rin"), Where, bInside, Actor);
		return bInside && Where.Equals(Places->GetPlaces()[Home[0]].Location, 1.0);
	});
	TestTrue(TEXT("at noon she goes home"), bHome);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySaveTest, "DreamCity.Agents.Save.WhatTheCityKeepsOverASaveComesBackAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySaveTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const TStrongObjectPtr<UDreamCityCast> Cast(MakeCast());
	const FTown Town(*City, Cast.Get(), FVector(0.0, 0.0, 1000.0));
	if (!TestNotNull(TEXT("the world has its city agents"), Town.Agents))
	{
		return true;
	}
	Town.Agents->SetHourOfDay(9.0f);
	Town.Run(5.0);
	// Rin out walking, cars parked where they drove.
	FVector Was = FVector::ZeroVector;
	bool bInside = true;
	AActor* Actor = nullptr;
	Town.Crowd->FindCastMember(TEXT("Rin"), Was, bInside, Actor);
	TestFalse(TEXT("Rin is out"), bInside);
	const FDreamCityAgentsState Kept = Town.Agents->CaptureState();
	const float Hour = Town.Agents->GetHourOfDay();
	const int32 Parked = Town.Traffic->NumParked();
	TestEqual(TEXT("the traffic, the crowd and the shops keep theirs"), Kept.Parts.Num(), 3);

	// Later, elsewhere, more cars parked: then back to what was kept.
	Town.Agents->SetHourOfDay(15.0f);
	Town.Run(600.0);
	const int32 Later = Town.Traffic->NumParked();
	Town.Agents->RestoreState(Kept);
	Town.Run(0.1);
	TestEqual(TEXT("the clock is back"), Town.Agents->GetHourOfDay(), Hour, 0.01f);
	TestTrue(FString::Printf(TEXT("the parked cars are as they were: %d, %d kept, %d later"), Town.Traffic->NumParked(), Parked, Later),
		FMath::Abs(Town.Traffic->NumParked() - Parked) <= 1 && FMath::Abs(Later - Parked) > 2);
	FVector Now = FVector::ZeroVector;
	Town.Crowd->FindCastMember(TEXT("Rin"), Now, bInside, Actor);
	TestTrue(FString::Printf(TEXT("Rin is out where she was: %s against %s"), *Now.ToString(), *Was.ToString()), !bInside && FVector::Dist2D(Now, Was) < 300.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySaveMovingTest, "DreamCity.Agents.Save.CarsAndPeopleOnTheRoadsGoOnFromWhereTheyWere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySaveMovingTest::RunTest(const FString& Parameters)
{
	// The town's traffic and crowd run a while and are saved, Rin out walking, then run on. Later, elsewhere, the save given
	// back: every second after it the same vehicles and people as after the save, and Rin where she was then.
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const TStrongObjectPtr<UDreamCityCast> Cast(MakeCast());
	const FTown Town(*City, Cast.Get(), FVector(0.0, 0.0, 1000.0));
	if (!TestNotNull(TEXT("the world has its city agents"), Town.Agents))
	{
		return true;
	}
	Town.Agents->SetHourOfDay(9.0f);
	Town.Run(5.0);
	FVector Was = FVector::ZeroVector;
	bool bInside = true;
	AActor* Actor = nullptr;
	Town.Crowd->FindCastMember(TEXT("Rin"), Was, bInside, Actor);
	TestFalse(TEXT("Rin is out as the save is taken"), bInside);
	const FDreamCityAgentsState Kept = Town.Agents->CaptureState();
	const int32 Vehicles = Town.Traffic->NumVehicles();
	const int32 People = Town.Crowd->NumPeople();
	const auto Watch = [&Town]()
	{
		TArray<uint32> Digests;
		for (int32 Second = 0; Second < 20; ++Second)
		{
			Town.Run(1.0);
			Digests.Add(HashCombine(Town.Traffic->GetSim()->Digest(), Town.Crowd->GetSim()->Digest()));
		}
		return Digests;
	};
	const TArray<uint32> After = Watch();
	Town.Crowd->FindCastMember(TEXT("Rin"), Was, bInside, Actor);
	const bool bWasInside = bInside;

	Town.Agents->SetHourOfDay(15.0f);
	Town.Run(120.0);
	Town.Agents->RestoreState(Kept);
	TestEqual(TEXT("a save taken before the agents are made again is the one given"), Town.Agents->CaptureState().Parts.Num(), Kept.Parts.Num());
	const TArray<uint32> Again = Watch();
	TestTrue(FString::Printf(TEXT("vehicles and people about: %d, %d"), Vehicles, People), Vehicles > 5 && People > 20);
	TestEqual(TEXT("every second after the load, the same vehicles and people as after the save"), Again, After);
	FVector Now = FVector::ZeroVector;
	Town.Crowd->FindCastMember(TEXT("Rin"), Now, bInside, Actor);
	TestTrue(FString::Printf(TEXT("Rin is where she was then: %s against %s"), *Now.ToString(), *Was.ToString()), bInside == bWasInside && FVector::Dist(Now, Was) < 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNearFrameRateTest, "DreamCity.Agents.Near.WhatThoseNearAPlayerDoIsTheSameAtAnyFrameRate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNearFrameRateTest::RunTest(const FString& Parameters)
{
	// The town near a player at 30, 60 and 144 frames a second, nothing a body: vehicles and people actors near them, people
	// getting out of the way of cars coming at them and walking back to the walkways -- at every second of the city's clock,
	// the same vehicles and people, the same of them actors.
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const FNearRun At30 = RunNear(*City, 1.0f / 30.0f, 40.0, 0.0f);
	const FNearRun At60 = RunNear(*City, 1.0f / 60.0f, 40.0, 0.0f);
	const FNearRun At144 = RunNear(*City, 1.0f / 144.0f, 40.0, 0.0f);
	TestTrue(FString::Printf(TEXT("people got out of the way of cars: %d, %d, %d"), At30.Dodged, At60.Dodged, At144.Dodged), At30.Dodged > 0);
	TestEqual(TEXT("every second, the same at 60 frames a second as at 30"), At60.Digests, At30.Digests);
	TestEqual(TEXT("and at 144"), At144.Digests, At30.Digests);
	TestEqual(TEXT("nothing was a body"), At30.Bodies + At60.Bodies + At144.Bodies, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNearBodiesTest, "DreamCity.Agents.Near.BodiesNearAPlayerDoTheSameEveryRunAtTheSameFrames",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNearBodiesTest::RunTest(const FString& Parameters)
{
	// The town near a player, vehicles within 40 m of them bodies in the physics scene, driven each of its steps, run twice at
	// the same frames: every second, the same vehicles and people.
	const TStrongObjectPtr<UDreamCityData> City(BakeTown(*this));
	const FNearRun First = RunNear(*City, 1.0f / 60.0f, 30.0, 4000.0f);
	const FNearRun Second = RunNear(*City, 1.0f / 60.0f, 30.0, 4000.0f);
	TestTrue(FString::Printf(TEXT("vehicles were bodies: %d at most"), First.Bodies), First.Bodies > 0);
	TestEqual(TEXT("every second, the same as the run before"), Second.Digests, First.Digests);
	return true;
}
}

#endif
