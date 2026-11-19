// Copyright DreamMoon. All Rights Reserved.

// Lanes in a U: each leaves the block's quietest road, runs along it a depth in and comes back to it; a long road takes
// several, a deep block one off its far road too, and none crowds another; a shallow block takes a shallower lane; its
// identities survive a corner moving; a city fills its blocks with them; and their legs keep from a corner what the junction
// there and theirs ask of the road, so neither is merged into the other.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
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
	const double Keep = Ask + Lane;
	TestTrue(*FString::Printf(TEXT("the crossing and a lane ask %.1f m of an avenue, more than a lane's room and 2 m"), Keep / 100.0), Keep > (600.0 + 400.0) + (250.0 + 150.0) + 200.0);

	// Every leg on an avenue that far from the crossing, or farther; none merged into it.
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

#endif
