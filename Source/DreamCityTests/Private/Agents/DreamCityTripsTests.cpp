// Copyright DreamMoon. All Rights Reserved.

// Where people and vehicles go: every place of a city's is reached on foot and by road and found by what its lot is for;
// someone sent somewhere walks the shortest way there and stands, a vehicle drives the shortest way; and, of their own, a
// crowd sends its people to the places the hour says, where they stay a while or go in, and the traffic its vehicles, which
// park where no player is near.

#include "DreamCityAgents.h"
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

using namespace DreamCityTripsTests;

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

#endif
