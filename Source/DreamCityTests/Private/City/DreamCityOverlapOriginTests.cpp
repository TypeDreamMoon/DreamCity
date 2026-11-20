// Copyright DreamMoon. All Rights Reserved.

// Where two roads that do not meet lie on each other (DCT5209), a city's build says where each came from: a patchwork's
// border on the street a patch's grid laid by it, and two avenues drawn by hand side by side. And what fills lay keeps off
// the roads it runs beside: an old town's organic lanes off the avenues drawn by hand round it, and a fill's roads off the
// street laid round a landmark's ground -- a grid's street that ran beside it, the ground cutting into the town's edge, and
// a patchwork's border that ran beside it, are laid so no more -- and off a freeway's landing, a dead end in their block.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityOverlapOriginTests
{
	/**
	 * An old town of lanes an organic fill lays between roads drawn by hand -- a curved ring, two avenues and a wavy street
	 * by the river -- which ended some of them in the West avenue's carriageway, and some on the faces of junctions they did
	 * not end at: the fill lays a lane along every border of its cells and drops some, and a corner of its cells within the
	 * room a lane needs beside an avenue left the lanes there ending a few metres off it.
	 */
	const TCHAR* const OldTown = TEXT(R"DCT(city OldTown(Seed = 2)
{
    Boundary = rect(Size = (1000m, 800m), Center = (0m, 0m));
    network {
        Inner = line((-500m, -60m), (-380m, 120m), (-200m, 230m), (0m, 265m), (200m, 230m), (380m, 120m), (500m, -60m), Class = Ring);
        West  = line((-470m, -400m), (-330m, -100m), (-150m, 400m), Class = Arterial);
        River = line((-500m, -250m), (-250m, -228m), (0m, -262m), (250m, -238m), (500m, -252m), Class = Local);
        East  = line((330m, -400m), (360m, 0m), (300m, 400m), Class = Arterial);
        class Ring     { Width = 20m; Sidewalk = 5m; Lanes = 4; Median = 3m; Priority = 4; Corner = 10m; Crossing = 4m; }
        class Arterial { Width = 18m; Sidewalk = 4m; Lanes = 4; Median = 2m; Priority = 3; Corner = 9m; Crossing = 4m; }
        class Local    { Width = 10m; Sidewalk = 3m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
        class Lane     { Width = 5m;  Sidewalk = 1.5m; Priority = 1; Corner = 3m; }
        pipeline {
            Fuse(MinAngle = 12deg);
            Realign(MinAngle = 35deg, Reach = 25m);
            JunctionRoom(Slack = 10cm);
            RemoveLeaves(Recursive = true);
        }
    }
    district OldTown {
        Fill    = organic(Spacing = 40m, Drop = 15%, Class = Lane);
        Lots    = subdivide(Frontage = 7m .. 12m, MaxDepth = 18m, MinArea = 50m2, Angle = 2deg);
    }
}
)DCT");

	/**
	 * A quarter laid out as a patchwork, its patches homes with a grid of their own, and an avenue drawn in from the south to
	 * end in it. A patch's grid lays its streets to its block's outline wherever its spacing falls, so where one ends a metre
	 * or two beside the corner a patchwork border makes with the town's edge or with another border, the border and the street
	 * lie on each other: on the town's edge no junctions are merged, and at the other corner the two are too near to be one.
	 */
	const TCHAR* const PatchTown = TEXT(R"DCT(city PatchTown(Seed = 3)
{
    Boundary = rect(Size = (600m, 600m), Center = (0m, 0m));
    network {
        Spur = line((40m, -300m), (40m, 80m), Class = Avenue);
        class Avenue    { Width = 14m; Sidewalk = 4m; Priority = 3; Corner = 7m; Crossing = 3m; }
        class Collector { Width = 12m; Sidewalk = 3m; Priority = 2; Corner = 7m; Crossing = 3m; }
        class Local     { Width = 8m;  Sidewalk = 2m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
    }
    district Quarter {
        Fill = patchwork(Size = 150m, Jitter = 0.5, Class = Collector);
        Lots = subdivide(Frontage = 14m .. 24m, MaxDepth = 30m, MinArea = 80m2);
        patch Homes {
            Fill = grid(Cell = (60m, 45m), Class = Local);
            Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 26m, MinArea = 60m2);
        }
    }
}
)DCT");

	/**
	 * A town's grid by an avenue drawn by hand, and a tower 30 m square with 10 m of setback, its middle 24 m in from the
	 * town's east edge, so its ground cuts into the edge: the grid lays a street round the tower's ground, and one of its own
	 * streets ran beside that on the tower's west side, nearer than the two need, while the block the ground cut into the
	 * edge of was taken for one with nothing in it.
	 */
	const TCHAR* const TowerTown = TEXT(R"DCT(city TowerTown(Seed = 4)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        Ave = line((0m, -200m), (0m, 200m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Priority = 3; Corner = 7m; Crossing = 3m; }
        class Local  { Width = 8m;  Sidewalk = 2m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
    }
    district Town {
        Fill = grid(Cell = (70m, 50m), Jitter = 0.05, Class = Local);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 26m, MinArea = 60m2);
    }
    landmark Tower {
        Footprint = rect(Size = (30m, 30m), Center = (176m, 26m));
        Height    = 100m;
        Setback   = 10m;
    }
}
)DCT");

	/** Two avenues drawn by hand 6 m apart, their carriageways 14 m wide: nothing a fill lays is there to leave out. */
	const TCHAR* const HandTown = TEXT(R"DCT(city HandTown(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        North = line((-150m, 3m), (150m, 3m), Class = Avenue);
        South = line((-150m, -3m), (150m, -3m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Priority = 3; Corner = 7m; Crossing = 3m; }
    }
}
)DCT");

	/** A quarter laid out as a patchwork of small patches, and a tower in it: some seeds lay a border beside the street round
	 *  the tower's ground, nearer than two of the patchwork's roads need. */
	const TCHAR* const RingTown = TEXT(R"DCT(city RingTown(Seed = {Seed})
{
    Boundary = rect(Size = (480m, 480m), Center = (0m, 0m));
    network {
        Ave = line((0m, -240m), (0m, 240m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Priority = 3; Corner = 7m; Crossing = 3m; }
        class Local  { Width = 8m;  Sidewalk = 2m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
    }
    district Quarter {
        Fill = patchwork(Size = 90m, Jitter = 0.5, Class = Local);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 26m, MinArea = 60m2);
    }
    landmark Tower {
        Footprint = rect(Size = (24m, 24m), Center = (120m, 20m));
        Height    = 80m;
        Setback   = 10m;
    }
}
)DCT");

	/**
	 * A freeway that comes down at the town's west edge and runs 40 m on the ground before it rises over the town, and comes
	 * down again 40 m short of its east edge: its two landings lead nowhere on the ground, dead ends in the block a patchwork
	 * lays in. Some seeds ended a border on a landing -- a junction on a road no street meets -- or beside it on the town's edge.
	 */
	const TCHAR* const LandingTown = TEXT(R"DCT(city LandingTown(Seed = {Seed})
{
    Boundary = rect(Size = (600m, 400m), Center = (300m, 0m));
    network {
        LandW = line((0m, 0m), (40m, 0m), Class = Freeway);
        Over  = line((40m, 0m, 0m), (150m, 0m, 10m), (450m, 0m, 10m), (560m, 0m, 0m), Class = Freeway, Level = 1);
        LandE = line((560m, 0m), (600m, 0m), Class = Freeway);
        class Freeway { Width = 22m; Sidewalk = 0m; Lanes = (3, 3); Median = 2m; Priority = 5; Access = Controlled; Speed = 100; Piers = 30m; Clearance = 12m; }
        class Local   { Width = 8m;  Sidewalk = 2m; Priority = 1; Corner = 4.5m; Crossing = 2.5m; }
    }
    district Town {
        Fill = patchwork(Size = 200m, Jitter = 0.4, Class = Local, Room = true);
        patch Low { Where = block.y < 0m; Fill = grid(Cell = (70m, 50m), Class = Local); }
        patch High { Fill = grid(Cell = (80m, 60m), Class = Local); }
    }
}
)DCT");

	/** The DCT5209 a town's build says. */
	TArray<FString> OverlapsOf(FAutomationTestBase& Test, const FString& Name, const FString& Text)
	{
		TArray<FString> Messages;
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		if (!Test.TestFalse(FString::Printf(TEXT("%s compiles"), *Name), Compiled.HasErrors()))
		{
			return Messages;
		}
		for (const FDreamCityDiagnostic& Diagnostic : DreamCity::BuildCity(Compiled.City).Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5209"))
			{
				Messages.Add(Diagnostic.Message);
				Test.AddInfo(FString::Printf(TEXT("%s: %s"), *Name, *Diagnostic.Message));
			}
		}
		return Messages;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverlapOriginTest, "DreamCity.City.ARoadLyingOnAnotherIsSaidWhereItCameFrom",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverlapOriginTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityOverlapOriginTests;
	// Each road a DCT5209 names is said where it came from: in the patch town a border of the district's patchwork and a
	// street its homes patch's grid laid, and a junction's roads; in the hand town the two avenues, each by its name and the
	// line it is drawn on.
	const TArray<FString> Hand = OverlapsOf(*this, TEXT("the hand town"), HandTown);
	const TArray<FString> Patch = OverlapsOf(*this, TEXT("the patch town"), PatchTown);
	const auto Any = [](const TArray<FString>& Messages, const TArray<const TCHAR*>& Parts)
	{
		return Messages.ContainsByPredicate([&Parts](const FString& Message)
		{
			return !Parts.ContainsByPredicate([&Message](const TCHAR* Part) { return !Message.Contains(Part); });
		});
	};
	TestTrue(TEXT("the patchwork's border, and the homes patch's grid street"), Any(Patch, { TEXT("a road of class Collector laid by district Quarter's patchwork fill"),
		TEXT("a road of class Local laid by patch Homes of Quarter's grid fill") }));
	TestTrue(TEXT("a junction's roads, the patch town's among them"), Any(Patch, { TEXT(" The junction's roads: "), TEXT("laid by district Quarter's patchwork fill") }));
	TestTrue(TEXT("the two avenues, each drawn on its line"), Any(Hand, { TEXT("a road of class Avenue drawn as North (line 5)"),
		TEXT("a road of class Avenue drawn as South (line 6)") }));
	TArray<FString> Every = Hand;
	Every.Append(Patch);
	TestTrue(TEXT("each town says some"), !Hand.IsEmpty() && !Patch.IsEmpty());
	for (const FString& Message : Every)
	{
		TestTrue(FString::Printf(TEXT("where both came from: %s"), *Message), (Message.Contains(TEXT(" The one is ")) && Message.Contains(TEXT("; the other is ")))
			|| (Message.Contains(TEXT(" The road is ")) && Message.Contains(TEXT(" The junction's roads: "))));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeepOffTheRingTest, "DreamCity.City.AFillsRoadsKeepOffTheStreetRoundALandmarksGround",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeepOffTheRingTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityOverlapOriginTests;
	// The tower town's grid keeps off the street round the tower's ground, which cuts into the town's edge; and a patchwork's
	// borders keep off the one round a tower in it, seed after seed: none lies on it, nor on a junction of it, but where it
	// meets it.
	TestEqual(TEXT("the tower town says none"), OverlapsOf(*this, TEXT("the tower town"), TowerTown).Num(), 0);
	int32 Beside = 0;
	for (int32 Seed = 1; Seed <= 12; ++Seed)
	{
		for (const FString& Message : OverlapsOf(*this, FString::Printf(TEXT("the ring town, seed %d"), Seed), FString(RingTown).Replace(TEXT("{Seed}"), *FString::FromInt(Seed))))
		{
			Beside += Message.Contains(TEXT("along landmark Tower's ground")) ? 1 : 0;
		}
	}
	TestEqual(TEXT("no road of the ring town lies on the street round the tower's ground"), Beside, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOldTownRoomTest, "DreamCity.City.AnOldTownsLanesKeepTheRoomTheyNeedBesideItsAvenues",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOldTownRoomTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityOverlapOriginTests;
	// The old town's lanes keep the room a lane needs beside the avenues, the ring and the riverside street round them: none
	// ends in the West avenue's carriageway, nor lies on a junction's face there, as nine did. Four are left, all by the East
	// avenue: two lanes a corner of their cells was left 7 m off it, carried on, cross at the corner, and what they cross round
	// is taken away, leaving them ending there -- held at no more, to come down.
	const TArray<FString> Said = OverlapsOf(*this, TEXT("the old town"), OldTown);
	TestTrue(FString::Printf(TEXT("the old town says no more than four (%d)"), Said.Num()), Said.Num() <= 4);
	TestFalse(TEXT("none by the West avenue"), Said.ContainsByPredicate([](const FString& Message) { return Message.Contains(TEXT("drawn as West")); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLandingTest, "DreamCity.City.AFillsRoadsKeepOffAFreewaysLandingInTheirBlock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLandingTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityOverlapOriginTests;
	// The landing town's freeway comes down to the ground for 40 m at each edge, where no other road meets it: the patchwork
	// and its patches' grids keep clear of each landing as of the ramp it carries on, seed after seed. No road they lay comes
	// within the freeway's half width and a street's of a landing's middle -- none meets one, nor lies on it.
	const TArray<TPair<FVector2D, FVector2D>> Landings = { { FVector2D(0, 0), FVector2D(4000, 0) }, { FVector2D(56000, 0), FVector2D(60000, 0) } };
	constexpr double Reach = 1100.0 + 600.0;
	int32 Within = 0;
	int32 Laid = 0;
	for (int32 Seed = 1; Seed <= 6; ++Seed)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(FString(LandingTown).Replace(TEXT("{Seed}"), *FString::FromInt(Seed)));
		if (!TestFalse(FString::Printf(TEXT("seed %d compiles"), Seed), Compiled.HasErrors()))
		{
			return true;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(Compiled.City);
		for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
		{
			const bool bByFill = Layout.Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && !Layout.Network.ParentEdges[Edge.ParentIndex].Source.IsValid()
				&& Layout.Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road;
			if (!bByFill)
			{
				continue;
			}
			++Laid;
			bool bNear = false;
			for (int32 Index = 1; Index < Edge.Points.Num() && !bNear; ++Index)
			{
				const FVector2D A(Edge.Points[Index - 1]);
				const FVector2D B(Edge.Points[Index]);
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 100.0));
				for (int32 Step = 0; Step <= Steps && !bNear; ++Step)
				{
					const FVector2D Point = FMath::Lerp(A, B, double(Step) / Steps);
					for (const TPair<FVector2D, FVector2D>& Landing : Landings)
					{
						const FVector2D On = FMath::ClosestPointOnSegment2D(Point, Landing.Key, Landing.Value);
						bNear |= FVector2D::Distance(On, Point) < Reach;
					}
				}
			}
			if (bNear)
			{
				++Within;
				AddInfo(FString::Printf(TEXT("seed %d: %s comes within %.0f m of a landing"), Seed, *Edge.Id.ToString(), Reach / 100.0));
			}
		}
	}
	TestTrue(TEXT("the fills lay roads"), Laid > 0);
	TestEqual(TEXT("no road a fill lays comes near a landing"), Within, 0);
	return true;
}

#endif
