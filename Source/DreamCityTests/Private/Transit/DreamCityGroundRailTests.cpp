// Copyright DreamMoon. All Rights Reserved.

// A rail line on the ground: laid between walls, the lots keeping off it and no street a fill lays crossing it; where a road
// drawn on the ground crosses it, a level crossing, the rails flush in the road and the beds and walls broken there. A train
// closes a crossing from short of it until its tail is past, and the traffic waits at it.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroundRailTests
{
	/** Two avenues, and a tram line on the ground across both, north to south at x = -60 m; a grid round it. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Grade(Seed = 31)
{
    Boundary = rect(Size = (400m, 300m));
    network {
        South  = line((-210m, 0m), (210m, 0m), Class = Avenue);
        North  = line((-210m, 100m), (210m, 100m), Class = Avenue);
        transit {
            class Tram { Tracks = 2; Spacing = 4m; Width = 8m; Platform = 40m; PlatformWidth = 3m; Speed = 40; }
            Line = line((-60m, -160m, 0m), (-60m, 160m, 0m), Class = Tram, Level = 0);
            station Mid { Line = Line; At = 30%; }
        }
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
        class Local  { Width = 8m; Sidewalk = 2m; }
    }
    district Town { Fill = grid(Cell = (50m, 40m), Class = Local); Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Height = 10m; Grammar = Box; }
}
)DCT");
}

using namespace DreamCityGroundRailTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundRailTest, "DreamCity.Transit.Ground.ALineOnTheGroundCrossesItsRoadsAtLevelCrossings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundRailTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Grade.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Grade.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	if (!TestEqual(TEXT("one line, on the ground"), Layout.Transit.Lines.Num(), 1) || !TestEqual(TEXT("on the ground"), Layout.Transit.Lines[0].Layer, 0))
	{
		return false;
	}
	const FDreamCityRail& Line = Layout.Transit.Lines[0];
	const double Corridor = DreamCity::Transit::CorridorHalfWidth(Line);

	// The two avenues cross it, each a level crossing as wide along it as the avenue is street line to street line.
	int32 OnAvenues = 0;
	for (const FDreamCityLevelCrossing& Crossing : Layout.Transit.Crossings)
	{
		const bool bAvenue = FMath::IsNearlyEqual(Crossing.Point.Y, 0.0, 1.0) || FMath::IsNearlyEqual(Crossing.Point.Y, 10000.0, 1.0);
		OnAvenues += bAvenue && FMath::IsNearlyEqual(Crossing.Point.X, -6000.0, 1.0) && FMath::IsNearlyEqual(Crossing.To - Crossing.From, 1800.0, 2.0) ? 1 : 0;
	}
	TestEqual(TEXT("a level crossing at each avenue"), OnAvenues, 2);

	// No street the grid laid crosses it, and the lots keep off it out to its walls.
	int32 Crossed = 0;
	for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
	{
		if (Edge.Class != TEXT("Local"))
		{
			continue;
		}
		for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
		{
			const double X0 = Edge.Points[Index].X;
			const double X1 = Edge.Points[Index + 1].X;
			Crossed += (X0 - -6000.0) * (X1 - -6000.0) < 0.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no street the grid laid crosses it"), Crossed, 0);
	int32 OnIt = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (const FVector2D& Point : Lot.Polygon)
		{
			OnIt += FMath::Abs(Point.X - -6000.0) < Corridor - 1.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no lot within its walls"), OnIt, 0);

	// Baked: beds and walls along it but not across the avenues, its rails flush in them.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const auto Count = [&Data](const EDreamCitySurfaceKind Kind, TFunctionRef<bool(const FVector&)> Where)
	{
		int32 Found = 0;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == Kind && Index < Surface.Positions.Num(); ++Index)
			{
				Found += Where(FVector(Surface.Positions[Index])) ? 1 : 0;
			}
		}
		return Found;
	};
	const auto NearLine = [](const FVector& Point) { return FMath::Abs(Point.X - -6000.0) < 700.0; };
	const auto OnAnAvenue = [](const FVector& Point) { return FMath::Abs(Point.Y) < 850.0 || FMath::Abs(Point.Y - 10000.0) < 850.0; };
	TestTrue(TEXT("its beds along it"), Count(EDreamCitySurfaceKind::Trackbed, [&](const FVector& Point) { return NearLine(Point) && !OnAnAvenue(Point); }) > 0);
	TestEqual(TEXT("and none across an avenue"), Count(EDreamCitySurfaceKind::Trackbed, [&](const FVector& Point) { return NearLine(Point) && OnAnAvenue(Point); }), 0);
	// Flush from street line to street line, 9 m either side of the avenue's middle.
	const auto ToStreetLines = [](const FVector& Point) { return FMath::Abs(Point.Y) < 905.0 || FMath::Abs(Point.Y - 10000.0) < 905.0; };
	TestTrue(TEXT("its rails flush in the avenues"), Count(EDreamCitySurfaceKind::Rail, [&](const FVector& Point) { return NearLine(Point) && ToStreetLines(Point) && Point.Z < 5.0; }) > 0);
	TestTrue(TEXT("its walls along it"), Count(EDreamCitySurfaceKind::Viaduct, [&](const FVector& Point)
	{
		return FMath::Abs(FMath::Abs(Point.X - -6000.0) - (DreamCity::Transit::CorridorHalfWidth(Data->Transit.Lines[0]) - DreamCity::CorridorWallThickness * 0.5)) < DreamCity::CorridorWallThickness
			&& FMath::IsNearlyEqual(Point.Z, DreamCity::CorridorWallHeight, 1.0);
	}) > 0);
	TestEqual(TEXT("broken across the avenues"), Count(EDreamCitySurfaceKind::Viaduct, [&](const FVector& Point)
	{
		return NearLine(Point) && (FMath::Abs(Point.Y) < 850.0 || FMath::Abs(Point.Y - 10000.0) < 850.0) && FMath::IsNearlyEqual(Point.Z, DreamCity::CorridorWallHeight, 1.0);
	}), 0);
	TestEqual(TEXT("the bake keeps the crossings"), Data->Transit.Crossings.Num(), Layout.Transit.Crossings.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrossingClosedTest, "DreamCity.Transit.Ground.ATrainClosesACrossingFromShortOfItTillItsTailIsPast",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrossingClosedTest::RunTest(const FString& Parameters)
{
	using DreamCity::Transit::CrossingClosed;
	// A kilometre of line, a road 10 m wide across it 100 m along; a train 50 m long.
	FDreamCityRail Line;
	Line.Points = { FVector::ZeroVector, FVector(100000.0, 0.0, 0.0) };
	FDreamCityLevelCrossing Crossing;
	Crossing.Line = 0;
	Crossing.Along = 10500.0f;
	Crossing.From = 10000.0f;
	Crossing.To = 11000.0f;
	constexpr double Train = 5000.0;
	const double Behind = 1000.0 + Train + DreamCity::Transit::CrossingClearance;

	TestFalse(TEXT("standing 100 m short, open"), CrossingClosed(Line, Crossing, 0.0, 1, Train, 0.0, 20.0));
	TestTrue(TEXT("standing 20 m short, closed: 30 m at the least"), CrossingClosed(Line, Crossing, 8000.0, 1, Train, 0.0, 20.0));
	TestTrue(TEXT("coming at 10 m/s from 100 m short, closed: 20 s is 200 m"), CrossingClosed(Line, Crossing, 0.0, 1, Train, 1000.0, 20.0));
	TestTrue(TEXT("over it, closed"), CrossingClosed(Line, Crossing, 10500.0, 1, Train, 1000.0, 20.0));
	TestTrue(TEXT("its tail not yet clear, closed"), CrossingClosed(Line, Crossing, 10000.0 + Behind - 10.0, 1, Train, 1000.0, 20.0));
	TestFalse(TEXT("its tail clear, open"), CrossingClosed(Line, Crossing, 10000.0 + Behind + 10.0, 1, Train, 1000.0, 20.0));
	TestTrue(TEXT("the other way, 10 m short of its far side, closed"), CrossingClosed(Line, Crossing, 12000.0, -1, Train, 0.0, 20.0));
	TestFalse(TEXT("the other way, past it, open"), CrossingClosed(Line, Crossing, 9000.0 - Behind, -1, Train, 0.0, 20.0));

	// Round a loop: coming round to it from the end of the line, closed; gone round past its start, past it.
	FDreamCityRail Loop = Line;
	Loop.Points = { FVector::ZeroVector, FVector(50000.0, 0.0, 0.0), FVector(50000.0, 1000.0, 0.0), FVector(0.0, 1000.0, 0.0) };
	Loop.bLoop = true;
	const double Round = DreamCity::Transit::LengthOf(Loop);
	FDreamCityLevelCrossing Near = Crossing;
	Near.From = 1000.0f;
	Near.To = 2000.0f;
	TestTrue(TEXT("20 m from coming round to it, closed"), CrossingClosed(Loop, Near, Round - 1000.0, 1, Train, 0.0, 20.0));
	TestFalse(TEXT("200 m from coming round to it, standing, open"), CrossingClosed(Loop, Near, Round - 19000.0, 1, Train, 0.0, 20.0));
	TestTrue(TEXT("over it, closed"), CrossingClosed(Loop, Near, 1500.0, 1, Train, 0.0, 20.0));
	TestFalse(TEXT("far past it, open"), CrossingClosed(Loop, Near, 40000.0, 1, Train, 0.0, 20.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrossingTrafficTest, "DreamCity.Transit.Ground.TrafficWaitsAtAClosedCrossing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrossingTrafficTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Grade.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Grade.dct"), DreamCityTests::SmallSources(Files));
	if (City.HasErrors())
	{
		AddError(TEXT("the town does not compile"));
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	if (!TestEqual(TEXT("two crossings"), Data->Transit.Crossings.Num(), 2))
	{
		return false;
	}

	DreamCityTests::FPhysicsWorld World;
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(-6000.0, 5000.0, 3000.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
	AActor* ForTraffic = World.Get().SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(ForTraffic);
	Traffic->City = Data.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 60;
	Traffic->Density = 60.0f;
	Traffic->SpawnRadius = 20000.0f;
	Traffic->MinSpawnDistance = 1000.0f;
	Traffic->DespawnRadius = 25000.0f;
	Traffic->SetViewers({ Viewer });
	ForTraffic->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	AActor* ForTrains = World.Get().SpawnActor<AActor>();
	UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(ForTrains);
	Trains->City = Data.Get();
	Trains->bActors = false;
	Trains->Headway = 40.0f;
	Trains->Dwell = 5.0f;
	// Shut only while a train is within 30 m, for there to be time open between.
	Trains->CrossingWarning = 0.0f;
	Trains->SetViewers({ Viewer });
	ForTrains->SetRootComponent(Trains);
	Trains->RegisterComponent();

	// Each lane of the avenues, the line it stops at: a metre short of the corridor, which crosses it square.
	const double Corridor = DreamCity::Transit::CorridorHalfWidth(Data->Transit.Lines[0]);
	TMap<int32, TPair<int32, double>> StopLines;
	constexpr float Frame = 1.0f / 30.0f;
	Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
	Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
	const FDreamCityLaneGraph& Graph = Traffic->GetSim()->GetGraph();
	for (int32 Index = 0; Index < Data->Transit.Crossings.Num(); ++Index)
	{
		const FDreamCityLevelCrossing& Crossing = Data->Transit.Crossings[Index];
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			if (Data->Traffic.Lanes[Track].SubEdge == Crossing.Road)
			{
				const FDreamCityTrack& Lane = Graph.GetTrack(Track);
				double Along = 0.0;
				double Best = TNumericLimits<double>::Max();
				for (int32 Point = 0; Point + 1 < Lane.Points.Num(); ++Point)
				{
					const FVector Closest = FMath::ClosestPointOnSegment(Crossing.Point, Lane.Points[Point], Lane.Points[Point + 1]);
					if (FVector::DistSquared2D(Closest, Crossing.Point) < Best)
					{
						Best = FVector::DistSquared2D(Closest, Crossing.Point);
						Along = Lane.Distances[Point] + FVector::Dist(Lane.Points[Point], Closest);
					}
				}
				StopLines.Add(Track, { Index, Along - Corridor - 100.0 });
			}
		}
	}
	TestEqual(TEXT("both ways of both avenues"), StopLines.Num(), 4);

	// Two minutes: closed and open in turn; while it is, nothing that was short of its line goes over it, and some wait at it.
	TArray<bool> WasClosed;
	WasClosed.Init(false, Data->Transit.Crossings.Num());
	TMap<int32, double> WasAt;
	int32 ClosedFrames = 0;
	int32 OpenFrames = 0;
	int32 Waiting = 0;
	int32 Ran = 0;
	for (int32 Step = 0; Step < 3600; ++Step)
	{
		Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
		Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
		World.Tick(Frame);
		TArray<bool> Closed;
		for (int32 Index = 0; Index < Data->Transit.Crossings.Num(); ++Index)
		{
			Closed.Add(Trains->IsCrossingClosed(Index));
			(Closed.Last() ? ClosedFrames : OpenFrames) += 1;
		}
		TMap<int32, double> At;
		Traffic->GetSim()->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
		{
			const TPair<int32, double>* Stop = StopLines.Find(Vehicle.Place.Track);
			if (!Stop)
			{
				return;
			}
			At.Add(Vehicle.Number, Vehicle.Place.Distance);
			const double* Before = WasAt.Find(Vehicle.Number);
			if (Closed[Stop->Key] && WasClosed[Stop->Key] && Before && *Before < Stop->Value - 20.0 && Vehicle.Place.Distance > Stop->Value + 20.0)
			{
				++Ran;
			}
			Waiting += Closed[Stop->Key] && Vehicle.Speed < 10.0 && Vehicle.Place.Distance < Stop->Value && Vehicle.Place.Distance > Stop->Value - 3000.0 ? 1 : 0;
		});
		WasAt = MoveTemp(At);
		WasClosed = MoveTemp(Closed);
	}
	TestTrue(FString::Printf(TEXT("closed some of the time (%d frames)"), ClosedFrames), ClosedFrames > 0);
	TestTrue(FString::Printf(TEXT("open some of the time (%d frames)"), OpenFrames), OpenFrames > 0);
	TestEqual(TEXT("nothing goes over a closed crossing's line"), Ran, 0);
	TestTrue(FString::Printf(TEXT("traffic waits at the gates (%d vehicle frames)"), Waiting), Waiting > 0);
	return true;
}

#endif
