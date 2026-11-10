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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPassengersTest, "DreamCity.Traffic.Trains.PeopleGoByTrainFromTheirStationToAnotherAndComeDownToGoOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPassengersTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeRail(*this));
	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
	Trains->City = City.Get();
	Trains->bActors = false;
	Trains->Headway = 40.0f;
	Trains->Dwell = 10.0f;
	Trains->ClimbTime = 5.0f;
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = City.Get();
	Crowd->bActors = false;
	Crowd->MaxPeople = 60;
	Crowd->TripShare = 1.0f;
	Crowd->MinTripDistance = 0.0f;
	Crowd->Trips.Reset();
	Crowd->Trips.AddDefaulted_GetRef().Goals.Add(TEXT("Station"), 1.0f);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, -50.0, 1000.0)) };
	Trains->SetViewers(Viewers);
	Crowd->SetViewers(Viewers);
	Holder->SetRootComponent(Trains);
	Trains->RegisterComponent();
	Crowd->RegisterComponent();

	TSet<int32> Rode;
	TSet<int32> RightWay;
	int32 MostWaiting = 0;
	for (int32 Frame = 0; Frame < 10 * 360; ++Frame)
	{
		Trains->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		MostWaiting = FMath::Max(MostWaiting, Trains->NumPassengers(EDreamCityPassengerState::Waiting));
		for (const FDreamCityPassenger& Passenger : Trains->GetPassengers())
		{
			if (Passenger.State != EDreamCityPassengerState::Riding)
			{
				continue;
			}
			Rode.Add(Passenger.Id);
			// On the track whose trains go towards their station: the forward one where it lies further along.
			FDreamCityTrainPlace Place;
			int32 Line = INDEX_NONE;
			int32 Train = INDEX_NONE;
			if (Trains->PlaceOfTrain(Passenger.Train, Place, Line, Train))
			{
				const bool bForward = City->Transit.Stations[Passenger.Destination].Along > City->Transit.Stations[Passenger.Station].Along;
				const int32 Forward = DreamCity::Transit::ForwardTrack(City->Transit, City->Transit.Lines[0]);
				RightWay.Add(Passenger.Id);
				if (Place.Track != (bForward ? Forward : 1 - Forward) && Place.Station == Passenger.Station)
				{
					RightWay.Remove(Passenger.Id);
				}
			}
		}
	}
	int32 Down = 0;
	for (const int32 Id : Rode)
	{
		Down += Trains->GetPassengers().ContainsByPredicate([Id](const FDreamCityPassenger& Passenger) { return Passenger.Id == Id; }) ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("people come up to the platforms and wait: %d at most"), MostWaiting), MostWaiting > 0);
	TestTrue(FString::Printf(TEXT("they get on the trains: %d rode"), Rode.Num()), Rode.Num() > 0);
	TestEqual(TEXT("each on a train going their way"), RightWay.Num(), Rode.Num());
	TestTrue(FString::Printf(TEXT("and get off at their stations and come down: %d"), Down), Down > 0);
	TestFalse(TEXT("a station of no line with trains takes nobody"), Trains->Board(Crowd, 0, NAME_None, 0, 0));
	return true;
}

#endif
