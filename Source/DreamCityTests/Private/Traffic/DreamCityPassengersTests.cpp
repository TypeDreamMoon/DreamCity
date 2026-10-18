// Copyright DreamMoon. All Rights Reserved.

// People going by train: every station has a way up from the street on each side of its line; someone come to one climbs
// to the platform of the track whose trains go their way, gets on the first that stands there, gets off at their station,
// and comes down to the street to go on.

#include "DreamCityAgents.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPassengersTests
{
	/** A town between two avenues, a raised line along the south of it with three stations, homes and shops. */
	const TCHAR* const RailTown = TEXT(R"DCT(city Rail(Seed = 5)
{
    Boundary = rect(Size = (600m, 300m));

    network {
        Across = line((-310m, 0m), (310m, 0m), Class = Avenue);
        Along  = line((-310m, -80m), (310m, -80m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }

        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Piers = 30m; Platform = 90m; PlatformWidth = 3.5m; Speed = 70; }
            Spur = line((-280m, -100m, 10m), (280m, -100m, 10m), Class = Metro, Level = 1);
            station West   { Line = Spur; At = 25%; }
            station Middle { Line = Spur; At = 50%; }
            station East   { Line = Spur; At = 75%; }
        }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use  = { Home: 2, Shop: 1 };
    }
}
)DCT");

	UDreamCityData* BakeRail(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Rail.dct"), RailTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Rail.dct"), DreamCityTests::SmallSources(Files));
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
}

using namespace DreamCityPassengersTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationAccessTest, "DreamCity.Agents.Places.EveryStationHasAWayUpFromTheStreetOnEachSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationAccessTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeRail(*this));
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	if (!TestTrue(TEXT("the city has its places and its stations"), Graphs.IsValid() && City->Transit.Stations.Num() == 3))
	{
		return true;
	}
	const FDreamCityPlaces& Places = *Graphs.Places;
	int32 Ways = 0;
	for (int32 Station = 0; Station < 3; ++Station)
	{
		for (const int32 Side : { 1, -1 })
		{
			const int32 Access = Places.StationAccess(Station, Side, false);
			if (!TestTrue(FString::Printf(TEXT("station %d has a way up on side %d"), Station, Side), Access != INDEX_NONE))
			{
				continue;
			}
			++Ways;
			const FDreamCityPlace& Place = Places.GetPlaces()[Access];
			const FVector Middle = DreamCity::Transit::PointAt(City->Transit.Lines[0], City->Transit.Stations[Station].Along);
			TestTrue(TEXT("on a walkway near the foot of its platform"), Place.WalkEdge != INDEX_NONE && FVector::Dist2D(Place.Location, Middle) < 4000.0);
			TestTrue(TEXT("its platform up on the deck, on its side"), Place.Platform.Z > Middle.Z && FMath::Sign((Place.Platform - Middle).Y) == Side);
			TestTrue(TEXT("found as a station"), Places.OfUse(TEXT("Station")).Contains(Access) && Place.Tags.Contains(TEXT("station")));
		}
	}
	TestEqual(TEXT("six ways up"), Ways, 6);
	return true;
}

#endif
