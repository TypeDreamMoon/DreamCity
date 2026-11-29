// Copyright DreamMoon. All Rights Reserved.

// Where a district stands its buildings on their lots: zoning asks its Setback and Coverage of each lot and keeps them
// on it, and the grammar starts from the footprint they leave -- back from the street, the open sides and the back, a
// shared wall kept on the line, the back and sides further in while the building would cover more than its share.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityPolygon.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityEnvelopeTests
{
	using namespace DreamCityTests::Grammar;

	/** Gardens west of the lane, a town east of it. */
	const TCHAR* const YardsTown = TEXT(R"DCT(city Yards(Seed = 3)
{
    Boundary = rect(Size = (300m, 300m));

    network {
        Main = line((0m, -160m), (0m, 160m), Class = Lane);
        class Lane { Width = 7m; Sidewalk = 2m; }
    }

    district Gardens {
        Where    = block.x < 0;
        Fill     = grid(Cell = (60m, 40m), Class = Lane);
        Lots     = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Setback  = %SETBACK%;
        Coverage = 50%;
        Party    = None;
    }

    district Town {
        Fill    = grid(Cell = (60m, 40m), Class = Lane);
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Setback = 4m;
    }
}
)DCT");

	FDreamCityDctResult CompileYards(const TCHAR* Setback)
	{
		return DreamCity::Dct::Compile(FString(YardsTown).Replace(TEXT("%SETBACK%"), Setback));
	}

	/** The footprint the grammar started from: the only polygon a grammar that draws its lot makes. */
	FBox2D FootprintOf(const FDreamCityGrammarOutput& Output, double& OutArea)
	{
		FBox2D Box(ForceInit);
		OutArea = 0;
		if (Output.Polygons.Num() != 1)
		{
			return Box;
		}
		TArray<FVector2D> Plan;
		for (const FVector& Point : Output.Polygons[0].Points)
		{
			Plan.Emplace(Point.X, Point.Y);
			Box += Plan.Last();
		}
		OutArea = DreamCity::Polygon::SignedArea(Plan);
		return Box;
	}

	bool BoxIs(const FBox2D& Box, const FVector2D& Min, const FVector2D& Max)
	{
		return Box.bIsValid && Box.Min.Equals(Min, 0.01) && Box.Max.Equals(Max, 0.01);
	}
}

namespace DreamCityEnvelopeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEnvelopeZoningTest, "DreamCity.City.Zoning.ADistrictsSetbackAndCoverageAreAskedOfEachLot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEnvelopeZoningTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::LotValues;
	const FDreamCityDctResult Compiled = CompileYards(TEXT("setback(Street = 3m, Sides = 2m .. 4m, Rear = 6m)"));
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	if (!TestFalse(TEXT("it builds"), City.HasErrors()))
	{
		return false;
	}

	int32 Gardens = 0;
	int32 Town = 0;
	TSet<int64> Sides;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const double* Street = Lot.Values.Find(StreetSetback);
		if (!Street)
		{
			continue;
		}
		if (*Street == 300.0)
		{
			++Gardens;
			const double Side = Lot.Values.FindRef(SideSetback);
			TestTrue(FString::Printf(TEXT("a garden's sides are drawn from 2 m to 4 m (%g)"), Side), Side >= 200.0 && Side <= 400.0);
			Sides.Add(FMath::RoundToInt64(Side));
			TestEqual(TEXT("its back"), Lot.Values.FindRef(RearSetback), 600.0);
			TestEqual(TEXT("its coverage"), Lot.Values.FindRef(Coverage), 0.5, 1e-9);
		}
		else
		{
			++Town;
			TestEqual(TEXT("a town lot's setback is the same all round: street"), *Street, 400.0);
			TestEqual(TEXT("sides"), Lot.Values.FindRef(SideSetback), 400.0);
			TestEqual(TEXT("back"), Lot.Values.FindRef(RearSetback), 400.0);
			TestFalse(TEXT("and no coverage is set"), Lot.Values.Contains(Coverage));
		}
	}
	TestTrue(FString::Printf(TEXT("both districts have lots (%d gardens, %d in town)"), Gardens, Town), Gardens > 0 && Town > 0);
	TestTrue(TEXT("each garden draws its own sides"), Sides.Num() > 1);

	// The same city again is the same to the lot.
	const FDreamCityLayout Again = DreamCity::BuildCity(Compiled.City);
	bool bSame = Again.Lots.Num() == City.Lots.Num();
	for (int32 Index = 0; bSame && Index < City.Lots.Num(); ++Index)
	{
		bSame = Again.Lots[Index].Values.FindRef(SideSetback) == City.Lots[Index].Values.FindRef(SideSetback);
	}
	TestTrue(TEXT("the draws are the lots' own"), bSame);

	// Setback is a length or setback(...), and nothing else.
	const FDreamCityDctResult Wrong = CompileYards(TEXT("yards(Street = 3m)"));
	TestTrue(TEXT("another call is refused"), Wrong.HasErrors() && Wrong.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Message.Contains(TEXT("Setback is a length"));
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEnvelopePlaceTest, "DreamCity.Grammar.VM.ADistrictsSetbackAndCoveragePlaceTheBuildingOnItsLot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEnvelopePlaceTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::LotValues;
	using ECategory = EDreamCityEdgeCategory;
	FDreamCityGrammarIR Foot;
	if (!CompileGrammar(*this, TEXT("grammar Foot { Lot -> poly(Material = \"foot\") }"), TEXT("Foot"), Foot))
	{
		return false;
	}
	FDreamCityKit Kit;
	Kit.Name = TEXT("Empty");
	double Built = 0;

	// A 20 m by 30 m lot: its street along its first edge, a side either end, its back across from the street.
	const FDreamCityLot Bare = MakeRectLot(TEXT("Yard"), FVector2D(0, 0), 0, 2000, 3000, 900);
	TestTrue(TEXT("with no setback the building fills its lot"), BoxIs(FootprintOf(ExpandForTest(Bare, Foot, Kit), Built), FVector2D(0, 0), FVector2D(2000, 3000)));

	FDreamCityLot Yard = Bare;
	Yard.Values.Add(StreetSetback, 300.0);
	Yard.Values.Add(SideSetback, 200.0);
	Yard.Values.Add(RearSetback, 500.0);
	FBox2D Box = FootprintOf(ExpandForTest(Yard, Foot, Kit), Built);
	TestTrue(FString::Printf(TEXT("3 m back from the street, 2 m from each side and 5 m from the back (%s)"), *Box.ToString()),
		BoxIs(Box, FVector2D(200, 300), FVector2D(1800, 2500)));

	// A side built against a neighbour stays on the line.
	FDreamCityLot Shared = MakeRectLot(TEXT("Shared"), FVector2D(0, 0), 0, 2000, 3000, 900, { ECategory::Front, ECategory::Party, ECategory::Back, ECategory::Side });
	Shared.Values = Yard.Values;
	Box = FootprintOf(ExpandForTest(Shared, Foot, Kit), Built);
	TestTrue(FString::Printf(TEXT("the shared wall keeps to the lot's edge (%s)"), *Box.ToString()), BoxIs(Box, FVector2D(200, 300), FVector2D(2000, 2500)));

	// Coverage: at most 40% of the 600 m2 lot, the street line kept, the back and sides coming in.
	FDreamCityLot Covered = Yard;
	Covered.Values.Add(Coverage, 0.4);
	Box = FootprintOf(ExpandForTest(Covered, Foot, Kit), Built);
	TestTrue(FString::Printf(TEXT("it covers at most 40%% of its lot, and nearly that (%.0f cm2)"), Built), Built <= 0.4 * 6e6 + 1.0 && Built >= 0.4 * 6e6 * 0.98);
	TestEqual(TEXT("its street line is where the setback put it"), Box.Min.Y, 300.0, 0.01);
	TestTrue(TEXT("it stays centred between its sides"), FMath::IsNearlyEqual(Box.Min.X, 2000.0 - Box.Max.X, 0.01));

	// A lot too small for its setbacks -- a building on it narrower than 5 m -- takes half of them.
	const auto Setback = [](FDreamCityLot Lot)
	{
		Lot.Values.Add(StreetSetback, 300.0);
		Lot.Values.Add(SideSetback, 300.0);
		Lot.Values.Add(RearSetback, 300.0);
		return Lot;
	};
	Box = FootprintOf(ExpandForTest(Setback(MakeRectLot(TEXT("Small"), FVector2D(0, 0), 0, 1000, 1000, 900)), Foot, Kit), Built);
	TestTrue(FString::Printf(TEXT("a 10 m lot with 3 m setbacks keeps 1.5 m of each (%s)"), *Box.ToString()), BoxIs(Box, FVector2D(150, 150), FVector2D(850, 850)));

	// One too small for even a quarter of them is built to its lines; one narrower than 5 m is not built on at all.
	Box = FootprintOf(ExpandForTest(Setback(MakeRectLot(TEXT("Smaller"), FVector2D(0, 0), 0, 600, 600, 900)), Foot, Kit), Built);
	TestTrue(FString::Printf(TEXT("a 6 m lot with 3 m setbacks is built to its lines (%s)"), *Box.ToString()), BoxIs(Box, FVector2D(0, 0), FVector2D(600, 600)));
	const FDreamCityGrammarOutput Strip = ExpandForTest(Setback(MakeRectLot(TEXT("Strip"), FVector2D(0, 0), 0, 3000, 400, 900)), Foot, Kit);
	TestEqual(TEXT("a lot 4 m deep, though 30 m long, has no building"), Strip.Polygons.Num(), 0);
	TestFalse(TEXT("and says nothing of it"), Strip.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity >= EDreamCityDiagnosticSeverity::Warning; }));

	// A lot 30 m by 8 m, 3 m from its street and 5 m from its back: half of those leaves 4 m, a quarter 6 m.
	FDreamCityLot Deep = MakeRectLot(TEXT("Deep"), FVector2D(0, 0), 0, 3000, 800, 900);
	Deep.Values.Add(StreetSetback, 300.0);
	Deep.Values.Add(SideSetback, 300.0);
	Deep.Values.Add(RearSetback, 500.0);
	Box = FootprintOf(ExpandForTest(Deep, Foot, Kit), Built);
	TestTrue(FString::Printf(TEXT("a building on it is no thinner than 5 m (%s)"), *Box.ToString()), Box.bIsValid && Box.GetSize().GetMin() >= 500.0 - 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEnvelopeNarrowPartsTest, "DreamCity.Grammar.VM.ANarrowArmOfALotIsNoPartOfItsBuilding",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEnvelopeNarrowPartsTest::RunTest(const FString& Parameters)
{
	using ECategory = EDreamCityEdgeCategory;
	FDreamCityGrammarIR Foot;
	if (!CompileGrammar(*this, TEXT("grammar Foot { Lot -> poly(Material = \"foot\") }"), TEXT("Foot"), Foot))
	{
		return false;
	}
	FDreamCityKit Kit;
	Kit.Name = TEXT("Empty");
	double Built = 0;
	const auto Said = [](const FDreamCityGrammarOutput& Output)
	{
		return Output.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCG5104"); });
	};

	// A 20 m square lot with an arm 15 m long and 1.6 m wide along its street, its back the arm's other side -- as an outline
	// cut leaves two of a lot's edges running almost alongside each other: two fronts back to back, were it built on.
	const FDreamCityLot Arm = MakeLot(TEXT("Arm"), { FVector2D(-1500, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(0, 2000), FVector2D(0, 160), FVector2D(-1500, 160) },
		{ ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side, ECategory::Back, ECategory::Side }, 900);
	const FDreamCityGrammarOutput ArmBuilt = ExpandForTest(Arm, Foot, Kit);
	FBox2D Box = FootprintOf(ArmBuilt, Built);
	TestTrue(FString::Printf(TEXT("its building stands on the square alone (%s, %.0f m2)"), *Box.ToString(), Built * 1e-4), BoxIs(Box, FVector2D(0, 0), FVector2D(2000, 2000)) && FMath::IsNearlyEqual(Built, 4.0e6, 1.0));
	TestTrue(TEXT("and says it cut the arm away"), Said(ArmBuilt));

	// Two 20 m squares joined by a neck 3 m wide: the neck is no arm -- cutting it would take a whole square -- so it is left.
	const FDreamCityLot Neck = MakeLot(TEXT("Neck"), { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 850), FVector2D(2500, 850), FVector2D(2500, 0), FVector2D(4500, 0),
		FVector2D(4500, 2000), FVector2D(2500, 2000), FVector2D(2500, 1150), FVector2D(2000, 1150), FVector2D(2000, 2000), FVector2D(0, 2000) },
		{ ECategory::Front, ECategory::Side, ECategory::Side, ECategory::Side, ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side, ECategory::Side, ECategory::Side,
		  ECategory::Back, ECategory::Side }, 900);
	const FDreamCityGrammarOutput NeckBuilt = ExpandForTest(Neck, Foot, Kit);
	FootprintOf(NeckBuilt, Built);
	TestTrue(FString::Printf(TEXT("two squares and a neck stay one building (%.0f m2)"), Built * 1e-4), FMath::IsNearlyEqual(Built, 8.15e6, 1.0));
	TestFalse(TEXT("and nothing is said"), Said(NeckBuilt));

	// A wing 6 m wide is a wing, built on.
	const FDreamCityLot Wing = MakeLot(TEXT("Wing"), { FVector2D(-1500, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(0, 2000), FVector2D(0, 600), FVector2D(-1500, 600) },
		{ ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side, ECategory::Back, ECategory::Side }, 900);
	const FDreamCityGrammarOutput WingBuilt = ExpandForTest(Wing, Foot, Kit);
	FootprintOf(WingBuilt, Built);
	TestTrue(FString::Printf(TEXT("a wing 6 m wide is kept (%.0f m2)"), Built * 1e-4), FMath::IsNearlyEqual(Built, 4.9e6, 1.0));
	TestFalse(TEXT("and nothing is said of it"), Said(WingBuilt));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
