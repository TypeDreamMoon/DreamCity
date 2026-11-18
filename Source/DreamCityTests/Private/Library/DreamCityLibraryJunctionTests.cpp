// Copyright DreamMoon. All Rights Reserved.

// The library's cities say no more about their junctions than they do today: junctions overlapping on a road between
// them (DCT5201), roads cut off their centrelines (DCT5206) and overlaps that may not be merged (DCT5207), each at
// most as often as below. What they still say, and why, is in Docs/Roads.md; lower a count when a change takes one
// away, and never raise one to let a change through.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityProject.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryJunctionTests
{
	struct FMost
	{
		const TCHAR* City;
		int32 Overlaps;  // DCT5201
		int32 CutOff;    // DCT5206
		int32 Unmerged;  // DCT5207
	};

	const FMost Library[] = {
		{ TEXT("@dreamcity/cities/Island"), 0, 0, 0 },
		{ TEXT("@dreamcity/cities/Medieval"), 0, 0, 0 },
	};

	/** At most how many pairs of roads that do not meet each city lays on each other (DCT5209), as Docs/Roads.md says why. */
	const TPair<const TCHAR*, int32> LyingOnEachOther[] = {
		{ TEXT("@dreamcity/cities/Island"), 7 },
		{ TEXT("@dreamcity/cities/Medieval"), 0 },
		{ TEXT("@dreamcity/cities/Night"), 0 },
		{ TEXT("@dreamcity/cities/Wards"), 0 },
	};

	/**
	 * An old town of lanes an organic fill lays between roads drawn by hand -- a curved ring, two avenues and a wavy street
	 * by the river -- which ends some of them in the West avenue's carriageway, as the medieval town did until JunctionSpacing
	 * drew its short side streets in.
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
}

using namespace DreamCityLibraryJunctionTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryJunctionWarningsTest, "DreamCity.Library.TheCitiesJunctionWarningsOnlyGoDown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryJunctionWarningsTest::RunTest(const FString& Parameters)
{
	for (const FMost& Most : Library)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Most.City));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Most.City), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		TestFalse(FString::Printf(TEXT("%s is laid out"), Most.City), Layout.HasErrors());
		TMap<FString, int32> Said;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5206") || Diagnostic.Code == TEXT("DCT5207"))
			{
				++Said.FindOrAdd(Diagnostic.Code);
				AddInfo(FString::Printf(TEXT("%s: %s"), Most.City, *Diagnostic.ToString()));
			}
		}
		const int32 Overlaps = Said.FindRef(TEXT("DCT5201"));
		const int32 CutOff = Said.FindRef(TEXT("DCT5206"));
		const int32 Unmerged = Said.FindRef(TEXT("DCT5207"));
		TestTrue(FString::Printf(TEXT("%s: %d junctions overlapping on a road (DCT5201), at most %d"), Most.City, Overlaps, Most.Overlaps), Overlaps <= Most.Overlaps);
		TestTrue(FString::Printf(TEXT("%s: %d roads cut off their centrelines (DCT5206), at most %d"), Most.City, CutOff, Most.CutOff), CutOff <= Most.CutOff);
		TestTrue(FString::Printf(TEXT("%s: %d overlaps that may not be merged (DCT5207), at most %d"), Most.City, Unmerged, Most.Unmerged), Unmerged <= Most.Unmerged);
		if (Overlaps < Most.Overlaps || CutOff < Most.CutOff || Unmerged < Most.Unmerged)
		{
			AddInfo(FString::Printf(TEXT("%s says fewer than it may: lower its counts here to %d, %d and %d."), Most.City, Overlaps, CutOff, Unmerged));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryOverlapOriginTest, "DreamCity.Library.ARoadLyingOnAnotherIsSaidWhereItCameFrom",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryOverlapOriginTest::RunTest(const FString& Parameters)
{
	// Each road a DCT5209 names is said where it came from: on the island arterial B, drawn in its .dct, and the patchwork's
	// collector that ends in it; the street laid along the tower's ground and the business patch's grid street beside it; and
	// a junction's roads, A among them; in an old town the West avenue, drawn on its sixth line, and a lane its organic fill
	// ended in it. The medieval town said its own West road and such a lane until JunctionSpacing drew its fills' short side
	// streets in; it says none now.
	const auto Said = [this](const TCHAR* Name, const FDreamCityDefinition& Definition)
	{
		TArray<FString> Messages;
		for (const FDreamCityDiagnostic& Diagnostic : DreamCity::BuildCity(Definition).Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5209"))
			{
				Messages.Add(Diagnostic.Message);
				AddInfo(FString::Printf(TEXT("%s: %s"), Name, *Diagnostic.Message));
			}
		}
		return Messages;
	};
	const FDreamCityCompiledCity IslandCity = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	const FDreamCityDctResult OldTownCity = DreamCity::Dct::Compile(OldTown);
	if (!TestFalse(TEXT("the island compiles"), IslandCity.HasErrors()) || !TestFalse(TEXT("the old town compiles"), OldTownCity.HasErrors()))
	{
		return false;
	}
	const TArray<FString> Island = Said(TEXT("the island"), IslandCity.Definition);
	const TArray<FString> Old = Said(TEXT("the old town"), OldTownCity.City);
	const auto Any = [](const TArray<FString>& Messages, const TArray<const TCHAR*>& Parts)
	{
		return Messages.ContainsByPredicate([&Parts](const FString& Message)
		{
			return !Parts.ContainsByPredicate([&Message](const TCHAR* Part) { return !Message.Contains(Part); });
		});
	};
	TestTrue(TEXT("arterial B, drawn, and the patchwork's collector that ends in it"), Any(Island, { TEXT("The one is a road of class Arterial drawn as B (line "),
		TEXT("the other is a road of class Collector laid by district Patchwork's patchwork fill") }));
	TestTrue(TEXT("the street along the tower's ground, and the business patch's grid street beside it"), Any(Island, {
		TEXT("a road of class Local laid by patch Business of Patchwork's fill along landmark SkyTower's ground"), TEXT("a road of class Local laid by patch Business of Patchwork's grid fill") }));
	TestTrue(TEXT("a junction's roads, A among them"), Any(Island, { TEXT("The junction's roads: "), TEXT("a road of class Arterial drawn as A (line ") }));
	TestTrue(TEXT("the West avenue, drawn on line 6, and the old town's lane"), Any(Old, { TEXT("a road of class Arterial drawn as West (line 6)"),
		TEXT("a road of class Lane laid by district OldTown's organic fill") }));
	TArray<FString> Every = Island;
	Every.Append(Old);
	TestTrue(TEXT("each city says some"), !Island.IsEmpty() && !Old.IsEmpty());
	for (const FString& Message : Every)
	{
		TestTrue(FString::Printf(TEXT("where both came from: %s"), *Message), (Message.Contains(TEXT(" The one is ")) && Message.Contains(TEXT("; the other is ")))
			|| (Message.Contains(TEXT(" The road is ")) && Message.Contains(TEXT(" The junction's roads: "))));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryRoadsOverlapTest, "DreamCity.Library.TheCitiesRoadsLyingOnEachOtherOnlyGoDown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryRoadsOverlapTest::RunTest(const FString& Parameters)
{
	// Each pair of roads that do not meet yet lie on each other is said (DCT5209); a city says no more of them than below.
	for (const TPair<const TCHAR*, int32>& Most : LyingOnEachOther)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Most.Key));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Most.Key), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		int32 Said = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5209"))
			{
				++Said;
				AddInfo(FString::Printf(TEXT("%s: %s"), Most.Key, *Diagnostic.ToString()));
			}
		}
		TestTrue(FString::Printf(TEXT("%s: %d pairs of roads lying on each other (DCT5209), at most %d"), Most.Key, Said, Most.Value), Said <= Most.Value);
		if (Said < Most.Value)
		{
			AddInfo(FString::Printf(TEXT("%s says fewer than it may: lower its count here to %d."), Most.Key, Said));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
