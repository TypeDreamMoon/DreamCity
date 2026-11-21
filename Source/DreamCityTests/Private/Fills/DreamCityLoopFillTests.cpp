// Copyright DreamMoon. All Rights Reserved.

// Lanes in a U: each leaves the block's quietest road, runs along it a depth in and comes back to it; a long road takes
// several, a deep block one off its far road too, and none crowds another; a shallow block takes a shallower lane; its
// identities survive a corner moving; a city fills its blocks with them; and their legs keep from a corner, and from a
// junction along their road, what the junction there and theirs ask of the road and a straight between the two, so neither
// is merged into the other nor the two overlap.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityStreets.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLoopFillTests
{
	/** A block W by H m from the origin, counter-clockwise, its south road a quiet one reaching 6 m out and the rest 15 m. */
	FDreamCityFillFrame Block(const double W, const double H, const FVector2D& NorthEastMoved = FVector2D::ZeroVector)
	{
		FDreamCityFillFrame Frame;
		Frame.District = FDreamCityId(EDreamCityIdKind::District, 0xD157);
		Frame.Face = FDreamCityId(EDreamCityIdKind::Face, 0xFACE);
		const FVector2D A(0, 0);
		const FVector2D B(W * 100.0, 0);
		const FVector2D C = FVector2D(W * 100.0, H * 100.0) + NorthEastMoved;
		const FVector2D D(0, H * 100.0);
		Frame.Polygon = { A, B, C, D };
		Frame.Anchor = A;
		Frame.Streets = { { { A, B }, 600.0 }, { { B, C }, 1500.0 }, { { C, D }, 1500.0 }, { { D, A }, 1500.0 } };
		Frame.Room = 1500.0 + 400.0;
		return Frame;
	}

	FDreamCityLoopSettings Lanes()
	{
		FDreamCityLoopSettings Settings;
		Settings.Depth = 3000.0;
		Settings.Span = 12000.0;
		Settings.MinSpan = 3000.0;
		Settings.Radius = 600.0;
		Settings.Class = TEXT("Lane");
		return Settings;
	}

	/** How far in from the south road a lane runs at most. */
	double DeepestY(const FDreamCityFillRoad& Road)
	{
		double Deepest = TNumericLimits<double>::Lowest();
		for (const FVector2D& Point : Road.Points)
		{
			Deepest = FMath::Max(Deepest, Point.Y);
		}
		return Deepest;
	}

	bool EndsOn(const FDreamCityFillRoad& Road, const double Y)
	{
		return Road.Points.Num() >= 2 && FMath::Abs(Road.Points[0].Y - Y) < 1.0 && FMath::Abs(Road.Points.Last().Y - Y) < 1.0;
	}
}

using namespace DreamCityLoopFillTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoopFillTest, "DreamCity.Fills.Loop.ALaneInAULeavesTheQuietestRoadAndComesBackToIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoopFillTest::RunTest(const FString& Parameters)
{
	// 120 by 60 m: one lane off the quiet south road, 30 m in, both its legs on that road.
	const FDreamCityFillResult One = FillLoop(Block(120, 60), Lanes());
	if (!TestEqual(TEXT("a 120 by 60 m block takes one lane"), One.Roads.Num(), 1))
	{
		return false;
	}
	const FDreamCityFillRoad& Lane = One.Roads[0];
	TestTrue(TEXT("off the south road and back to it"), EndsOn(Lane, 0.0));
	TestTrue(FString::Printf(TEXT("30 m in (%.0f cm)"), DeepestY(Lane)), FMath::Abs(DeepestY(Lane) - 3000.0) < 1.0);
	TestEqual(TEXT("of the fill's class"), Lane.Class, FName(TEXT("Lane")));
	const double West = FMath::Min(Lane.Points[0].X, Lane.Points.Last().X);
	const double East = FMath::Max(Lane.Points[0].X, Lane.Points.Last().X);
	TestTrue(FString::Printf(TEXT("its legs a road's room and more from the corners (%.0f, %.0f)"), West, East), West >= 1900.0 && East <= 12000.0 - 1900.0);
	TestTrue(TEXT("its turns rounded"), Lane.Points.Num() > 6);

	// The same block gives the same lane; a corner across the block moved keeps its identity.
	const FDreamCityFillResult Again = FillLoop(Block(120, 60), Lanes());
	TestTrue(TEXT("the same block, the same lane"), Again.Roads.Num() == 1 && Again.Roads[0].ParentEdge == Lane.ParentEdge && Again.Roads[0].Points == Lane.Points);
	const FDreamCityFillResult Moved = FillLoop(Block(120, 60, FVector2D(500.0, 400.0)), Lanes());
	TestTrue(TEXT("a corner moved keeps its identity"), Moved.Roads.Num() == 1 && Moved.Roads[0].ParentEdge == Lane.ParentEdge);

	// 300 m long: two lanes side by side along it, a depth apart.
	const FDreamCityFillResult Long = FillLoop(Block(300, 60), Lanes());
	TestEqual(TEXT("a 300 m road takes two lanes"), Long.Roads.Num(), 2);
	if (Long.Roads.Num() == 2)
	{
		TestTrue(TEXT("both off the south road"), EndsOn(Long.Roads[0], 0.0) && EndsOn(Long.Roads[1], 0.0));
		TestNotEqual(TEXT("each its own"), Long.Roads[0].ParentEdge, Long.Roads[1].ParentEdge);
	}

	// 140 m deep: one off the north road too; none off the west or east, which would crowd them.
	const FDreamCityFillResult Deep = FillLoop(Block(120, 140), Lanes());
	TestEqual(TEXT("a deep block takes a lane off each long road"), Deep.Roads.Num(), 2);
	if (Deep.Roads.Num() == 2)
	{
		const bool bSouth = EndsOn(Deep.Roads[0], 0.0) || EndsOn(Deep.Roads[1], 0.0);
		const bool bNorth = EndsOn(Deep.Roads[0], 14000.0) || EndsOn(Deep.Roads[1], 14000.0);
		TestTrue(TEXT("one off the south road, one off the north"), bSouth && bNorth);
	}

	// 45 m deep: shallower than asked, but still a lane; 25 m deep, none.
	const FDreamCityFillResult Shallow = FillLoop(Block(120, 45), Lanes());
	TestTrue(TEXT("a shallow block takes a shallower lane"), Shallow.Roads.Num() == 1 && DeepestY(Shallow.Roads[0]) < 3000.0 && DeepestY(Shallow.Roads[0]) >= 1500.0);
	TestEqual(TEXT("too shallow, none"), FillLoop(Block(120, 25), Lanes()).Roads.Num(), 0);

	// A road too short for one: none.
	TestEqual(TEXT("a 60 by 60 m block takes none"), FillLoop(Block(60, 60), Lanes()).Roads.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoopCityTest, "DreamCity.Fills.Loop.ACityFillsItsBlocksWithLanesInAU",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoopCityTest::RunTest(const FString& Parameters)
{
	const TCHAR* Source = TEXT(R"DCT(
city Loops(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));
    network {
        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);
        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; }
        class Lane   { Width = 5m; Sidewalk = 1.5m; }
    }
    district All { Fill = loop(Depth = 30m, Span = 120m, MinSpan = 40m, Radius = 6m, Class = Lane); }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (Compiled.HasErrors())
	{
		return false;
	}
	const FDreamCityLoopSettings& Settings = Compiled.City.Districts[0].Fill.Loop;
	TestTrue(TEXT("loop() read"), Compiled.City.Districts[0].Fill.Kind == EDreamCityFillKind::Loop && Settings.Depth == 3000.0 && Settings.Span == 12000.0
		&& Settings.MinSpan == 4000.0 && Settings.Radius == 600.0 && Settings.Class == TEXT("Lane"));
	const FDreamCityLayout Laid = DreamCity::BuildCity(Compiled.City);
	TestTrue(FString::Printf(TEXT("each of the four blocks a lane or more (%d)"), Laid.Filled.Num()), Laid.Filled.Num() >= 4);
	TSet<FDreamCityId> LaneIds;
	for (const FDreamCityKeptStreet& Street : Laid.Filled)
	{
		LaneIds.Add(Street.Id);
	}
	int32 OnLanes = 0;
	for (const FDreamCityLot& Lot : Laid.Lots)
	{
		OnLanes += LaneIds.Contains(Lot.FrontageEdge) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("homes face the lanes (%d of %d lots)"), OnLanes, Laid.Lots.Num()), OnLanes > 4);

	// As an Infill it is read too; a MinSpan longer than the Span is not.
	const FString AsInfill = FString(Source).Replace(TEXT("Fill = loop(Depth = 30m, Span = 120m, MinSpan = 40m, Radius = 6m, Class = Lane);"),
		TEXT("Fill = grid(Cell = (200m, 150m), Class = Avenue); Infill = loop(Class = Lane);"));
	TestFalse(TEXT("an Infill of lanes in a U"), DreamCity::Dct::Compile(AsInfill).HasErrors());
	const FString Wrong = FString(Source).Replace(TEXT("MinSpan = 40m"), TEXT("MinSpan = 200m"));
	const FDreamCityDctResult Refused = DreamCity::Dct::Compile(Wrong);
	TestTrue(TEXT("a MinSpan longer than the Span is refused"), Refused.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == TEXT("DCT2006") && Each.Message.Contains(TEXT("MinSpan"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoopCornerTest, "DreamCity.Fills.Loop.ALanesLegsKeepFromACornerWhatItsJunctionAndTheirsAsk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoopCornerTest::RunTest(const FString& Parameters)
{
	// Two avenues crossing, a block of lanes in a U in each quarter: the crossing asks more of each avenue than a lane's room
	// and 2 m, and a leg laid that near it would be merged into it, its lane dragged across the corner.
	const TCHAR* Source = TEXT(R"DCT(
city Corners(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));
    network {
        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);
        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; }
        class Lane   { Width = 5m; Sidewalk = 1.5m; }
    }
    district All { Fill = loop(Depth = 30m, Span = 120m, MinSpan = 40m, Radius = 6m, Class = Lane); }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(Compiled.City);
	FDreamCityStreetSettings Streets;
	for (const FDreamCityRoadClass& Class : Compiled.City.Classes)
	{
		Streets.Classes.Add(Class.Name, Class.Street);
	}
	const FVector2D Middle(20000.0, 15000.0);
	const int32 Crossing = Laid.Network.Nodes.IndexOfByPredicate([&Middle](const FDreamCityNode& Node) { return FVector2D::Distance(FVector2D(Node.Position), Middle) < 1.0; });
	if (!TestTrue(TEXT("the avenues cross"), Crossing != INDEX_NONE))
	{
		return false;
	}
	double Ask = 0;
	for (const TPair<int32, double>& Each : DreamCity::JunctionAsks(Laid.Network, Streets, Crossing))
	{
		Ask = FMath::Max(Ask, Each.Value);
	}
	const double Lane = DreamCity::JunctionNeed(Streets, { TEXT("Avenue"), 1200.0, 400.0 }, FVector2D(1.0, 0.0), { TEXT("Lane"), 500.0, 150.0 }, FVector2D(0.0, 1.0));
	const double Straight = 2.0 * FDreamCityRoadSurfaceInput().MarkingGap;
	const double Keep = Ask + Lane + Straight;
	TestTrue(*FString::Printf(TEXT("the crossing and a lane ask %.1f m of an avenue, more than a lane's room and 2 m"), (Ask + Lane) / 100.0), Ask + Lane > (600.0 + 400.0) + (250.0 + 150.0) + 200.0);

	// Every leg on an avenue that far from the crossing and a straight besides, the gap a stop line stands back from the
	// crossing at each of the two junctions, or farther; none merged into it.
	double Nearest = TNumericLimits<double>::Max();
	for (const FDreamCityKeptStreet& Street : Laid.Filled)
	{
		for (const FVector2D& End : { Street.Points[0], Street.Points.Last() })
		{
			if (FMath::Abs(End.Y - Middle.Y) < 50.0 || FMath::Abs(End.X - Middle.X) < 50.0)
			{
				Nearest = FMath::Min(Nearest, FVector2D::Distance(End, Middle));
			}
		}
	}
	TestTrue(*FString::Printf(TEXT("the nearest leg %.1f m from the crossing"), Nearest / 100.0), Nearest >= Keep - 1.0);
	TestEqual(TEXT("the crossing, the avenues' alone"), Laid.Network.Nodes[Crossing].Links.Num(), 4);
	TestFalse(TEXT("no road lies on another (DCT5209)"), Laid.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5209"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoopMergedCornerTest, "DreamCity.Fills.Loop.ALanesLegsKeepWhatACornerAsksOnceItsJunctionsAreMerged",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoopMergedCornerTest::RunTest(const FString& Parameters)
{
	// Two avenues crossing, and a local leaving one of them 17 m from the crossing and bending 6 m along: the two junctions lie
	// nearer each other than they ask of the avenue, and once the city is laid they are merged into one, the local's end dragged to
	// it and its first stretch turned, a junction that asks far more of the local than its own did. A block of lanes in a U keeps
	// from such a corner what the merged junction will ask of the road, from where it will stand, not what the small one asks
	// before the merge -- else the merged one reaches past the first lane's junction, too many roads to be merged with it
	// (DCT5207, as in a town's homes). Here the city is laid with the corner merged, its lanes laid, and no junctions left
	// overlapping.
	const TCHAR* Source = TEXT(R"DCT(
city Merging(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));
    network {
        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);
        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);
        Side  = line((200m, 133m), (205.3m, 135.8m), (410m, 60m), Class = Local);
        class Avenue { Width = 12m; Sidewalk = 4m; }
        class Local  { Width = 8m; Sidewalk = 2m; }
        class Lane   { Width = 5m; Sidewalk = 1.5m; }
    }
    district All { Fill = loop(Depth = 30m, Span = 120m, MinSpan = 40m, Radius = 6m, Class = Lane); }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(Compiled.City);
	// The crossing and the local's junction are one now, the avenues and the local meeting there.
	const FVector2D Crossing(20000.0, 15000.0);
	const int32 Merged = Laid.Network.Nodes.IndexOfByPredicate([&Crossing](const FDreamCityNode& Node)
	{
		return FVector2D::Distance(FVector2D(Node.Position), Crossing) < 1700.0 && Node.Links.Num() >= 5;
	});
	TestTrue(TEXT("the crossing and the local's junction are merged, the avenues and the local meeting there"), Merged != INDEX_NONE);
	TestTrue(TEXT("lanes are laid"), !Laid.Filled.IsEmpty());
	TestFalse(TEXT("no junctions overlap unmerged (DCT5207)"), Laid.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5207"); }));
	TestFalse(TEXT("nor does any road's (DCT5201)"), Laid.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5201"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoopAlongTest, "DreamCity.Fills.Loop.ALanesLegsKeepOffAJunctionAlongTheirRoadAsOffACorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoopAlongTest::RunTest(const FString& Parameters)
{
	// 200 by 60 m, its quiet south road two, a junction between them 100 m along -- a T whose third road leaves south, away
	// from the block -- that each keeps 22 m from: the two lanes along it keep their legs that far from it too, drawn back
	// toward their other legs, and are laid all the same.
	FDreamCityFillFrame Frame = Block(200, 60);
	const FVector2D Middle(10000.0, 0.0);
	Frame.Polygon.Insert(Middle, 1);
	Frame.Streets[0] = { { FVector2D(0, 0), Middle }, 600.0 };
	Frame.Streets.Insert({ { Middle, FVector2D(20000.0, 0) }, 600.0 }, 1);
	Frame.Streets[0].EndKeep = 2200.0;
	Frame.Streets[1].StartKeep = 2200.0;
	const FDreamCityFillResult Lanes2 = FillLoop(Frame, Lanes());
	if (!TestEqual(TEXT("the south road takes two lanes"), Lanes2.Roads.Num(), 2))
	{
		return false;
	}
	double Nearest = TNumericLimits<double>::Max();
	for (const FDreamCityFillRoad& Lane : Lanes2.Roads)
	{
		TestTrue(TEXT("off the south road and back to it"), EndsOn(Lane, 0.0));
		Nearest = FMath::Min3(Nearest, FVector2D::Distance(Lane.Points[0], Middle), FVector2D::Distance(Lane.Points.Last(), Middle));
	}
	TestTrue(*FString::Printf(TEXT("the nearest leg %.1f m from the junction, 22 m or more"), Nearest / 100.0), Nearest >= 2200.0 - 1.0);

	// Where the roads say nothing of it, the lanes are as they were.
	FDreamCityFillFrame Unsaid = Frame;
	Unsaid.Streets[0].EndKeep = -1;
	Unsaid.Streets[1].StartKeep = -1;
	FDreamCityFillFrame Whole = Block(200, 60);
	const FDreamCityFillResult Plain = FillLoop(Unsaid, Lanes());
	const FDreamCityFillResult Before = FillLoop(Whole, Lanes());
	const auto Same = [](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B)
	{
		if (A.Points.Num() != B.Points.Num())
		{
			return false;
		}
		for (int32 Point = 0; Point < A.Points.Num(); ++Point)
		{
			if (FVector2D::Distance(A.Points[Point], B.Points[Point]) > 0.01)
			{
				return false;
			}
		}
		return true;
	};
	TestTrue(TEXT("said nothing, laid as along one road"), Plain.Roads.Num() == 2 && Before.Roads.Num() == 2 && Same(Plain.Roads[0], Before.Roads[0]) && Same(Plain.Roads[1], Before.Roads[1]));
	double Unkept = TNumericLimits<double>::Max();
	for (const FDreamCityFillRoad& Lane : Plain.Roads)
	{
		Unkept = FMath::Min3(Unkept, FVector2D::Distance(Lane.Points[0], Middle), FVector2D::Distance(Lane.Points.Last(), Middle));
	}
	TestTrue(*FString::Printf(TEXT("and a leg %.1f m from the junction, nearer than it keeps"), Unkept / 100.0), Unkept < 2200.0 - 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLoopStraightTest, "DreamCity.Fills.Loop.ALanesLegsLeaveAStraightToEachJunctionOnTheirRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLoopStraightTest::RunTest(const FString& Parameters)
{
	// A grid of locals, merged here and there, and lanes in a U off each block's quietest road, as a district of homes lays them.
	// A leg kept from a corner by what the two junctions ask alone met the corner's junction across a road that was all
	// junction, and a hair more of either than asked overlapped them (DCT5201); one by a junction along its road, kept from
	// nothing, was merged into it, the road there dragged askew and the next corner asking the more for it. Every local a leg
	// ends on leaves a straight between the two junctions at its ends, the gap a stop line stands back from the crossing at
	// each, and no road says its junctions overlap.
	const TCHAR* Source = TEXT(R"DCT(
city Homes(Seed = 11)
{
    Boundary = rect(Size = (900m, 700m), Center = (0m, 0m));
    network {
        class Local { Width = 10m; Sidewalk = 3m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; Control = Stop; }
        class Lane  { Width = 5m;  Sidewalk = 1.5m; Priority = 1; Corner = 3m; Control = Stop; }
    }
    district Residential {
        Fill   = grid(Cell = (80m, 55m), Jitter = 0.15, Merge = 10%, Class = Local);
        Infill = loop(Depth = 30m, Span = 90m, Class = Lane);
    }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(Compiled.City);
	const int32 Overlapping = Laid.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5201"); }).Num();
	TestEqual(TEXT("no road's junctions overlap (DCT5201)"), Overlapping, 0);
	const auto HasLane = [&Laid](const int32 Node)
	{
		return Laid.Network.Nodes[Node].Links.ContainsByPredicate([&Laid](const FDreamCityNodeLink& Link) { return Laid.Network.SubEdges[Link.SubEdge].Class == TEXT("Lane"); });
	};
	const double Straight = 2.0 * FDreamCityRoadSurfaceInput().MarkingGap;
	int32 Legs = 0;
	int32 Short = 0;
	double Least = TNumericLimits<double>::Max();
	for (int32 SubEdge = 0; SubEdge < Laid.Network.SubEdges.Num() && SubEdge < Laid.Streets.Spare.Num(); ++SubEdge)
	{
		const FDreamCitySubEdge& Edge = Laid.Network.SubEdges[SubEdge];
		if (Edge.Class != TEXT("Local") || Edge.StartNode == Edge.EndNode || (!HasLane(Edge.StartNode) && !HasLane(Edge.EndNode)))
		{
			continue;
		}
		++Legs;
		Least = FMath::Min(Least, Laid.Streets.Spare[SubEdge]);
		if (Laid.Streets.Spare[SubEdge] < Straight - 1.0)
		{
			++Short;
			AddInfo(FString::Printf(TEXT("%.2f m clear between (%.1f, %.1f) and (%.1f, %.1f)"), Laid.Streets.Spare[SubEdge] / 100.0, Laid.Network.Nodes[Edge.StartNode].Position.X / 100.0,
				Laid.Network.Nodes[Edge.StartNode].Position.Y / 100.0, Laid.Network.Nodes[Edge.EndNode].Position.X / 100.0, Laid.Network.Nodes[Edge.EndNode].Position.Y / 100.0));
		}
	}
	AddInfo(FString::Printf(TEXT("%d locals a leg ends on; the least clear of the junctions at their ends: %.2f m"), Legs, Least / 100.0));
	TestTrue(TEXT("the lanes have legs on the locals"), Legs > 0);
	TestEqual(*FString::Printf(TEXT("each keeps a straight of %.0f m between them"), Straight / 100.0), Short, 0);
	return true;
}

#endif
