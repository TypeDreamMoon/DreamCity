// Copyright DreamMoon. All Rights Reserved.

// Where people and vehicles go: every place of a city's is reached on foot and by road and found by what its lot is for;
// someone sent somewhere walks the shortest way there and stands, a vehicle drives the shortest way; and, of their own, a
// crowd sends its people to the places the hour says, where they stay a while or go in, and the traffic its vehicles, which
// park where no player is near.

#include "DreamCityAgents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityRandom.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityLifeFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTripsTests
{
	constexpr double Step = 1.0 / 30.0;

	/** Four streets round and through a town of homes, shops and offices, a share of its blocks parks, cars parked along them. */
	const TCHAR* const UsesTown = TEXT(R"DCT(city Uses(Seed = 9)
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
        Fill    = none;
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use     = { Home: 3, Shop: 1, Office: 1 };
        Reserve = { Park: 15% };
    }
}
)DCT");

	UDreamCityData* BakeUses(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Uses.dct"), UsesTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Uses.dct"), DreamCityTests::SmallSources(Files));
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

	/** A world with a component of the city's in it, round a viewer above its middle, ticked by hand. */
	template <typename TComponent>
	struct TCityWorld
	{
		DreamCityTests::FPhysicsWorld World;
		TComponent* Component = nullptr;

		explicit TCityWorld(UDreamCityData& City, TFunctionRef<void(TComponent&)> Set)
		{
			AActor* Holder = World.Get().SpawnActor<AActor>();
			Component = NewObject<TComponent>(Holder);
			Component->City = &City;
			Component->bActors = false;
			Set(*Component);
			Component->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
			Holder->SetRootComponent(Component);
			Component->RegisterComponent();
		}

		void Run(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.1)
			{
				Component->TickComponent(0.1f, LEVELTICK_All, nullptr);
			}
		}
	};
}

namespace DreamCityTripsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlacesIndexTest, "DreamCity.Agents.Places.EachPlaceIsReachedOnFootAndByRoadAndFoundByWhatItIsFor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlacesIndexTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeUses(*this));
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	if (!TestTrue(TEXT("the city has its places"), Graphs.IsValid() && !Graphs.Places->GetPlaces().IsEmpty()))
	{
		return true;
	}
	const FDreamCityPlaces& Places = *Graphs.Places;
	for (const TCHAR* Use : { TEXT("Home"), TEXT("Shop"), TEXT("Office"), TEXT("Park") })
	{
		TestTrue(FString::Printf(TEXT("there are places for %s"), Use), !Places.OfUse(Use).IsEmpty());
	}
	TestTrue(TEXT("a goal is a use, else a tag"), Places.OfGoal(TEXT("Home")).Num() == Places.OfUse(TEXT("Home")).Num()
		&& Places.OfGoal(TEXT("door")).Num() == Places.WithTag(TEXT("door")).Num() && !Places.OfGoal(TEXT("door")).IsEmpty());

	int32 OnFoot = 0;
	int32 ByRoad = 0;
	int32 Far = 0;
	for (const FDreamCityPlace& Place : Places.GetPlaces())
	{
		if (Place.WalkEdge != INDEX_NONE)
		{
			++OnFoot;
			const FVector Joined = Graphs.Walks->PointAt(Place.WalkEdge, Place.WalkDistance);
			Far += FVector::Dist(Joined, Place.Location) > FDreamCityPlaces::WalkReach || Graphs.Walks->GetEdges()[Place.WalkEdge].Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
		}
		ByRoad += Place.Lane != INDEX_NONE && Graphs.Lanes->GetTrack(Place.Lane).IsLane() ? 1 : 0;
	}
	const int32 All = Places.GetPlaces().Num();
	TestTrue(FString::Printf(TEXT("nearly every place is reached on foot: %d of %d"), OnFoot, All), OnFoot >= All * 9 / 10);
	TestTrue(FString::Printf(TEXT("and by road: %d of %d"), ByRoad, All), ByRoad >= All * 9 / 10);
	TestEqual(TEXT("from a walkway near it, never a crossing"), Far, 0);

	int32 Along = 0;
	int32 Sidewalks = 0;
	for (int32 Edge = 0; Edge < Graphs.Walks->GetEdges().Num(); ++Edge)
	{
		if (Graphs.Walks->GetEdges()[Edge].Kind == EDreamCityWalkwayKind::Sidewalk)
		{
			++Sidewalks;
			Along += !Places.UseAlongWalk(Edge).IsNone() && Places.DistrictAlongWalk(Edge).IsValid() ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("most sidewalks run along lots that are for something: %d of %d"), Along, Sidewalks), Along * 2 > Sidewalks);

	const auto Draw = [&Places](const uint64 Seed)
	{
		FDreamCityRandom Random(Seed);
		return Places.Choose(Places.OfUse(TEXT("Shop")), FVector::ZeroVector, Random, false, 2000.0, 20000.0);
	};
	const int32 Chosen = Draw(5);
	TestTrue(TEXT("one is chosen"), Chosen != INDEX_NONE);
	TestEqual(TEXT("the same draws choose the same"), Draw(5), Chosen);
	if (Chosen != INDEX_NONE)
	{
		const double Distance = FVector::Dist(Places.GetPlaces()[Chosen].Location, FVector::ZeroVector);
		TestTrue(TEXT("between the nearest and the furthest asked"), Distance >= 2000.0 && Distance <= 20000.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlacesLightTest, "DreamCity.Agents.Places.ALampOverAShopOrAStreetIsNoPlaceToGoTo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlacesLightTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeUses(*this));
	const FDreamCityLot* Shop = City->Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Lot.Use == TEXT("Shop") && !Lot.Polygon.IsEmpty(); });
	if (!TestNotNull(TEXT("a shop"), Shop))
	{
		return true;
	}
	// A lamp over its front, on its lot, as a building's grammar marks one; and one over the street, on none, as a profile does.
	const int32 First = City->Points.Num();
	FDreamCityPoint& OverShop = City->Points.AddDefaulted_GetRef();
	OverShop.Tags = { DreamCity::PointTags::Light };
	OverShop.Location = FVector(Shop->Polygon[0], Shop->BaseZ + 360.0);
	OverShop.Lot = Shop->Id;
	FDreamCityPoint& OverStreet = City->Points.AddDefaulted_GetRef();
	OverStreet.Tags = { DreamCity::PointTags::Light };
	OverStreet.Location = FVector(Shop->Polygon[0], Shop->BaseZ + 830.0);
	// And a signal head over the road, and a screen on the shop's front.
	FDreamCityPoint& Head = City->Points.AddDefaulted_GetRef();
	Head.Tags = { DreamCity::PointTags::Signal };
	Head.Location = FVector(Shop->Polygon[0], Shop->BaseZ + 540.0);
	FDreamCityPoint& Screen = City->Points.AddDefaulted_GetRef();
	Screen.Tags = { DreamCity::PointTags::Screen };
	Screen.Location = FVector(Shop->Polygon[0], Shop->BaseZ + 250.0);
	Screen.Lot = Shop->Id;
	++City->Revision;
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	if (!TestTrue(TEXT("the city has its places"), Graphs.IsValid()))
	{
		return true;
	}
	const FDreamCityPlaces& Places = *Graphs.Places;
	TestFalse(TEXT("neither lamp, nor the signal head, nor the screen, is a place"), Places.GetPlaces().ContainsByPredicate([First](const FDreamCityPlace& Place) { return Place.Point >= First; }));
	TestTrue(TEXT("nor found by its tag"), Places.WithTag(DreamCity::PointTags::Light).IsEmpty() && Places.WithTag(DreamCity::PointTags::Signal).IsEmpty());
	TestTrue(TEXT("what is no place to go to listed in one place"), DreamCity::Places::NotPlaces().Contains(DreamCity::PointTags::Barrier)
		&& DreamCity::Places::NotPlaces().Contains(DreamCity::PointTags::Signal) && DreamCity::Places::NotPlaces().Contains(DreamCity::PointTags::Light)
		&& DreamCity::Places::NotPlaces().Contains(DreamCity::PointTags::Screen));
	TestTrue(TEXT("the shop's places are still its own"), !Places.OfUse(TEXT("Shop")).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdGoalTest, "DreamCity.Crowd.Sim.SomeoneSentSomewhereWalksTheShortestWayThereAndStands",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdGoalTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
	FDreamCityCrowdSim Crowd(Walks, nullptr, {}, FDreamCityCrowdSettings(), 3);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	// From the sidewalk nearest the south-west to the one nearest the north-east, the city's width apart.
	const int32 From = Walks->FindNearest(FVector(-14000.0, -9000.0, 0.0), 10000.0).Edge;
	const FDreamCityWalkPoint GoalPoint = Walks->FindNearest(FVector(14000.0, 9000.0, 0.0), 10000.0);
	if (!TestTrue(TEXT("both ends are on the walkways"), From != INDEX_NONE && GoalPoint.IsValid()))
	{
		return true;
	}
	FDreamCityPersonPlace Start;
	Start.Edge = From;
	Start.Distance = Edges[From].Length * 0.5;
	const FDreamCityAgentHandle Handle = Crowd.Add(Start);
	if (!TestTrue(TEXT("sent there"), Crowd.SetGoal(Handle, GoalPoint.Edge, GoalPoint.Distance)))
	{
		return true;
	}
	// The shortest way by the walkways, either way off the edge they start on onto either end of the goal's.
	double Shortest = TNumericLimits<double>::Max();
	for (const bool bEnd : { true, false })
	{
		for (const bool bStart : { true, false })
		{
			const int32 Leave = bEnd ? Edges[From].End : Edges[From].Start;
			const int32 Arrive = bStart ? Edges[GoalPoint.Edge].Start : Edges[GoalPoint.Edge].End;
			double Length = Edges[From].Length * 0.5 + (bStart ? GoalPoint.Distance : Edges[GoalPoint.Edge].Length - GoalPoint.Distance);
			for (const int32 Edge : Walks->FindRoute(Leave, Arrive))
			{
				Length += Edges[Edge].Length;
			}
			Shortest = FMath::Min(Shortest, Length);
		}
	}
	double Seconds = 0.0;
	const FDreamCityPerson* Person = Crowd.GetPeople().Find(Handle);
	while (Person && !Person->bArrived && Seconds < 900.0)
	{
		Crowd.Step(Step, {}, nullptr);
		Seconds += Step;
		Person = Crowd.GetPeople().Find(Handle);
	}
	if (!TestTrue(FString::Printf(TEXT("they come there: %.0f s"), Seconds), Person && Person->bArrived))
	{
		return true;
	}
	TestTrue(TEXT("standing where they were sent"), Person->Place.Edge == GoalPoint.Edge && FMath::Abs(Person->Place.Distance - GoalPoint.Distance) < 1.0);
	TestTrue(FString::Printf(TEXT("by the shortest way: %.0f m walked, %.0f m the shortest"), Person->Walked / 100.0, Shortest / 100.0), Person->Walked <= Shortest + 200.0);
	Crowd.Step(1.0, {}, nullptr);
	TestEqual(TEXT("and stay there"), Crowd.GetPeople().Find(Handle)->Speed, 0.0);

	// Sent back the way they came: they turn round, and come there.
	const FDreamCityPersonPlace Here = Crowd.GetPeople().Find(Handle)->Place;
	const double Back = FMath::Max(Here.Distance - 300.0, 0.0);
	TestTrue(TEXT("sent a little back"), Crowd.SetGoal(Handle, Here.Edge, Back));
	for (int32 Each = 0; Each < 30 * 30 && !Crowd.GetPeople().Find(Handle)->bArrived; ++Each)
	{
		Crowd.Step(Step, {}, nullptr);
	}
	TestTrue(TEXT("they turn round and come there"), Crowd.GetPeople().Find(Handle)->bArrived && FMath::Abs(Crowd.GetPeople().Find(Handle)->Place.Distance - Back) < 1.0);
	TestTrue(TEXT("sent nowhere, they walk on"), Crowd.ClearGoal(Handle));
	Crowd.Step(Step, {}, nullptr);
	Crowd.Step(Step, {}, nullptr);
	TestTrue(TEXT("walking"), Crowd.GetPeople().Find(Handle)->Speed > 0.0 && !Crowd.GetPeople().Find(Handle)->bArrived);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleGoalTest, "DreamCity.Traffic.Sim.AVehicleSentSomewhereDrivesTheShortestWayThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleGoalTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const TSharedRef<const FDreamCityLaneGraph> Lanes = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	FDreamCityVehicleSim Traffic(Lanes, {}, {}, FDreamCityTrafficSettings(), 3);
	const FDreamCityTrackPoint From = Lanes->FindNearest(FVector(-14000.0, -6000.0, 0.0), 10000.0);
	const FDreamCityTrackPoint Goal = Lanes->FindNearest(FVector(14000.0, 6000.0, 0.0), 10000.0);
	if (!TestTrue(TEXT("both ends are on lanes"), From.IsValid() && Goal.IsValid() && From.Track != Goal.Track))
	{
		return true;
	}
	const FDreamCityAgentHandle Handle = Traffic.Add(From.Track, 0.0, 0.0);
	if (!TestTrue(TEXT("sent there"), Traffic.SetGoal(Handle, Goal.Track, Goal.Distance)))
	{
		return true;
	}
	const TArray<int32> Way = Lanes->FindRoute(From.Track, Goal.Track);
	TArray<int32> Driven = { From.Track };
	double Seconds = 0.0;
	const FDreamCityVehicle* Vehicle = Traffic.GetVehicles().Find(Handle);
	while (Vehicle && !Vehicle->bArrived && Seconds < 600.0)
	{
		Traffic.Step(Step, {});
		Seconds += Step;
		Vehicle = Traffic.GetVehicles().Find(Handle);
		if (Vehicle && Driven.Last() != Vehicle->Place.Track)
		{
			Driven.Add(Vehicle->Place.Track);
		}
	}
	TestTrue(FString::Printf(TEXT("it comes there: %.0f s"), Seconds), Vehicle && Vehicle->bArrived);
	TestTrue(FString::Printf(TEXT("by the shortest way: %d tracks driven, %d the shortest"), Driven.Num(), Way.Num()), Driven == Way);
	TestTrue(TEXT("sent nowhere, it drives on"), Traffic.ClearGoal(Handle) && Traffic.GetVehicles().Find(Handle)->GoalTrack == INDEX_NONE);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdTripsTest, "DreamCity.Crowd.Trips.PeopleGoWhereTheHourSaysAndStayAWhileOrGoIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdTripsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeUses(*this));
	const auto Going = [](const UDreamCityCrowdComponent& Crowd, int32& OutPeople)
	{
		int32 Count = 0;
		OutPeople = Crowd.GetSim() ? Crowd.GetSim()->GetPeople().Num() : 0;
		if (Crowd.GetSim())
		{
			Crowd.GetSim()->GetPeople().ForEach([&Count](const int32, const FDreamCityPerson& Person) { Count += Person.GoalEdge != INDEX_NONE ? 1 : 0; });
		}
		return Count;
	};
	// Where they go is their routines' (Life.md, Routines): the city's life, one routine here for all of them.
	{
		City->Life = DreamCityTests::Life::Going(TEXT("Park"));
		const TCityWorld<UDreamCityCrowdComponent> Streets(*City, [](UDreamCityCrowdComponent&) {});
		Streets.Run(0.2);
		int32 People = 0;
		const int32 Sent = Going(*Streets.Component, People);
		TestTrue(FString::Printf(TEXT("all of them out to a park go there: %d of %d"), Sent, People), People > 20 && Sent > People * 8 / 10);
	}
	{
		City->Life = DreamCityTests::Life::Wandering();
		const TCityWorld<UDreamCityCrowdComponent> Streets(*City, [](UDreamCityCrowdComponent&) {});
		Streets.Run(0.2);
		int32 People = 0;
		TestEqual(TEXT("walking about, nobody goes anywhere"), Going(*Streets.Component, People), 0);
	}
	{
		// To the parks only, staying long: they come there, and stand by its entries.
		City->Life = DreamCityTests::Life::Going(TEXT("Park"));
		const TCityWorld<UDreamCityCrowdComponent> Streets(*City, [](UDreamCityCrowdComponent& Crowd)
		{
			Crowd.MinStay = 1000.0f;
			Crowd.MaxStay = 1000.0f;
		});
		Streets.Run(240.0);
		const FDreamCityCrowdSim* Sim = Streets.Component->GetSim();
		const FDreamCityPlaces* Places = Streets.Component->GetPlaces();
		int32 Staying = 0;
		int32 AtAnEntry = 0;
		if (Sim && Places)
		{
			Sim->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				if (!Person.bArrived)
				{
					return;
				}
				++Staying;
				for (const int32 Entry : Places->OfUse(TEXT("Park")))
				{
					const FDreamCityPlace& Place = Places->GetPlaces()[Entry];
					if (Place.WalkEdge == Person.Place.Edge && FMath::Abs(Place.WalkDistance - Person.Place.Distance) < 1.0)
					{
						++AtAnEntry;
						break;
					}
				}
			});
		}
		TestTrue(FString::Printf(TEXT("people come to the parks and stay: %d"), Staying), Staying > 0);
		TestEqual(TEXT("each by an entry"), AtAnEntry, Staying);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficTripsTest, "DreamCity.Traffic.Trips.VehiclesDriveWhereTheHourSaysAndParkWhereNoPlayerIsNear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficTripsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeUses(*this));
	const auto Set = [](UDreamCityTrafficComponent& Traffic)
	{
		Traffic.MaxVehicles = 40;
		Traffic.Density = 30.0f;
		Traffic.SpawnRadius = 15000.0f;
		Traffic.MinSpawnDistance = 3000.0f;
		Traffic.DespawnRadius = 18000.0f;
		Traffic.ActorRadius = 1000.0f;
		Traffic.MinTripDistance = 3000.0f;
	};
	const TCityWorld<UDreamCityTrafficComponent> Roads(*City, Set);
	Roads.Run(0.2);
	int32 Vehicles = 0;
	int32 Sent = 0;
	Roads.Component->GetSim()->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
	{
		++Vehicles;
		Sent += Vehicle.GoalTrack != INDEX_NONE ? 1 : 0;
	});
	TestTrue(FString::Printf(TEXT("about half drive somewhere: %d of %d"), Sent, Vehicles), Vehicles > 10 && Sent > Vehicles * 3 / 10 && Sent < Vehicles * 7 / 10);
	const int32 ParkedBefore = Roads.Component->NumParked();
	Roads.Run(300.0);
	TestTrue(FString::Printf(TEXT("and park as they come there: %d parked, %d before"), Roads.Component->NumParked(), ParkedBefore), Roads.Component->NumParked() > ParkedBefore);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficTripsOutsideTest, "DreamCity.Traffic.Trips.OutOfTheActiveAreasVehiclesComeAndGoWithoutParking",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficTripsOutsideTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeUses(*this));
	const auto Set = [](UDreamCityTrafficComponent& Traffic)
	{
		Traffic.MaxVehicles = 40;
		Traffic.Density = 30.0f;
		Traffic.SpawnRadius = 15000.0f;
		Traffic.MinSpawnDistance = 3000.0f;
		Traffic.DespawnRadius = 18000.0f;
		Traffic.ActorRadius = 1000.0f;
		Traffic.MinTripDistance = 3000.0f;
	};
	const TCityWorld<UDreamCityTrafficComponent> Roads(*City, Set);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&Roads.World.Get());
	if (!TestNotNull(TEXT("the world has its agents"), Agents))
	{
		return false;
	}
	// The only active area far off the town: every vehicle in it is out of all of them.
	Agents->SetActiveArea(Roads.Component, FVector(1.0e6, 1.0e6, 0.0), 1000.0f, 4);
	Roads.Run(0.2);
	int32 Sent = 0;
	int32 Out = 0;
	Roads.Component->GetSim()->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
	{
		Sent += Vehicle.GoalTrack != INDEX_NONE ? 1 : 0;
		Out += Vehicle.Every > 1 ? 1 : 0;
	});
	TestTrue(FString::Printf(TEXT("vehicles drive somewhere, out of the areas: %d sent, %d out"), Sent, Out), Sent > 3 && Out > 10);
	const int32 ParkedBefore = Roads.Component->NumParked();
	Roads.Run(300.0);
	TestTrue(FString::Printf(TEXT("and none parks as it comes there: %d parked, %d before"), Roads.Component->NumParked(), ParkedBefore), Roads.Component->NumParked() <= ParkedBefore);
	Agents->ClearActiveArea(Roads.Component);
	return true;
}
}

#endif
