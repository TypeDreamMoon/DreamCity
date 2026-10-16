// Copyright DreamMoon. All Rights Reserved.

// What moves along the streets is to move on: each lane lies where the markings divide its road and runs the way traffic keeps
// to; at a junction every lane goes on straight, the outermost turns to the kerb's side and the innermost across, and at a dead
// end every lane turns back; roads a fill laid one way, and lanes that lead nowhere, are said; the walkways run along every
// sidewalk, round every corner and over every crossing, all of one piece; and it comes out the same every time, its lanes
// named as their roads are.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrafficTests
{
	/** Two two-way avenues of two lanes each way crossing at the origin, out through the boundary, a stub off one to a dead
	 *  end, and a T where a third road meets the other. DRIVE and EXTRA are filled in. */
	const TCHAR* const CrossText = TEXT(R"DCT(city Cross(Seed = 7)
{
    Boundary = rect(Size = (400m, 300m));
    DRIVE

    network {
        Across = line((-210m, 0m), (210m, 0m), Class = Avenue);
        Along  = line((0m, -160m), (0m, 160m), Class = Avenue);
        Stub   = line((-120m, 0m), (-120m, 70m), Class = Street);
        Stem   = line((120m, -100m), (0m, -100m), Class = Street);
        EXTRA
        class Avenue { Width = 16m; Sidewalk = 3m; Lanes = (2, 2); Median = 1m; Crossing = 4m; }
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	FDreamCityLayout Lay(FAutomationTestBase& Test, const FString& Drive = TEXT(""), const FString& Extra = TEXT(""))
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Cross.dct"), FString(CrossText).Replace(TEXT("DRIVE"), *Drive).Replace(TEXT("EXTRA"), *Extra));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Cross.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::BuildCity(City.Definition);
	}

	/** The node where the most roads meet: the avenues' crossing. */
	int32 CrossingNode(const FDreamCityLayout& Layout)
	{
		int32 Best = INDEX_NONE;
		int32 Most = 0;
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			int32 Roads = 0;
			for (const FDreamCityNodeLink& Link : Layout.Network.Nodes[Node].Links)
			{
				Roads += Layout.Network.ParentEdges[Layout.Network.SubEdges[Link.SubEdge].ParentIndex].Kind == EDreamCityRoadKind::Road ? 1 : 0;
			}
			if (Roads > Most)
			{
				Most = Roads;
				Best = Node;
			}
		}
		return Best;
	}

	/** The node whose road links number Count and that lies nearest Where. */
	int32 NodeNear(const FDreamCityLayout& Layout, const FVector2D& Where)
	{
		int32 Best = INDEX_NONE;
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			const double Distance = FVector2D::Distance(FVector2D(Layout.Network.Nodes[Node].Position), Where);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Best = Node;
			}
		}
		return Best;
	}

	/** The movements out of the lanes arriving at Node, by the lane they leave. */
	TMap<int32, TArray<const FDreamCityMovement*>> MovementsAt(const FDreamCityTraffic& Traffic, const int32 Node)
	{
		TMap<int32, TArray<const FDreamCityMovement*>> Out;
		for (const FDreamCityMovement& Movement : Traffic.Movements)
		{
			if (Movement.Node == Node)
			{
				Out.FindOrAdd(Movement.From).Add(&Movement);
			}
		}
		return Out;
	}

	int32 Count(const TArray<const FDreamCityMovement*>& Movements, const EDreamCityTurn Turn)
	{
		return Movements.FilterByPredicate([Turn](const FDreamCityMovement* Movement) { return Movement->Turn == Turn; }).Num();
	}

	bool Said(const FDreamCityLayout& Layout, const TCHAR* Code)
	{
		return Layout.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}
}

using namespace DreamCityTrafficTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficLanesTest, "DreamCity.Streets.Traffic.ALaneLiesWhereTheMarkingsDivideItsRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficLanesTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityTraffic& Traffic = Layout.Traffic;
	if (!TestTrue(TEXT("the streets have lanes"), Traffic.Lanes.Num() > 0))
	{
		return false;
	}
	int32 Avenues = 0;
	for (int32 Edge = 0; Edge < Layout.Network.SubEdges.Num(); ++Edge)
	{
		const FDreamCitySubEdge& Sub = Layout.Network.SubEdges[Edge];
		if (Sub.Class != FName(TEXT("Avenue")) || Layout.Streets.Roads[Edge].Carriageway.IsEmpty())
		{
			continue;
		}
		++Avenues;
		const TArray<const FDreamCityLane*> Lanes = [&]()
		{
			TArray<const FDreamCityLane*> Found;
			for (const FDreamCityLane& Lane : Traffic.Lanes)
			{
				if (Lane.SubEdge == Sub.Id)
				{
					Found.Add(&Lane);
				}
			}
			return Found;
		}();
		TestEqual(TEXT("an avenue has two lanes each way"), Lanes.Num(), 4);
		for (const FDreamCityLane* Lane : Lanes)
		{
			// (16 m less the 1 m median) over four lanes.
			TestTrue(FString::Printf(TEXT("a lane is a quarter of the carriageway beside the median (%.1f cm)"), Lane->Width), FMath::IsNearlyEqual(Lane->Width, 375.0f, 1.0f));
			const FVector2D Start = FVector2D(Layout.Network.Nodes[Sub.StartNode].Position);
			const bool bRunsForward = FVector2D::Distance(FVector2D(Lane->Points[0]), Start) < FVector2D::Distance(FVector2D(Lane->Points.Last()), Start);
			TestEqual(TEXT("it runs the way it says"), bRunsForward, Lane->bForward);
			TestTrue(TEXT("it leaves and reaches its road's nodes"), Lane->FromNode == (Lane->bForward ? Sub.StartNode : Sub.EndNode) && Lane->ToNode == (Lane->bForward ? Sub.EndNode : Sub.StartNode));
		}
		// Kept right, the forward lanes lie right of the centreline, ordinal 0 beside the median; a lane marking between them.
		for (const FDreamCityLane* Lane : Lanes)
		{
			const FVector Middle = Lane->Points[Lane->Points.Num() / 2];
			const TArray<FVector>& Centre = Sub.Points;
			FVector2D Direction = FVector2D(Centre.Last() - Centre[0]).GetSafeNormal();
			const FVector2D RightOf(-Direction.Y, Direction.X);
			const double Offset = FVector2D::DotProduct(FVector2D(Middle) - FVector2D(Centre[0]), RightOf);
			// Unreal's world: +Y is right of +X, the plane's left normal.
			const double Expected = (Lane->bForward ? 1.0 : -1.0) * (50.0 + 375.0 * (Lane->Ordinal + 0.5));
			TestTrue(FString::Printf(TEXT("%s lane %d lies %.0f cm right of the centreline (%.0f)"), Lane->bForward ? TEXT("forward") : TEXT("backward"), Lane->Ordinal, Expected, Offset),
				FMath::IsNearlyEqual(Offset, -Expected, 5.0) || FMath::IsNearlyEqual(Offset, Expected, 5.0));
			TestTrue(TEXT("on the side traffic keeps to"), (Offset > 0) == Lane->bForward);
		}
		const FDreamCityLane* const* Inner = Lanes.FindByPredicate([](const FDreamCityLane* Lane) { return Lane->bForward && Lane->Ordinal == 0; });
		const FDreamCityLane* const* Outer = Lanes.FindByPredicate([](const FDreamCityLane* Lane) { return Lane->bForward && Lane->Ordinal == 1; });
		if (TestTrue(TEXT("both forward lanes"), Inner && Outer))
		{
			// Of the lane markings, one each way, the one between them.
			// Halfway along, where the paint is: a straight lane is its two ends.
			const auto Halfway = [](const FDreamCityLane* Lane) { return (FVector2D(Lane->Points[0]) + FVector2D(Lane->Points.Last())) * 0.5; };
			const FVector2D Between = (Halfway(*Inner) + Halfway(*Outer)) * 0.5;
			double Nearest = TNumericLimits<double>::Max();
			for (const FDreamCityRoadMarking& Divider : Layout.Streets.Roads[Edge].Markings)
			{
				for (int32 Point = 1; Divider.Kind == EDreamCityRoadMarking::Lane && Point < Divider.Points.Num(); ++Point)
				{
					Nearest = FMath::Min(Nearest, FMath::PointDistToSegment(FVector(Between, 0.0), FVector(FVector2D(Divider.Points[Point - 1]), 0.0), FVector(FVector2D(Divider.Points[Point]), 0.0)));
				}
			}
			TestTrue(FString::Printf(TEXT("the marking runs between them (%.1f cm off)"), Nearest), Nearest < 5.0);
			TestTrue(TEXT("and they are beside each other"), (*Inner)->Right == Traffic.Lanes.IndexOfByPredicate([Outer](const FDreamCityLane& Lane) { return &Lane == *Outer; }));
		}
	}
	TestTrue(TEXT("the avenues were looked at"), Avenues >= 4);
	TestTrue(TEXT("lanes come in across the boundary and leave across it"), Traffic.Lanes.ContainsByPredicate([](const FDreamCityLane& Lane) { return Lane.bFromBoundary; })
		&& Traffic.Lanes.ContainsByPredicate([](const FDreamCityLane& Lane) { return Lane.bToBoundary; }));
	TestTrue(TEXT("traffic arriving at the crossing stops before its crossing"), Traffic.Lanes.ContainsByPredicate([](const FDreamCityLane& Lane) { return Lane.StopBack >= 400.0f; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficParkingTest, "DreamCity.Streets.Traffic.ParkingByTheKerbsNarrowsTheLanesAndHasItsSpots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficParkingTest::RunTest(const FString& Parameters)
{
	// The avenues with parking 2.5 m wide by each kerb.
	const FDreamCityLayout Layout = Lay(*this);
	FDreamCityLayout Parked;
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Cross.dct"), FString(CrossText).Replace(TEXT("DRIVE"), TEXT("")).Replace(TEXT("EXTRA"), TEXT(""))
			.Replace(TEXT("Median = 1m; Crossing = 4m; }"), TEXT("Median = 1m; Crossing = 4m; Parking = 2.5m; }")));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Cross.dct"), DreamCityTests::SmallSources(Files));
		Parked = DreamCity::BuildCity(City.Definition);
	}
	int32 Avenues = 0;
	for (int32 Edge = 0; Edge < Parked.Network.SubEdges.Num(); ++Edge)
	{
		if (Parked.Network.SubEdges[Edge].Class != FName(TEXT("Avenue")) || !Parked.Streets.Roads.IsValidIndex(Edge) || Parked.Streets.Roads[Edge].Lanes.IsEmpty())
		{
			continue;
		}
		++Avenues;
		const FDreamCityRoadSurface& Road = Parked.Streets.Roads[Edge];
		// 16 m less a metre of median and 2.5 m each side, four lanes: 2.5 m each.
		bool bNarrowed = true;
		for (const FDreamCityRoadLane& Lane : Road.Lanes)
		{
			bNarrowed &= FMath::IsNearlyEqual(Lane.Width, 250.0, 0.5);
		}
		TestTrue(FString::Printf(TEXT("avenue %d: its lanes make room for the parking"), Edge), bNarrowed);
		TestTrue(FString::Printf(TEXT("avenue %d: parking by both kerbs"), Edge), !Road.LeftParking.IsEmpty() && !Road.RightParking.IsEmpty());
		TestEqual(FString::Printf(TEXT("avenue %d: a line between it and the lanes on each side"), Edge),
			Road.Markings.FilterByPredicate([](const FDreamCityRoadMarking& Marking) { return Marking.Kind == EDreamCityRoadMarking::Parking; }).Num(), 2);
		if (!Road.RightParking.IsEmpty())
		{
			TestTrue(FString::Printf(TEXT("avenue %d: 2.5 m wide, by the kerb"), Edge), FMath::IsNearlyEqual(FVector::Dist2D(Road.RightParking.Left[0], Road.RightParking.Right[0]), 250.0, 0.5));
		}
	}
	TestTrue(TEXT("the avenues are there"), Avenues > 0);

	// Without parking, the lanes take the carriageway.
	for (int32 Edge = 0; Edge < Layout.Network.SubEdges.Num(); ++Edge)
	{
		if (Layout.Network.SubEdges[Edge].Class == FName(TEXT("Avenue")) && Layout.Streets.Roads.IsValidIndex(Edge) && !Layout.Streets.Roads[Edge].Lanes.IsEmpty())
		{
			TestTrue(TEXT("and with none, no strip"), Layout.Streets.Roads[Edge].LeftParking.IsEmpty() && Layout.Streets.Roads[Edge].RightParking.IsEmpty());
			break;
		}
	}

	// The spots: along the strips, 6 m apart, facing the way the lanes beside them run, each named once.
	const TArray<FDreamCityParkingSpot>& Spots = Parked.Traffic.Parking;
	if (!TestTrue(FString::Printf(TEXT("there are parking spots: %d"), Spots.Num()), Spots.Num() > 20))
	{
		return true;
	}
	TSet<FDreamCityId> Names;
	int32 Facing = 0;
	int32 OffTheStrip = 0;
	for (const FDreamCityParkingSpot& Spot : Spots)
	{
		Names.Add(Spot.Id);
		// The nearest lane runs the way the spot faces, a lane and a half's width in from the spot.
		double Nearest = TNumericLimits<double>::Max();
		FVector Way = FVector::ZeroVector;
		for (const FDreamCityLane& Lane : Parked.Traffic.Lanes)
		{
			for (int32 Index = 0; Index + 1 < Lane.Points.Num(); ++Index)
			{
				const FVector Closest = FMath::ClosestPointOnSegment(Spot.Location, Lane.Points[Index], Lane.Points[Index + 1]);
				if (FVector::Dist2D(Closest, Spot.Location) < Nearest)
				{
					Nearest = FVector::Dist2D(Closest, Spot.Location);
					Way = (Lane.Points[Index + 1] - Lane.Points[Index]).GetSafeNormal2D();
				}
			}
		}
		Facing += FVector::DotProduct(Way, Spot.Direction) > 0.95 ? 1 : 0;
		OffTheStrip += FMath::Abs(Nearest - (125.0 + 125.0)) > 5.0 ? 1 : 0;
		TestTrue(TEXT("each spot is a car's length and the strip's width"), Spot.Length == 600.0f && FMath::IsNearlyEqual(Spot.Width, 250.0f, 0.5f));
	}
	TestEqual(TEXT("each spot named once"), Names.Num(), Spots.Num());
	TestEqual(TEXT("facing the way the lanes beside it run"), Facing, Spots.Num());
	TestEqual(TEXT("in the middle of the strip"), OffTheStrip, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficMovementsTest, "DreamCity.Streets.Traffic.AtAJunctionEveryLaneGoesOnAndTheOuterAndInnerTurn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficMovementsTest::RunTest(const FString& Parameters)
{
	for (const bool bKeepRight : { true, false })
	{
		const FDreamCityLayout Layout = Lay(*this, bKeepRight ? TEXT("") : TEXT("Drive = Left;"));
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		const TCHAR* Side = bKeepRight ? TEXT("kept right") : TEXT("kept left");
		const EDreamCityTurn Kerb = bKeepRight ? EDreamCityTurn::Right : EDreamCityTurn::Left;
		const EDreamCityTurn Across = bKeepRight ? EDreamCityTurn::Left : EDreamCityTurn::Right;

		// The crossing of the avenues: four roads of two lanes in.
		const int32 Crossing = CrossingNode(Layout);
		const TMap<int32, TArray<const FDreamCityMovement*>> At = MovementsAt(Traffic, Crossing);
		TestEqual(FString::Printf(TEXT("%s: eight lanes come into the crossing and every one goes on"), Side), At.Num(), 8);
		for (const TPair<int32, TArray<const FDreamCityMovement*>>& From : At)
		{
			const FDreamCityLane& Lane = Traffic.Lanes[From.Key];
			TestEqual(FString::Printf(TEXT("%s: lane %d goes straight on"), Side, Lane.Ordinal), Count(From.Value, EDreamCityTurn::Straight), 1);
			TestEqual(FString::Printf(TEXT("%s: only the outer lane turns to the kerb's side"), Side), Count(From.Value, Kerb), Lane.Ordinal == 1 ? 1 : 0);
			TestEqual(FString::Printf(TEXT("%s: only the inner lane turns across"), Side), Count(From.Value, Across), Lane.Ordinal == 0 ? 1 : 0);
			for (const FDreamCityMovement* Movement : From.Value)
			{
				const FDreamCityLane& To = Traffic.Lanes[Movement->To];
				TestTrue(TEXT("onto a lane leaving the junction, of another road"), To.FromNode == Crossing && To.SubEdge != Lane.SubEdge);
				if (Movement->Turn != EDreamCityTurn::Straight)
				{
					TestEqual(TEXT("a turn keeps its side of the road: outer to outer, inner to inner"), To.Ordinal, Lane.Ordinal);
				}
				TestTrue(TEXT("and has a way through"), Traffic.PathOf(*Movement).Num() >= 2);
			}
		}

		// The T, where the stem meets the avenue from the side: nothing straight on, the one lane turns both ways.
		const int32 T = NodeNear(Layout, FVector2D(0.0, -10000.0));
		const TMap<int32, TArray<const FDreamCityMovement*>> AtT = MovementsAt(Traffic, T);
		const int32* StemLane = nullptr;
		for (const TPair<int32, TArray<const FDreamCityMovement*>>& From : AtT)
		{
			if (Layout.Network.SubEdges[Layout.Network.FindSubEdge(Traffic.Lanes[From.Key].SubEdge)].Class == FName(TEXT("Street")))
			{
				StemLane = &From.Key;
				TestTrue(FString::Printf(TEXT("%s: off the stem, a turn each way and nothing straight"), Side),
					Count(From.Value, EDreamCityTurn::Left) == 1 && Count(From.Value, EDreamCityTurn::Right) == 1 && Count(From.Value, EDreamCityTurn::Straight) == 0);
			}
		}
		TestNotNull(FString::Printf(TEXT("%s: the stem's lane comes into the T"), Side), StemLane);

		// The stub's dead end: the lane coming in turns back onto the lane going out.
		const int32 DeadEnd = NodeNear(Layout, FVector2D(-12000.0, 7000.0));
		const TMap<int32, TArray<const FDreamCityMovement*>> AtEnd = MovementsAt(Traffic, DeadEnd);
		TestTrue(FString::Printf(TEXT("%s: at the dead end the one lane in turns back"), Side), AtEnd.Num() == 1 && Count(AtEnd.CreateConstIterator()->Value, EDreamCityTurn::UTurn) == 1);

		// Every lane but those leaving the city goes on somewhere.
		TestFalse(FString::Printf(TEXT("%s: no lane leads nowhere"), Side), Said(Layout, TEXT("DCT5502")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficSaidTest, "DreamCity.Streets.Traffic.RoadsAFillLaidOneWayAndLanesLeadingNowhereAreSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficSaidTest::RunTest(const FString& Parameters)
{
	// A one-way road drawn by hand into a dead end: traffic on it has nowhere to go, and it is the hand's choice.
	const FDreamCityLayout DeadEnd = Lay(*this, TEXT(""), TEXT("Lane = line((60m, 0m), (60m, 60m), Class = Oneway);\n        class Oneway { Width = 5m; Sidewalk = 2m; Lanes = (1, 0); }"));
	TestTrue(TEXT("a one-way road into a dead end leads nowhere (DCT5502)"), Said(DeadEnd, TEXT("DCT5502")));
	TestFalse(TEXT("a one-way road drawn by hand is not said to be one way"), Said(DeadEnd, TEXT("DCT5501")));

	// A road of two lanes each way into a dead end: both lanes coming in turn back, each onto its own lane going out.
	const FDreamCityLayout Spur = Lay(*this, TEXT(""), TEXT("Spur = line((60m, 0m), (60m, 60m), Class = Avenue);"));
	const TMap<int32, TArray<const FDreamCityMovement*>> AtSpurEnd = MovementsAt(Spur.Traffic, NodeNear(Spur, FVector2D(6000.0, 6000.0)));
	TestEqual(TEXT("both lanes into a dead end turn back"), AtSpurEnd.Num(), 2);
	TSet<int32> TurnedOnto;
	for (const TPair<int32, TArray<const FDreamCityMovement*>>& From : AtSpurEnd)
	{
		for (const FDreamCityMovement* Movement : From.Value)
		{
			TestTrue(TEXT("turning back keeps the lane's place"), Movement->Turn == EDreamCityTurn::UTurn && Spur.Traffic.Lanes[Movement->To].Ordinal == Spur.Traffic.Lanes[From.Key].Ordinal);
			TurnedOnto.Add(Movement->To);
		}
	}
	TestEqual(TEXT("onto both lanes going out"), TurnedOnto.Num(), 2);
	TestFalse(TEXT("a dead end of a two-way road leads somewhere"), Said(Spur, TEXT("DCT5502")));

	// A grid a fill laid of one-way streets: said once for the class, naming the streets.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Grid.dct"), TEXT(R"DCT(city Grid(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));
    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
        class Lane { Width = 5m; Sidewalk = 1m; Lanes = 1; }
    }
    district All {
        Fill = grid(Cell = (60m, 40m), Class = Lane);
        Lots = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m);
    }
}
)DCT"));
	const FDreamCityCompiledCity Grid = DreamCity::Project::CompileCity(TEXT("Cities/Grid.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityLayout Laid = DreamCity::BuildCity(Grid.Definition);
	const TArray<FDreamCityDiagnostic> OneWay = Laid.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5501"); });
	if (TestEqual(TEXT("one-way streets a fill laid are said, once for their class (DCT5501)"), OneWay.Num(), 1))
	{
		TestTrue(TEXT("naming the class"), OneWay[0].Message.Contains(TEXT("class Lane")));
		TestTrue(TEXT("and the streets"), OneWay[0].Ids.Num() > 1 && OneWay[0].Severity == EDreamCityDiagnosticSeverity::Warning);
		TestTrue(TEXT("counting them"), OneWay[0].Message.StartsWith(FString::Printf(TEXT("%d roads"), OneWay[0].Ids.Num())));
	}
	TestFalse(TEXT("where their lanes lead nowhere is not said again"), Said(Laid, TEXT("DCT5502")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficWalkwaysTest, "DreamCity.Streets.Traffic.TheWalkwaysRunAlongTheSidewalksRoundTheCornersAndOverTheCrossings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficWalkwaysTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityTraffic& Traffic = Layout.Traffic;
	int32 Roads = 0;
	for (int32 Edge = 0; Edge < Layout.Network.SubEdges.Num(); ++Edge)
	{
		Roads += Layout.Network.ParentEdges[Layout.Network.SubEdges[Edge].ParentIndex].Kind == EDreamCityRoadKind::Road && !Layout.Streets.Roads[Edge].Carriageway.IsEmpty() ? 1 : 0;
	}
	const auto Of = [&Traffic](const EDreamCityWalkwayKind Kind) { return Traffic.Walkways.FilterByPredicate([Kind](const FDreamCityWalkway& Walk) { return Walk.Kind == Kind; }).Num(); };
	TestEqual(TEXT("a sidewalk each side of every road"), Of(EDreamCityWalkwayKind::Sidewalk), Roads * 2);
	TestTrue(FString::Printf(TEXT("crossings at the junctions (%d)"), Of(EDreamCityWalkwayKind::Crossing)), Of(EDreamCityWalkwayKind::Crossing) >= 4 + 3);

	// The crossing of the avenues: four corners, four crossings.
	const int32 Crossing = CrossingNode(Layout);
	int32 Corners = 0;
	int32 Crossings = 0;
	for (const FDreamCityWalkway& Walk : Traffic.Walkways)
	{
		const int32 Edge = Layout.Network.FindSubEdge(Walk.SubEdge);
		const FDreamCitySubEdge& Sub = Layout.Network.SubEdges[Edge];
		const bool bHere = Sub.StartNode == Crossing || Sub.EndNode == Crossing;
		if (Walk.Kind == EDreamCityWalkwayKind::Corner && bHere && FVector2D::Distance(FVector2D(Walk.Points[0]), FVector2D(Layout.Network.Nodes[Crossing].Position)) < 3000.0)
		{
			++Corners;
		}
		if (Walk.Kind == EDreamCityWalkwayKind::Crossing && bHere && FVector2D::Distance(FVector2D(Walk.Points[1]), FVector2D(Layout.Network.Nodes[Crossing].Position)) < 3000.0)
		{
			++Crossings;
		}
	}
	TestEqual(TEXT("the avenues' crossing has a corner between each two roads"), Corners, 4);
	TestEqual(TEXT("and a crossing over each road"), Crossings, 4);

	// All of one piece: from any walk node, every other can be reached.
	TArray<int32> Parent;
	Parent.SetNum(Traffic.WalkNodes.Num());
	for (int32 Node = 0; Node < Parent.Num(); ++Node)
	{
		Parent[Node] = Node;
	}
	const auto Root = [&Parent](int32 Node)
	{
		while (Parent[Node] != Node)
		{
			Node = Parent[Node] = Parent[Parent[Node]];
		}
		return Node;
	};
	for (const FDreamCityWalkway& Walk : Traffic.Walkways)
	{
		TestTrue(TEXT("a walkway joins two walk nodes, its ends on them"), Traffic.WalkNodes.IsValidIndex(Walk.Start) && Traffic.WalkNodes.IsValidIndex(Walk.End)
			&& Walk.Points[0].Equals(Traffic.WalkNodes[Walk.Start], 1.0) && Walk.Points.Last().Equals(Traffic.WalkNodes[Walk.End], 1.0) && Walk.Width > 0.0f);
		Parent[Root(Walk.Start)] = Root(Walk.End);
	}
	TSet<int32> Pieces;
	for (int32 Node = 0; Node < Parent.Num(); ++Node)
	{
		Pieces.Add(Root(Node));
	}
	TestEqual(TEXT("the walkways are of one piece"), Pieces.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficStableTest, "DreamCity.Streets.Traffic.ItComesOutTheSameAndKeepsItsNamesWhereItsRoadsDo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficStableTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout First = Lay(*this);
	const FDreamCityLayout Again = Lay(*this);
	bool bSame = First.Traffic.Lanes.Num() == Again.Traffic.Lanes.Num() && First.Traffic.Movements.Num() == Again.Traffic.Movements.Num()
		&& First.Traffic.Walkways.Num() == Again.Traffic.Walkways.Num();
	for (int32 Lane = 0; bSame && Lane < First.Traffic.Lanes.Num(); ++Lane)
	{
		bSame = First.Traffic.Lanes[Lane].Id == Again.Traffic.Lanes[Lane].Id && First.Traffic.Lanes[Lane].Points == Again.Traffic.Lanes[Lane].Points;
	}
	for (int32 Movement = 0; bSame && Movement < First.Traffic.Movements.Num(); ++Movement)
	{
		bSame = First.Traffic.Movements[Movement].Id == Again.Traffic.Movements[Movement].Id;
	}
	TestTrue(TEXT("laid out twice, the same to the bit"), bSame);
	TSet<FDreamCityId> Ids;
	for (const FDreamCityLane& Lane : First.Traffic.Lanes)
	{
		bool bAlready = false;
		Ids.Add(Lane.Id, &bAlready);
		TestFalse(TEXT("no two lanes share a name"), bAlready);
	}

	// A road added far from the avenues' crossing leaves the names of the lanes there.
	const FDreamCityLayout More = Lay(*this, TEXT(""), TEXT("Far = line((150m, 60m), (150m, 160m), Class = Street);"));
	const int32 Crossing = CrossingNode(First);
	int32 Kept = 0;
	int32 Looked = 0;
	for (const FDreamCityLane& Lane : First.Traffic.Lanes)
	{
		if (Lane.ToNode == Crossing)
		{
			++Looked;
			Kept += More.Traffic.FindLane(Lane.Id) != INDEX_NONE ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the lanes into the crossing keep their names (%d of %d)"), Kept, Looked), Looked == 8 && Kept == Looked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficBakedTest, "DreamCity.Streets.Traffic.ABakedCityKeepsItsTraffic",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficBakedTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Cross.dct"), FString(CrossText).Replace(TEXT("DRIVE"), TEXT("")).Replace(TEXT("EXTRA"), TEXT("")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Cross.dct"), DreamCityTests::SmallSources(Files));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("the asset has the lanes, the movements and the walkways"), Data->Traffic.Lanes.Num() == Built.Layout.Traffic.Lanes.Num()
		&& Data->Traffic.Movements.Num() == Built.Layout.Traffic.Movements.Num() && Data->Traffic.Walkways.Num() == Built.Layout.Traffic.Walkways.Num()
		&& Data->Traffic.Lanes.Num() > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
