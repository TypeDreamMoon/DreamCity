// Copyright DreamMoon. All Rights Reserved.

// Where two roads that do not meet lie on each other (DCT5209), a city's build says where each came from: three towns made
// to lay a fill's road on another's -- an old town's organic lanes on an avenue drawn by hand, a patchwork's border on the
// street a patch's grid laid by it, and a grid's street on the one laid round a tower.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityOverlapOriginTests
{
	/**
	 * An old town of lanes an organic fill lays between roads drawn by hand -- a curved ring, two avenues and a wavy street
	 * by the river -- which ends some of them in the West avenue's carriageway, and some on the faces of junctions they do
	 * not end at: the fill lays a lane along every border of its cells and drops some, and a lane's end left so near the
	 * avenue is no junction.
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
	 * town's east edge: the grid lays a street round the tower's ground, and one of its own streets runs beside that on the
	 * tower's west side, nearer than the two need -- the grid keeps its streets off the tower's ground, not off the street
	 * laid round it.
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
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverlapOriginTest, "DreamCity.City.ARoadLyingOnAnotherIsSaidWhereItCameFrom",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverlapOriginTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityOverlapOriginTests;
	// Each road a DCT5209 names is said where it came from: in the old town the West avenue, drawn on its sixth line, and a
	// lane its organic fill ended in it, and a junction's roads; in the patch town a border of the district's patchwork and a
	// street its homes patch's grid laid; in the tower town a street of the grid and the one laid along the tower's ground.
	const auto Said = [this](const TCHAR* Name, const TCHAR* Text)
	{
		TArray<FString> Messages;
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Name), Compiled.HasErrors()))
		{
			return Messages;
		}
		for (const FDreamCityDiagnostic& Diagnostic : DreamCity::BuildCity(Compiled.City).Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5209"))
			{
				Messages.Add(Diagnostic.Message);
				AddInfo(FString::Printf(TEXT("%s: %s"), Name, *Diagnostic.Message));
			}
		}
		return Messages;
	};
	const TArray<FString> Old = Said(TEXT("the old town"), OldTown);
	const TArray<FString> Patch = Said(TEXT("the patch town"), PatchTown);
	const TArray<FString> Tower = Said(TEXT("the tower town"), TowerTown);
	const auto Any = [](const TArray<FString>& Messages, const TArray<const TCHAR*>& Parts)
	{
		return Messages.ContainsByPredicate([&Parts](const FString& Message)
		{
			return !Parts.ContainsByPredicate([&Message](const TCHAR* Part) { return !Message.Contains(Part); });
		});
	};
	TestTrue(TEXT("the West avenue, drawn on line 6, and the old town's lane"), Any(Old, { TEXT("a road of class Arterial drawn as West (line 6)"),
		TEXT("a road of class Lane laid by district OldTown's organic fill") }));
	TestTrue(TEXT("a junction's roads, the old town's lanes among them"), Any(Old, { TEXT(" The junction's roads: "),
		TEXT("a road of class Lane laid by district OldTown's organic fill") }));
	TestTrue(TEXT("the patchwork's border, and the homes patch's grid street"), Any(Patch, { TEXT("a road of class Collector laid by district Quarter's patchwork fill"),
		TEXT("a road of class Local laid by patch Homes of Quarter's grid fill") }));
	TestTrue(TEXT("the street along the tower's ground, and the grid's street beside it"), Any(Tower, {
		TEXT("a road of class Local laid by district Town's fill along landmark Tower's ground"), TEXT("a road of class Local laid by district Town's grid fill") }));
	TArray<FString> Every = Old;
	Every.Append(Patch);
	Every.Append(Tower);
	TestTrue(TEXT("each town says some"), !Old.IsEmpty() && !Patch.IsEmpty() && !Tower.IsEmpty());
	for (const FString& Message : Every)
	{
		TestTrue(FString::Printf(TEXT("where both came from: %s"), *Message), (Message.Contains(TEXT(" The one is ")) && Message.Contains(TEXT("; the other is ")))
			|| (Message.Contains(TEXT(" The road is ")) && Message.Contains(TEXT(" The junction's roads: "))));
	}
	return true;
}

#endif
