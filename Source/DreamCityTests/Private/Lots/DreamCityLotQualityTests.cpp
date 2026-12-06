// Copyright DreamMoon. All Rights Reserved.

// The lots a city is cut into are lots a real city would build on: none a strip a few metres across, none with a notch
// or a step too small to mean anything, none with a corner like a knife. Measured on the library's cities with
// tidying on and off, on a block cut by an arc and an oblique road, and on a plain grid, which tidying leaves alone.

#include "DreamCityCity.h"
#include "DreamCityFootprint.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityLotQuality.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotQualityTests
{
	using namespace DreamCityTests;

	/** An arc of a circle about the origin, metres, a point every five degrees. */
	TArray<FVector2D> Arc(const double Radius, const double FromDegrees, const double ToDegrees)
	{
		TArray<FVector2D> Points;
		for (double Angle = FromDegrees; Angle <= ToDegrees + 0.01; Angle += 5.0)
		{
			Points.Emplace(Radius * FMath::Cos(FMath::DegreesToRadians(Angle)), Radius * FMath::Sin(FMath::DegreesToRadians(Angle)));
		}
		return Points;
	}

	FVector2D Polar(const double Radius, const double Degrees)
	{
		return FVector2D(Radius * FMath::Cos(FMath::DegreesToRadians(Degrees)), Radius * FMath::Sin(FMath::DegreesToRadians(Degrees)));
	}

	/**
	 * Two arcs 100 m apart, 150 m and 250 m from the origin, and between them two radial roads and an oblique one that
	 * meets the arcs at 28 and 58 degrees: the blocks they close are cut by arcs and by an oblique road, with sharp
	 * corners where it meets the inner arc.
	 */
	FDreamCityLayoutInput FanInput()
	{
		FDreamCityLayoutInput Input = TownInput();
		Input.City = TEXT("Fan");
		// Pieces of 15 m2 are lots here, so the strips the arcs and the oblique road leave are lots to be judged.
		Input.Lots.MinArea = 15.0 * 1.0e4;
		Input.Roads.Reset();
		Input.Roads.Add(MakeRoad(TEXT("Inner"), Arc(150.0, -10.0, 100.0), 12.0, 2.0, false, 0, TEXT("Collector")));
		Input.Roads.Add(MakeRoad(TEXT("Outer"), Arc(250.0, -10.0, 100.0), 12.0, 2.0, false, 0, TEXT("Collector")));
		Input.Roads.Add(MakeRoad(TEXT("East"), { Polar(130.0, 0.0), Polar(270.0, 0.0) }, 10.0, 2.0, false, 0, TEXT("Local")));
		Input.Roads.Add(MakeRoad(TEXT("North"), { Polar(130.0, 60.0), Polar(270.0, 60.0) }, 10.0, 2.0, false, 0, TEXT("Local")));
		const FVector2D From = Polar(150.0, 15.0);
		const FVector2D To = Polar(250.0, 45.0);
		const FVector2D Along = (To - From).GetSafeNormal();
		Input.Roads.Add(MakeRoad(TEXT("Oblique"), { From - Along * 20.0, To + Along * 20.0 }, 10.0, 2.0, false, 0, TEXT("Local")));
		return Input;
	}

	void Untidy(FDreamCityLotRules& Rules)
	{
		Rules.MinWidth = 0.0;
		Rules.Notch = 0.0;
		Rules.MinCorner = 0.0;
	}

	TSet<FDreamCityId> IdsOf(const TArray<FDreamCityLot>& Lots)
	{
		TSet<FDreamCityId> Ids;
		for (const FDreamCityLot& Lot : Lots)
		{
			Ids.Add(Lot.Id);
		}
		return Ids;
	}
}

namespace DreamCityLotQualityTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotQualityFanTest, "DreamCity.Lots.Quality.ABlockCutByAnArcAndAnObliqueRoadHasNoSliversSpikesOrJags",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotQualityFanTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Raw = FanInput();
	Untidy(Raw.Lots);
	const FDreamCityLayout Before = RunLayout(*this, Raw);
	const FDreamCityLayout After = RunLayout(*this, FanInput());
	DrawLayout(*this, TEXT("Lots_Fan_Untidy"), Before);
	DrawLayout(*this, TEXT("Lots_Fan_Tidy"), After);
	if (!TestTrue(FString::Printf(TEXT("the roads close blocks that are cut into lots (%d blocks, %d lots)"), After.Blocks.Num(), After.Lots.Num()), After.Blocks.Num() >= 2 && After.Lots.Num() >= 20))
	{
		return false;
	}

	const FLotQuality Was = MeasureLotQuality(Before);
	const FLotQuality Is = MeasureLotQuality(After);
	AddInfo(FString::Printf(TEXT("untidy: %s"), *Was.Describe()));
	AddInfo(FString::Printf(TEXT("tidy: %s"), *Is.Describe()));
	TestTrue(TEXT("cut untidied, the lots have something to tidy"), Was.Thin.Num() + Was.Notched.Num() + Was.Sharp.Num() > 0);
	TestEqual(TEXT("no lot is thinner than 4 m"), Is.Thin.Num(), 0);
	TestEqual(TEXT("none has a corner under 30 degrees"), Is.Sharp.Num(), 0);
	TestTrue(FString::Printf(TEXT("and no notch or step is left that was not there before (%d, were %d)"), Is.Notched.Num(), Was.Notched.Num()), Is.Notched.Num() <= Was.Notched.Num() / 2);

	// The lots still tile the land: none overlaps another, little is given up, and no lot is new.
	TestEqual(TEXT("no two lots overlap"), OverlappedSamples(After.Lots, 50.0), 0);
	const double AreaBefore = TotalArea(Before.Lots);
	const double AreaAfter = TotalArea(After.Lots);
	TestTrue(FString::Printf(TEXT("no land is taken from the streets (%.1f m2 in lots, were %.1f)"), AreaAfter / 1.0e4, AreaBefore / 1.0e4), AreaAfter <= AreaBefore + 1.0);
	TestTrue(TEXT("and little is left open"), AreaAfter >= AreaBefore * 0.97);
	const TSet<FDreamCityId> Cut = IdsOf(Before.Lots);
	for (const FDreamCityLot& Lot : After.Lots)
	{
		TestTrue(FString::Printf(TEXT("%s was a lot before, with the identity it has"), *Lot.Id.ToString()), Cut.Contains(Lot.Id));
	}
	TestTrue(TEXT("lots may be joined, none is made"), After.Lots.Num() <= Before.Lots.Num());

	const FString First = LayoutToJson(After, 0);
	TestTrue(TEXT("the same to the bit every time"), First == LayoutToJson(RunLayout(*this, FanInput()), 0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotQualityGridTest, "DreamCity.Lots.Quality.APlainGridOfBlocksIsLeftAsItIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotQualityGridTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Raw = TownInput();
	Untidy(Raw.Lots);
	const FDreamCityLayout Untidied = RunLayout(*this, Raw);
	const FDreamCityLayout Tidied = RunLayout(*this, TownInput());
	TestTrue(TEXT("the town has lots"), Tidied.Lots.Num() > 40);
	const FString Was = LayoutToJson(Untidied, 0);
	const FString Is = LayoutToJson(Tidied, 0);
	TestTrue(FString::Printf(TEXT("tidying changes nothing in a town of rectangular blocks (%s)"), *FirstDifference(Was, Is)), Was == Is);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotQualityLibraryTest, "DreamCity.Lots.Quality.TheLibraryCitiesHaveFarFewerLotsNoRealCityWouldBuildOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotQualityLibraryTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* City : { TEXT("@dreamcity/cities/Island"), TEXT("@dreamcity/cities/Medieval") })
	{
		FDreamCityDefinition Definition = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(City)).Definition;
		const FDreamCityLayout Tidied = DreamCity::BuildCity(Definition);
		for (FDreamCityDistrictRules& District : Definition.Districts)
		{
			Untidy(District.Lots);
		}
		const FDreamCityLayout Untidied = DreamCity::BuildCity(Definition);
		const FLotQuality Was = MeasureLotQuality(Untidied);
		const FLotQuality Is = MeasureLotQuality(Tidied);
		AddInfo(FString::Printf(TEXT("%s untidy: %s"), City, *Was.Describe()));
		AddInfo(FString::Printf(TEXT("%s tidy: %s"), City, *Is.Describe()));
		TestFalse(FString::Printf(TEXT("%s builds"), City), Tidied.HasErrors());
		// Conform and JunctionRoom already take the streets that make slivers, so a city need not have lots of every kind.
		TestTrue(FString::Printf(TEXT("%s: the untidied city has lots to tidy"), City), Was.Thin.Num() + Was.Notched.Num() + Was.Sharp.Num() > 0 && Was.Notched.Num() > 0);
		TestTrue(FString::Printf(TEXT("%s: at most a stray lot is thinner than 4 m (%d)"), City, Is.Thin.Num()), Is.Thin.Num() <= 1);
		// The island has two since it is laid out from its points to a micron, none before: which lots come out with a sharp
		// corner turns on where its fills' streets fall, to the micron.
		TestTrue(FString::Printf(TEXT("%s: a stray lot or two has a corner under 30 degrees at most (%d)"), City, Is.Sharp.Num()), Is.Sharp.Num() <= 2);
		// The island leaves 11 of 42 since its grid lays a street along its tower's ground, where a street bends round it.
		TestTrue(FString::Printf(TEXT("%s: three in ten of the notches and steps are left at most (%d, were %d)"), City, Is.Notched.Num(), Was.Notched.Num()), Is.Notched.Num() * 10 <= Was.Notched.Num() * 3);
		TestTrue(FString::Printf(TEXT("%s: the tidied lots overlap no more than before"), City), OverlappedSamples(Tidied.Lots, 100.0) <= OverlappedSamples(Untidied.Lots, 100.0));
		TestTrue(FString::Printf(TEXT("%s: and cover nearly the same ground"), City), TotalArea(Tidied.Lots) >= TotalArea(Untidied.Lots) * 0.99 && TotalArea(Tidied.Lots) <= TotalArea(Untidied.Lots) + 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotQualityReportTest, "DreamCity.Lots.Quality.MeasureTheCitiesNamedInTheEnvironment",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotQualityReportTest::RunTest(const FString& Parameters)
{
	// A diagnostic for any city: with DREAMCITY_LOT_QUALITY_CITIES set to cities, a package ("@dreamcity/cities/Island") or
	// a file relative to the project, separated by semicolons, it says how many lots of each are too thin, notched or
	// sharp with tidying off and on, and fails if tidying makes any count worse or lets lots overlap that did not.
	TArray<FString> Cities;
	FPlatformMisc::GetEnvironmentVariable(TEXT("DREAMCITY_LOT_QUALITY_CITIES")).ParseIntoArray(Cities, TEXT(";"), /*InCullEmpty=*/true);
	if (Cities.IsEmpty())
	{
		AddInfo(TEXT("No city named: set DREAMCITY_LOT_QUALITY_CITIES to measure one."));
		return true;
	}
	for (const FString& City : Cities)
	{
		const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(City));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), *City), Compiled.HasErrors()))
		{
			continue;
		}
		FDreamCityDefinition Definition = Compiled.Definition;
		const FDreamCityLayout Tidied = DreamCity::BuildCity(Definition);
		for (FDreamCityDistrictRules& District : Definition.Districts)
		{
			Untidy(District.Lots);
		}
		const FDreamCityLayout Untidied = DreamCity::BuildCity(Definition);
		const FLotQuality Was = MeasureLotQuality(Untidied);
		const FLotQuality Is = MeasureLotQuality(Tidied);
		const int32 OverlapWas = OverlappedSamples(Untidied.Lots, 100.0);
		const int32 OverlapIs = OverlappedSamples(Tidied.Lots, 100.0);
		AddInfo(FString::Printf(TEXT("%s untidy: %s; %.0f m2 in lots, %d m2 overlapped"), *City, *Was.Describe(), TotalArea(Untidied.Lots) / 1.0e4, OverlapWas));
		AddInfo(FString::Printf(TEXT("%s tidy: %s; %.0f m2 in lots, %d m2 overlapped"), *City, *Is.Describe(), TotalArea(Tidied.Lots) / 1.0e4, OverlapIs));
		TestTrue(FString::Printf(TEXT("%s: no more thin lots"), *City), Is.Thin.Num() <= Was.Thin.Num());
		TestTrue(FString::Printf(TEXT("%s: no more notches"), *City), Is.Notched.Num() <= Was.Notched.Num());
		TestTrue(FString::Printf(TEXT("%s: no more sharp corners"), *City), Is.Sharp.Num() <= Was.Sharp.Num());
		TestTrue(FString::Printf(TEXT("%s: no more overlap"), *City), OverlapIs <= OverlapWas);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotQualityCeilingTest, "DreamCity.Lots.Quality.TheTownAndTheLibraryCitiesAreCutNoWorseThanToday",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotQualityCeilingTest::RunTest(const FString& Parameters)
{
	// What the cuts of the test town and the library's cities are like today -- how many of their lots are too thin, notched
	// or sharp to build on, and how much of their blocks lots cover -- held as the worst they may be, so that a change to how
	// blocks are cut that makes worse lots shows, and one that makes better can lower the bar.
	struct FBar
	{
		const TCHAR* City;
		int32 Thin;
		int32 Notched;
		int32 Sharp;
		double Covered;
	};
	// The island has one more notched than the 7 it had while its patchwork's borders met by its arterials in bends: carried
	// on to the road now, they cut its patches otherwise, and of the lots in them 7 are notched anew and 6 no longer, each new
	// notch a lot's own side or back of 0.08 to 1.96 m inside it. And one more than that since its business grid keeps off
	// the street round the tower, whose ground cuts into its block's edge: the blocks round the tower, and two of the
	// harbour's beside them, are cut anew, and their new notches are each a lot's own short side of 0.03 to 1.5 m inside it.
	// The medieval town has three more notched than the 34 it had while JunctionSpacing left its fills' short side streets out:
	// drawn in to their corners now, seven of its blocks are cut anew, and their new notches are each a lot's own short
	// side of 0.1 to 1.8 m inside it, 17 to 140 m from the nearest junction drawn in and none at a corner of one. With the
	// side streets left out as before it has 34 again. And five more since its old town's lanes keep the room they need by
	// its roads: 63 of the old town's blocks are cut anew, and their new notches are each a lot's own short side of 0.05 to
	// 1.96 m inside it. Since the island's grids keep their streets out of the room by its roads it has one fewer, eight. And
	// since the steps the cuts across sharp tips leave are folded as well, the island has one fewer again and the medieval
	// town six fewer: each the lot whose tip was cut, what is left past the cut of the edge it shares with the lot beside it,
	// 0.05 to 1.42 m, turning at once. And since a lot less wide than MinWidth and a fold's depth gives up a notch of its own
	// where what the fold leaves it is still wide enough, the medieval town has three fewer. Since a hairline the mesh pinches off
	// a lot goes to a lot beside it, the island has one fewer, six, and the medieval town one more, 34: a hairline at the tip of a
	// jagged boundary two lots share back to back goes to the lot whose notches it takes from three to two, and once that boundary
	// is straightened the lot is left a step of 1.3 m (about 237, -75 m). And since a scrap no lot takes whole is shared among the
	// lots round it, one more again, 35: the lots round a triangle left between the backs of two rows of lots (about 67, -164 m)
	// take their columns of it, and once the boundaries there are straightened one of them is left a wall of 1.8 m at its back.
	// Since a cut landing within Notch of a corner of land claimed before is turned onto it, the medieval town has two fewer, 33.
	// And since a cut landing sharper than MinCorner is turned to land at it, the island and the medieval town have one more each,
	// 7 and 34, and a tip fewer between their lots each, and two fewer again in the medieval town: a lot each whose side a turned
	// cut moves is left a wall under 2 m beside a corner of the lots behind it (the island's about 89, -138 m, 1.9 m; the
	// medieval town's about 79, -190 m, 2 m).
	const FBar Bars[] = {
		{ TEXT("the test town"), 0, 3, 1, 0.454 },
		{ TEXT("@dreamcity/cities/Island"), 0, 7, 0, 0.600 },
		{ TEXT("@dreamcity/cities/Medieval"), 1, 34, 0, 0.864 } };
	for (const FBar& Bar : Bars)
	{
		const FDreamCityLayout Layout = FCString::Strcmp(Bar.City, TEXT("the test town")) == 0
			? RunLayout(*this, MixedInput())
			: DreamCity::BuildCity(DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Bar.City)).Definition);
		const FLotQuality Quality = MeasureLotQuality(Layout);
		double Blocks = 0;
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			for (const FDreamCityArea& Area : Block.Shape)
			{
				Blocks += RingArea(Area.Outer.Points);
				for (const FDreamCityRing& Hole : Area.Holes)
				{
					Blocks -= FMath::Abs(RingArea(Hole.Points));
				}
			}
		}
		const double Covered = Blocks > 0 ? TotalArea(Layout.Lots) / Blocks : 0.0;
		AddInfo(FString::Printf(TEXT("%s: %s; lots cover %.4f of the blocks"), Bar.City, *Quality.Describe(), Covered));
		TestTrue(FString::Printf(TEXT("%s: thin lots no more than %d (%d)"), Bar.City, Bar.Thin, Quality.Thin.Num()), Quality.Thin.Num() <= Bar.Thin);
		TestTrue(FString::Printf(TEXT("%s: notched lots no more than %d (%d)"), Bar.City, Bar.Notched, Quality.Notched.Num()), Quality.Notched.Num() <= Bar.Notched);
		TestTrue(FString::Printf(TEXT("%s: sharp lots no more than %d (%d)"), Bar.City, Bar.Sharp, Quality.Sharp.Num()), Quality.Sharp.Num() <= Bar.Sharp);
		TestTrue(FString::Printf(TEXT("%s: lots cover at least %.4f of the blocks (%.4f)"), Bar.City, Bar.Covered, Covered), Covered >= Bar.Covered);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
