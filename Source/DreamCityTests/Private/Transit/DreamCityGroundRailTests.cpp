// Copyright DreamMoon. All Rights Reserved.

// A rail line on the ground: laid between walls, the lots keeping off it and no street a fill lays running along it; where a
// road crosses it, a level crossing, the rails flush in the road and the beds and walls broken there. A train
// closes a crossing from short of it until its tail is past, and the traffic waits at it. An underground line comes up
// through a portal into a cutting no street crosses, the ground cut over it, and onto the ground between a ground line's walls,
// crossed there at level crossings.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "DreamCityVehicleSim.h"
#include "DreamCityViaducts.h"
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

	/** An avenue, and a metro line 15 m under it coming up north of it, at x = -60 m: through a portal 17 m north of the
	 *  avenue into a cutting, onto the ground 58 m north of it, and on to the north edge; a station in its tunnel. */
	const TCHAR* const Rise = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Rise(Seed = 32)
{
    Boundary = rect(Size = (400m, 300m));
    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 40m; PlatformWidth = 3m; }
            Line = line((-60m, -160m, -15m), (-60m, -40m, -15m), (-60m, 60m, 0m), (-60m, 160m, 0m), Class = Metro, Level = -1);
            station Deep { Line = Line; At = 15%; }
        }
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
        class Local  { Width = 8m; Sidewalk = 2m; }
    }
    district Town { Fill = grid(Cell = (50m, 40m), Class = Local); Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Height = 10m; Grammar = Box; }
}
)DCT");

	/** How many times the grid's streets cross x = X where Where says of the y they cross at, and how many of their pieces
	 *  run along it within a corridor's reach. */
	TPair<int32, int32> GridStreetsAcross(const FDreamCityLayout& Layout, const double X, TFunctionRef<bool(double)> Where)
	{
		TPair<int32, int32> Out(0, 0);
		const double Reach = DreamCity::Transit::CorridorHalfWidth(Layout.Transit.Lines[0]);
		for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
		{
			for (int32 Index = 0; Edge.Class == TEXT("Local") && Index + 1 < Edge.Points.Num(); ++Index)
			{
				const FVector& A = Edge.Points[Index];
				const FVector& B = Edge.Points[Index + 1];
				if ((A.X - X) * (B.X - X) < 0.0)
				{
					Out.Key += Where(FMath::Lerp(A.Y, B.Y, (X - A.X) / (B.X - A.X))) ? 1 : 0;
				}
				Out.Value += FMath::Abs(A.X - X) < Reach && FMath::Abs(B.X - X) < Reach && FVector::Dist2D(A, B) > 100.0 && Where((A.Y + B.Y) * 0.5) ? 1 : 0;
			}
		}
		return Out;
	}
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

	// The grid's streets cross it, each at a level crossing, and none runs along it; the lots keep off it out to its walls.
	const auto Streets = DreamCityGroundRailTests::GridStreetsAcross(Layout, -6000.0, [](double) { return true; });
	TestTrue(FString::Printf(TEXT("the grid's streets cross it (%d)"), Streets.Key), Streets.Key > 0);
	TestEqual(TEXT("each at a level crossing"), Layout.Transit.Crossings.Num(), Streets.Key + 2);
	TestEqual(TEXT("none runs along it"), Streets.Value, 0);
	// Nor across its station's platforms: 30% along, 64 m south of the avenue, 40 m long.
	const double Station = -16000.0 + 0.3 * 32000.0;
	TestEqual(TEXT("no street the grid laid crosses its station's platforms"),
		DreamCityGroundRailTests::GridStreetsAcross(Layout, -6000.0, [Station](const double Y) { return FMath::Abs(Y - Station) < 2100.0; }).Key, 0);
	TestFalse(TEXT("nor is a road drawn across them"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5705"); })
		|| Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5705"); }));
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

	// Its station moved halfway along, onto the south avenue: said.
	DreamCityTests::FFileTable Moved = DreamCityTests::SmallFiles();
	Moved.Texts.Add(TEXT("Cities/Grade.dct"), FString(Town).Replace(TEXT("At = 30%"), TEXT("At = 50%")));
	const FDreamCityCompiledCity Across = DreamCity::Project::CompileCity(TEXT("Cities/Grade.dct"), DreamCityTests::SmallSources(Moved));
	const FDreamCityBuiltCity AcrossBuilt = DreamCity::Project::BuildCity(Across);
	TestTrue(TEXT("a road drawn across a station's platforms on the ground is said"), AcrossBuilt.Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == TEXT("DCT5705");
	}));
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
	if (!TestTrue(TEXT("the avenues' crossings and the grid's"), Data->Transit.Crossings.Num() > 2))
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
	TestEqual(TEXT("both ways of every road crossing it"), StopLines.Num(), 2 * Data->Transit.Crossings.Num());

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPortalTest, "DreamCity.Transit.Ground.AnUndergroundLineComesUpThroughAPortal",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPortalTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Rise.dct"), Rise);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Rise.dct"), DreamCityTests::SmallSources(Files));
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
	if (!TestEqual(TEXT("one line, under the ground"), Layout.Transit.Lines.Num(), 1))
	{
		return false;
	}
	const FDreamCityRail& Line = Layout.Transit.Lines[0];
	const double Corridor = DreamCity::Transit::CorridorHalfWidth(Line);

	// Open to the sky from its portal on: the lots keep off it there and no street the grid laid crosses it; over its tunnel
	// they may stand.
	const TArray<TArray<FVector>> Open = DreamCity::Transit::OpenStretches(Line, [](const FVector2D&) { return 0.0; });
	if (!TestEqual(TEXT("one stretch open to the sky"), Open.Num(), 1))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("from its portal, 17 m north of the avenue (%.0f cm)"), Open[0][0].Y), FMath::Abs(Open[0][0].Y - 1667.0) < 600.0);
	TestTrue(TEXT("to its end"), FMath::IsNearlyEqual(Open[0].Last().Y, 16000.0, 1.0));
	int32 OnIt = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		for (const FVector2D& Point : Lot.Polygon)
		{
			OnIt += FMath::Abs(Point.X - -6000.0) < Corridor - 1.0 && Point.Y > 2500.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no lot over its cutting or by it on the ground"), OnIt, 0);
	const auto Cutting = DreamCityGroundRailTests::GridStreetsAcross(Layout, -6000.0, [](const double Y) { return Y > 1000.0 && Y < 5500.0; });
	TestEqual(TEXT("no street the grid laid crosses its cutting"), Cutting.Key, 0);
	const auto OnGround = DreamCityGroundRailTests::GridStreetsAcross(Layout, -6000.0, [](const double Y) { return Y > 6000.0; });
	TestTrue(FString::Printf(TEXT("the grid's streets cross it on the ground (%d)"), OnGround.Key), OnGround.Key > 0);
	TestEqual(TEXT("each at a level crossing"), Layout.Transit.Crossings.Num(), OnGround.Key);
	TestEqual(TEXT("none runs along it there"), OnGround.Value, 0);

	// Baked: its tunnel roofed over south of the portal, a portal over the mouth, a cutting's walls up to the ground, the
	// ground cut over it, and a ground line's walls where it is on the ground.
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
	const auto LineZ = [](const double Y) { return Y <= -4000.0 ? -1500.0 : Y >= 6000.0 ? 0.0 : -1500.0 + 1500.0 * (Y + 4000.0) / 10000.0; };
	const double Half = Line.Width * 0.5;
	// Its roof's underside, its headroom over the line -- looked for past the portal where the cutting's railings stand lower.
	const auto RoofUnderside = [&](const FVector& Point)
	{
		return FMath::Abs(Point.X - -6000.0) < Half + 1.0 && FMath::IsNearlyEqual(Point.Z, LineZ(Point.Y) + DreamCity::TunnelHeadroom, 2.0);
	};
	TestTrue(TEXT("its roof over it under the avenue"), Count(EDreamCitySurfaceKind::Tunnel, [&](const FVector& Point) { return RoofUnderside(Point) && Point.Y < 1000.0; }) > 0);
	TestEqual(TEXT("and none past its portal"), Count(EDreamCitySurfaceKind::Tunnel, [&](const FVector& Point) { return RoofUnderside(Point) && Point.Y > 4500.0; }), 0);
	const double Outside = Half + DreamCity::TunnelWall;
	TestTrue(TEXT("a portal over its mouth, up to the ground"), Count(EDreamCitySurfaceKind::Tunnel, [&](const FVector& Point)
	{
		return FMath::Abs(FMath::Abs(Point.X - -6000.0) - Outside) < 1.0 && Point.Y > 1000.0 && Point.Y < 2500.0 && Point.Z > -60.0;
	}) > 0);
	TestTrue(TEXT("its cutting's coping by the ground"), Count(EDreamCitySurfaceKind::Tunnel, [&](const FVector& Point)
	{
		return FMath::Abs(FMath::Abs(Point.X - -6000.0) - Outside) < 1.0 && Point.Y > 3000.0 && Point.Y < 5000.0 && FMath::Abs(Point.Z) < 60.0;
	}) > 0);
	TestTrue(TEXT("a railing along it"), Count(EDreamCitySurfaceKind::Tunnel, [&](const FVector& Point)
	{
		return FMath::Abs(Point.X - -6000.0) < Outside + 50.0 && Point.Y > 2500.0 && Point.Y < 4500.0 && Point.Z > 50.0;
	}) > 0);
	TestTrue(TEXT("a ground line's walls on the ground"), Count(EDreamCitySurfaceKind::Viaduct, [&](const FVector& Point)
	{
		return FMath::Abs(Point.X - -6000.0) < Corridor + 1.0 && Point.Y > 7000.0 && FMath::IsNearlyEqual(Point.Z, DreamCity::CorridorWallHeight, 1.0);
	}) > 0);
	TestEqual(TEXT("and none by its cutting"), Count(EDreamCitySurfaceKind::Viaduct, [&](const FVector& Point)
	{
		return FMath::Abs(Point.X - -6000.0) < Corridor + 1.0 && Point.Y > 2500.0 && Point.Y < 5000.0 && FMath::IsNearlyEqual(Point.Z, DreamCity::CorridorWallHeight, 1.0);
	}), 0);
	// The ground has a hole over the cutting: no triangle of it covers the line's middle there; one does over the tunnel.
	const auto Covers = [&Data](const FVector2D& Where)
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == EDreamCitySurfaceKind::Ground && Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector2D A(Surface.Positions[Surface.Indices[Index]].X, Surface.Positions[Surface.Indices[Index]].Y);
				const FVector2D B(Surface.Positions[Surface.Indices[Index + 1]].X, Surface.Positions[Surface.Indices[Index + 1]].Y);
				const FVector2D C(Surface.Positions[Surface.Indices[Index + 2]].X, Surface.Positions[Surface.Indices[Index + 2]].Y);
				const double D1 = FVector2D::CrossProduct(B - A, Where - A);
				const double D2 = FVector2D::CrossProduct(C - B, Where - B);
				const double D3 = FVector2D::CrossProduct(A - C, Where - C);
				if ((D1 >= 0.0 && D2 >= 0.0 && D3 >= 0.0) || (D1 <= 0.0 && D2 <= 0.0 && D3 <= 0.0))
				{
					return true;
				}
			}
		}
		return false;
	};
	TestFalse(TEXT("no ground over its cutting"), Covers(FVector2D(-6000.0, 4000.0)));
	TestTrue(TEXT("ground over its tunnel"), Covers(FVector2D(-6000.0, -2000.0)));
	return true;
}

#endif
