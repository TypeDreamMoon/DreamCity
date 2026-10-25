// Copyright DreamMoon. All Rights Reserved.

// A class's bus lanes: the lane by the kerb each way that has two lanes or more is for buses alone. No other traffic's
// movement leads onto one, and the lane beside it turns to the kerb's side across it; a car never moves over into one nor
// comes onto one, and a lot's way onto the road is the lane beside it. The bake paints it, and writes the city's bus word
// along it.

#include "DreamCityArrows.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBusLaneTests
{
	using namespace DreamCityTests;

	/** Two avenues crossing, three lanes each way, the outermost a bus lane; a street off one, a lane each way, so none. */
	const TCHAR* const Town = TEXT(R"DCT(city Buses(Seed = 5)
{
    Boundary = rect(Size = (400m, 400m));
    BusWord = "BUS";
    network {
        EastWest = line((-210m, 0m), (210m, 0m), Class = Avenue);
        NorthSouth = line((0m, -210m), (0m, 210m), Class = Avenue);
        Side = line((100m, 0m), (100m, 160m), Class = Street);
        class Avenue { Width = 22m; Sidewalk = 4m; Lanes = (3, 3); BusLane = true; Crossing = 3m; }
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); BusLane = true; Crossing = 3m; }
    }
    district Town { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text)
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Buses.dct"), Text);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Buses.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	FName ClassOfLane(const FDreamCityLayout& Layout, const int32 Lane)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
		return SubEdge == INDEX_NONE ? NAME_None : Layout.Network.SubEdges[SubEdge].Class;
	}

	/** The node where the avenues cross. */
	int32 CrossOf(const FDreamCityLayout& Layout)
	{
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			if (FVector2D(Layout.Network.Nodes[Node].Position).Equals(FVector2D::ZeroVector, 100.0))
			{
				return Node;
			}
		}
		return INDEX_NONE;
	}

	double DistanceToLane(const FDreamCityLane& Lane, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Lane.Points.Num(); ++Index)
		{
			const FVector2D A(Lane.Points[Index]);
			const FVector2D B(Lane.Points[Index + 1]);
			const FVector2D Ab = B - A;
			const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Ab * T));
		}
		return Best;
	}
}

using namespace DreamCityBusLaneTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBusLanesTest, "DreamCity.Traffic.BusLanes.TheLaneByTheKerbIsForBuses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBusLanesTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	const FDreamCityTraffic& Traffic = Layout.Traffic;
	int32 BusLanes = 0;
	for (int32 Index = 0; Index < Traffic.Lanes.Num(); ++Index)
	{
		const FDreamCityLane& Lane = Traffic.Lanes[Index];
		const bool bAvenue = ClassOfLane(Layout, Index) == TEXT("Avenue");
		// An avenue's lane by the kerb each way, counted from the middle out; a street's never.
		TestEqual(FString::Printf(TEXT("lane %d (ordinal %d of an %s) for buses alone or not"), Index, Lane.Ordinal, bAvenue ? TEXT("avenue") : TEXT("street")), Lane.bBus,
			bAvenue && Lane.Ordinal == 2);
		BusLanes += Lane.bBus ? 1 : 0;
	}
	TestTrue(TEXT("two each way on every stretch of the avenues"), BusLanes >= 8 && BusLanes % 2 == 0);
	for (const FDreamCityRoadSurface& Road : Layout.Streets.Roads)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Road.SubEdge);
		if (SubEdge == INDEX_NONE || Road.Lanes.IsEmpty())
		{
			continue;
		}
		const bool bAvenue = Layout.Network.SubEdges[SubEdge].Class == TEXT("Avenue");
		TestEqual(TEXT("an avenue painted by both kerbs, a street by neither"), !Road.LeftBusLane.IsEmpty() && !Road.RightBusLane.IsEmpty(), bAvenue);
		TestTrue(TEXT("a street painted by neither"), bAvenue || (Road.LeftBusLane.IsEmpty() && Road.RightBusLane.IsEmpty()));
	}

	// Nothing but a bus lane leads onto a bus lane; at the crossing, a bus lane goes straight on and turns to the kerb's side,
	// and so does the lane beside it, across it; the innermost turns across the road.
	const int32 Cross = CrossOf(Layout);
	if (!TestTrue(TEXT("the avenues cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	for (const FDreamCityMovement& Movement : Traffic.Movements)
	{
		TestTrue(TEXT("onto a bus lane from a bus lane alone"), !Traffic.Lanes[Movement.To].bBus || Traffic.Lanes[Movement.From].bBus);
	}
	int32 Arriving = 0;
	for (int32 Index = 0; Index < Traffic.Lanes.Num(); ++Index)
	{
		const FDreamCityLane& Lane = Traffic.Lanes[Index];
		if (Lane.ToNode != Cross)
		{
			continue;
		}
		bool bStraight = false;
		bool bKerbSide = false;
		bool bAcross = false;
		for (int32 Movement = Lane.FirstMovement; Movement < Lane.FirstMovement + Lane.NumMovements; ++Movement)
		{
			bStraight |= Traffic.Movements[Movement].Turn == EDreamCityTurn::Straight;
			bKerbSide |= Traffic.Movements[Movement].Turn == EDreamCityTurn::Right;
			bAcross |= Traffic.Movements[Movement].Turn == EDreamCityTurn::Left;
		}
		if (Lane.bBus)
		{
			++Arriving;
			TestTrue(TEXT("a bus lane goes straight on and turns to the kerb's side"), bStraight && bKerbSide && !bAcross);
		}
		else
		{
			// Kept right, the lane beside the bus lane, ordinal 1, the outermost of the lanes cars drive.
			TestTrue(FString::Printf(TEXT("lane %d, ordinal %d, goes straight on and turns as the outermost or the innermost does"), Index, Lane.Ordinal),
				bStraight && (Lane.Ordinal == 1 ? bKerbSide && !bAcross : bAcross && !bKerbSide));
		}
	}
	TestEqual(TEXT("a bus lane comes into the crossing from each way"), Arriving, 4);

	// A lot's way onto the road is the lane beside its bus lane: by the kerb, the nearest lane cars drive.
	const FDreamCityLaneGraph Graph(Traffic);
	const FVector ByTheKerb(-6000.0, -1060.0, 0.0);
	const FDreamCityTrackPoint Nearest = Graph.FindNearest(ByTheKerb, 2000.0);
	const FDreamCityTrackPoint ForCars = Graph.FindNearest(ByTheKerb, 2000.0, true, /*bForCars*/ true);
	TestTrue(TEXT("by the kerb, the bus lane nearest"), Nearest.IsValid() && Graph.GetTrack(Nearest.Track).bBus);
	TestTrue(TEXT("the nearest lane cars drive beside it"), ForCars.IsValid() && !Graph.GetTrack(ForCars.Track).bBus
		&& (Graph.GetTrack(Nearest.Track).Left == ForCars.Track || Graph.GetTrack(Nearest.Track).Right == ForCars.Track));

	// Said wrong, said.
	const FDreamCityCompiledCity Wrong = DreamCity::Project::CompileCity(TEXT("Cities/Buses.dct"), SmallSources([]
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Buses.dct"), FString(Town).Replace(TEXT("Lanes = (3, 3); BusLane = true;"), TEXT("Lanes = (3, 3); BusLane = 2;")));
		return Files;
	}()));
	TestTrue(TEXT("BusLane is true or false"), Wrong.HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBusLanesPaintedTest, "DreamCity.Traffic.BusLanes.PaintedAndWorded",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBusLanesPaintedTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Paint = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::BusLane; });
	TestTrue(TEXT("the bus lanes painted"), Paint && Paint->Indices.Num() >= 3);
	TestEqual(TEXT("in the plugin's bus lane paint"), Paint ? DreamCity::SurfaceMaterialPath(*Paint) : FString(), FString(TEXT("/DreamCity/Materials/Streets/MI_BusLane")));
	if (Paint)
	{
		// Each point of it on a bus lane.
		int32 Off = 0;
		for (const FVector3f& Point : Paint->Positions)
		{
			bool bOn = false;
			for (const FDreamCityLane& Lane : Layout.Traffic.Lanes)
			{
				bOn |= Lane.bBus && DistanceToLane(Lane, FVector2D(Point.X, Point.Y)) <= Lane.Width * 0.5 + 5.0;
			}
			Off += bOn ? 0 : 1;
		}
		TestEqual(TEXT("the paint on the bus lanes alone"), Off, 0);
	}

	// The word along each bus lane long enough for it: within the lane, the first where it starts.
	FDreamCitySurfaceMesh Words;
	DreamCity::Arrows::AddBusWords(Words, Layout, TEXT("BUS"), DreamCity::Lettering::DefaultFont());
	if (!TestTrue(TEXT("the bus word painted"), Words.Indices.Num() >= 3))
	{
		return false;
	}
	TSet<int32> Worded;
	for (const FVector3f& Point : Words.Positions)
	{
		int32 On = INDEX_NONE;
		for (int32 Index = 0; Index < Layout.Traffic.Lanes.Num() && On == INDEX_NONE; ++Index)
		{
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Index];
			On = Lane.bBus && DistanceToLane(Lane, FVector2D(Point.X, Point.Y)) <= Lane.Width * 0.5 - DreamCity::Arrows::WordMargin + 1.0 ? Index : INDEX_NONE;
		}
		TestTrue(TEXT("the word inside a bus lane"), On != INDEX_NONE);
		Worded.Add(On);
	}
	TestTrue(TEXT("on several bus lanes"), Worded.Num() >= 4);
	// And the city's word is baked so: with the stop words, as paint.
	int32 Marked = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Marked += Surface.Kind == EDreamCitySurfaceKind::Marking ? Surface.Indices.Num() : 0;
	}
	TestTrue(TEXT("the baked paint holds the words"), Marked >= Words.Indices.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBusLanesCarsTest, "DreamCity.Traffic.BusLanes.CarsKeepOffThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBusLanesCarsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	FDreamCityTrafficSettings Settings;
	Settings.Density = 30.0;
	Settings.MaxVehicles = 60;
	Settings.SpawnRadius = 25000.0;
	Settings.MinSpawnDistance = 3000.0;
	// Keen to move over: towards the kerb, and to get by.
	Settings.KerbBias = 200.0;
	Settings.ChangeCooldown = 1.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings, 13);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 5000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	Sim.Populate({ Viewer });
	int32 Seen = 0;
	int32 OnBusLanes = 0;
	int32 Changes = 0;
	for (int32 Round = 0; Round < 10 * 180; ++Round)
	{
		Sim.Step(0.1, { Viewer });
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			++Seen;
			OnBusLanes += Graph.GetTrack(Vehicle.Place.Track).bBus ? 1 : 0;
			Changes += Vehicle.SinceChange < 0.1 + UE_KINDA_SMALL_NUMBER ? 1 : 0;
		});
	}
	TestTrue(TEXT("traffic ran"), Seen > 1000);
	TestTrue(FString::Printf(TEXT("cars moved over (%d)"), Changes), Changes > 0);
	TestEqual(TEXT("never a car on a bus lane"), OnBusLanes, 0);
	return true;
}

#endif
