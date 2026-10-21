// Copyright DreamMoon. All Rights Reserved.

// Setbacks on concave footprints: a needle narrower than its two setbacks goes instead of flying off, two edges at
// different distances that run on almost straight step, a corner whose one side stays still loses the mitre the other
// side's distance reaches to, and every edge of the result keeps the tag of the edge it was moved from.

#include "DreamCityDcgCompiler.h"
#include "DreamCityPolygon.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPolygonTests
{
	FDreamCityTrackedPolygon Tagged(const TArray<FVector2D>& Points)
	{
		FDreamCityTrackedPolygon Polygon;
		Polygon.Points = Points;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			Polygon.Edges.Add(Index);
		}
		return Polygon;
	}

	FBox2D BoundsOf(const TArray<FVector2D>& Points)
	{
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Points)
		{
			Bounds += Point;
		}
		return Bounds;
	}

	bool HasPointNear(const FDreamCityTrackedPolygon& Polygon, const FVector2D& Point, const double Tolerance)
	{
		return Polygon.Points.ContainsByPredicate([&Point, Tolerance](const FVector2D& Each) { return FVector2D::Distance(Each, Point) <= Tolerance; });
	}

	FString Describe(const FDreamCityTrackedPolygon& Polygon)
	{
		TArray<FString> Parts;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			Parts.Add(FString::Printf(TEXT("(%.2f, %.2f)#%d"), Polygon.Points[Index].X, Polygon.Points[Index].Y, Polygon.Edges[Index]));
		}
		return FString::Join(Parts, TEXT(" "));
	}

	/** An L whose bottom bends by a hundredth of a degree where its two parts meet. */
	FDreamCityTrackedPolygon BentL()
	{
		const double Rise = 1000.0 * FMath::Tan(FMath::DegreesToRadians(0.01));
		return Tagged({ FVector2D(0, 0), FVector2D(1000, 0), FVector2D(2000, Rise), FVector2D(2000, 1000), FVector2D(1000, 1000), FVector2D(1000, 2000), FVector2D(0, 2000) });
	}
}

using namespace DreamCityPolygonTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonNeedleTest, "DreamCity.Grammar.Polygon.ANeedleNarrowerThanItsSetbacksGoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonNeedleTest::RunTest(const FString& Parameters)
{
	// A lot the island laid out: its front along the top, a needle 8 to 32 cm wide and 5.3 m long hanging from its
	// back corner. Front 0, sides 90 cm, back 2 m, as Kyoto sets it back.
	const FDreamCityTrackedPolygon Lot = Tagged({ FVector2D(0, 0), FVector2D(-1238.6431, -59.7130), FVector2D(-1121.4041, -2657.0674),
		FVector2D(-1113.6289, -2656.6859), FVector2D(-1113.6289, -2125.1080), FVector2D(158.9344, -2063.8488) });
	const TArray<double> Inward = { 0, 90, 200, 90, 200, 90 };
	TestTrue(TEXT("the lot winds counter-clockwise"), DreamCity::Polygon::SignedArea(Lot.Points) > 0);
	FDreamCityTrackedPolygon Set;
	if (!TestTrue(TEXT("it is set back"), DreamCity::Polygon::Offset(Lot, Inward, Set)))
	{
		return false;
	}
	const FBox2D Bounds = BoundsOf(Set.Points);
	TestTrue(FString::Printf(TEXT("within the lot: %s"), *Describe(Set)), BoundsOf(Lot.Points).ExpandBy(1e-3).IsInside(Bounds));
	TestTrue(TEXT("the needle is gone: nothing reaches below the back's setback"), Bounds.Min.Y > -2125.1080 + 150.0);
	TestTrue(TEXT("simple"), DreamCity::Polygon::IsSimple(Set.Points));
	const double Area = DreamCity::Polygon::SignedArea(Set.Points);
	TestTrue(FString::Printf(TEXT("about the lot less its setbacks: %.1f m2"), Area / 1e4), Area > 180e4 && Area < 240e4);
	for (const int32 Tag : { 0, 1, 4, 5 })
	{
		TestTrue(FString::Printf(TEXT("edge %d keeps its tag"), Tag), Set.Edges.Contains(Tag));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonStepTest, "DreamCity.Grammar.Polygon.EdgesAtDifferentDistancesThatRunOnAlmostStraightStep",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonStepTest::RunTest(const FString& Parameters)
{
	// Moved in by 90 cm and 2 m, the bottom's halves would meet 630 m away; they step where they meet instead.
	const FDreamCityTrackedPolygon L = BentL();
	FDreamCityTrackedPolygon In;
	if (TestTrue(TEXT("set back"), DreamCity::Polygon::Offset(L, { 90, 200, 100, 100, 100, 100, 100 }, In)))
	{
		TestTrue(FString::Printf(TEXT("within the L: %s"), *Describe(In)), BoundsOf(L.Points).IsInside(BoundsOf(In.Points)));
		TestTrue(TEXT("the near half 90 cm in"), HasPointNear(In, FVector2D(1000, 90), 1.0));
		TestTrue(TEXT("the far half 2 m in, from the same place"), HasPointNear(In, FVector2D(1000, 200), 1.0));
	}

	// Moved out, the same halves are mitred apart from the step too.
	FDreamCityTrackedPolygon Out;
	if (TestTrue(TEXT("grown"), DreamCity::Polygon::Offset(L, { -90, -200, -100, -100, -100, -100, -100 }, Out)))
	{
		TestTrue(FString::Printf(TEXT("no further out than its furthest edge: %s"), *Describe(Out)), BoundsOf(L.Points).ExpandBy(200.0 + 1.0).IsInside(BoundsOf(Out.Points)));
		TestTrue(TEXT("the near half 90 cm out"), HasPointNear(Out, FVector2D(1000, -90), 1.0));
		TestTrue(TEXT("the far half 2 m out"), HasPointNear(Out, FVector2D(1000, -200), 1.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonConvexOutTest, "DreamCity.Grammar.Polygon.AConvexFootprintGrownStepsWhereItsEdgesRunOnAlmostStraight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonConvexOutTest::RunTest(const FString& Parameters)
{
	// A lot 5 m wide and 30 m long a city cut, convex, its long east side bending a little where its two parts meet; a
	// building's floor plates grown out of it 1.6 m at the front, the back and the upper half of that side and 1.1 m at the
	// others. The bent side's halves, grown by different distances, would meet 200 m off; they step instead.
	const FDreamCityTrackedPolygon Lot = Tagged({ FVector2D(-34398, 38948), FVector2D(-34378, 39423), FVector2D(-34900, 39445), FVector2D(-34900, 38890),
		FVector2D(-34900, 36574), FVector2D(-34510, 36425) });
	TestTrue(TEXT("the lot winds counter-clockwise"), DreamCity::Polygon::SignedArea(Lot.Points) > 0);
	TestTrue(TEXT("and is convex"), DreamCity::Polygon::IsConvex(Lot.Points));
	FDreamCityTrackedPolygon Grown;
	if (TestTrue(TEXT("grown"), DreamCity::Polygon::Offset(Lot, { -160, -160, -110, -110, -160, -110 }, Grown)))
	{
		TestTrue(FString::Printf(TEXT("no further out than twice its furthest edge: %s"), *Describe(Grown)), BoundsOf(Lot.Points).ExpandBy(2.0 * 160.0 + 1.0).IsInside(BoundsOf(Grown.Points)));
		TestTrue(TEXT("simple"), DreamCity::Polygon::IsSimple(Grown.Points));
		TestTrue(TEXT("and round the lot"), DreamCity::Polygon::SignedArea(Grown.Points) > DreamCity::Polygon::SignedArea(Lot.Points));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonCornerTest, "DreamCity.Grammar.Polygon.ACornerWhoseOneSideStaysLosesTheMitre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonCornerTest::RunTest(const FString& Parameters)
{
	// Only the edge from (600, 700) down to (300, 320) moves, by 1.5 m. Along the top, which stays, the footprint
	// gives up as far as that edge's distance reaches: 1.5 m / sin(51.7 deg) past the corner.
	const FDreamCityTrackedPolygon Plan = Tagged({ FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 700), FVector2D(600, 700), FVector2D(300, 320), FVector2D(0, 520) });
	FDreamCityTrackedPolygon Set;
	if (!TestTrue(TEXT("set back"), DreamCity::Polygon::Offset(Plan, { 0, 0, 0, 150, 0, 0 }, Set)))
	{
		return false;
	}
	const FVector2D Direction = (FVector2D(300, 320) - FVector2D(600, 700)).GetSafeNormal();
	const double Reach = 150.0 / FMath::Abs(Direction.Y);
	TestTrue(FString::Printf(TEXT("the top ends %.1f cm past the corner: %s"), Reach, *Describe(Set)), HasPointNear(Set, FVector2D(600 + Reach, 700), 0.1));
	TestFalse(TEXT("the corner itself is gone"), HasPointNear(Set, FVector2D(600, 700), 1.0));
	const FVector2D Normal(-Direction.Y, Direction.X);
	TestTrue(TEXT("and nothing is nearer the moved edge than 1.5 m"), !Set.Points.ContainsByPredicate([&](const FVector2D& Point)
	{
		const double Along = FVector2D::DotProduct(Point - FVector2D(600, 700), Direction);
		return Along > -1.0 && Along < 484.0 && FVector2D::DotProduct(Point - FVector2D(600, 700), Normal) < 150.0 - 1e-3;
	}));
	TestEqual(TEXT("the top keeps its tag"), Set.Edges[Set.Points.IndexOfByPredicate([&](const FVector2D& Point) { return FVector2D::Distance(Point, FVector2D(2000, 700)) < 1e-3; })], 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonSpikeTest, "DreamCity.Grammar.Polygon.ASpikeEnclosesNothingAndIsTakenOutOfAnOffset",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonSpikeTest::RunTest(const FString& Parameters)
{
	// A roof a city's flats were given: its front 1.9 m in from its lot's, but its east side running on straight back down to
	// the lot's front and up again -- a spike. Grown 1.2 m for an eave, it was left with nothing.
	const FDreamCityTrackedPolygon Roof = Tagged({ FVector2D(0.0, 193.5071), FVector2D(1439.3409, 193.5071), FVector2D(1439.3409, 0.0),
		FVector2D(1439.3409, 2295.7394), FVector2D(1296.0853, 2363.4290), FVector2D(0.0, 2363.4290) });
	const auto Spiked = [](const FDreamCityTrackedPolygon& Polygon)
	{
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D In = Polygon.Points[Index] - Polygon.Points[(Index + Polygon.Num() - 1) % Polygon.Num()];
			const FVector2D Out = Polygon.Points[(Index + 1) % Polygon.Num()] - Polygon.Points[Index];
			if (FVector2D::DotProduct(In, Out) < 0.0 && FMath::Abs(In.X * Out.Y - In.Y * Out.X) <= 1e-6 * In.Size() * Out.Size())
			{
				return true;
			}
		}
		return false;
	};
	FDreamCityTrackedPolygon Eave;
	if (TestTrue(TEXT("grown"), DreamCity::Polygon::Offset(Roof, { -120, -120, -120, -120, -120, -120 }, Eave)))
	{
		TestFalse(FString::Printf(TEXT("with no spike: %s"), *Describe(Eave)), Spiked(Eave));
		TestTrue(TEXT("round the roof, not round its spike"), FMath::IsNearlyEqual(BoundsOf(Eave.Points).Min.Y, 193.5071 - 120.0, 1.0));
		TestTrue(TEXT("simple"), DreamCity::Polygon::IsSimple(Eave.Points));
		TestTrue(TEXT("its east side keeps the tag of the edge that ran on"), Eave.Edges.Contains(2));
	}
	FDreamCityTrackedPolygon Set;
	if (TestTrue(TEXT("set back"), DreamCity::Polygon::Offset(Roof, { 100, 100, 100, 100, 100, 100 }, Set)))
	{
		TestFalse(FString::Printf(TEXT("with no spike: %s"), *Describe(Set)), Spiked(Set));
		TestTrue(TEXT("a metre in from the roof's front"), FMath::IsNearlyEqual(BoundsOf(Set.Points).Min.Y, 193.5071 + 100.0, 1.0));
	}

	// Its lot, the front set back 1.9 m and the stretch of its east side shared with the next lot, as long, not at all: what
	// is set back has no spike either.
	const FDreamCityTrackedPolygon Lot = Tagged({ FVector2D(0.0, 0.0), FVector2D(1439.3409, 0.0), FVector2D(1439.3409, 193.5071),
		FVector2D(1439.3409, 2295.7394), FVector2D(1296.0853, 2363.4290), FVector2D(0.0, 2363.4290) });
	FDreamCityTrackedPolygon Footprint;
	if (TestTrue(TEXT("the lot set back"), DreamCity::Polygon::Offset(Lot, { 193.5071, 0, 2, 2, 2, 2 }, Footprint)))
	{
		TestFalse(FString::Printf(TEXT("with no spike: %s"), *Describe(Footprint)), Spiked(Footprint));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonNeckTest, "DreamCity.Grammar.Polygon.GrownAtTheFrontAndSetInAcrossANeckItKeepsItsLargerPart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonNeckTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	using ECategory = EDreamCityEdgeCategory;
	// A lot a city laid out, a notch in from its back reaching to within 2 cm of its side; a canopy grown out of it 2.4 m at
	// the front and set in 2 cm at its sides and back, which cuts it in two there. It used to be left with nothing.
	const TCHAR* const Source = TEXT(R"DCG(grammar Canopy
{
    Lot    -> Base Canopy
    Base   -> poly(Material = "base")
    Canopy -> setback(Street = -2.4m, Sides = 2cm, Rear = 2cm) poly(Material = "canopy")
}
)DCG");
	FDreamCityLot Lot = MakeLot(TEXT("Canopy"), { FVector2D(-110011.86, -10105.71), FVector2D(-109849.32, -11345.92), FVector2D(-107271.36, -11008.05),
		FVector2D(-107391.83, -10088.93), FVector2D(-108670.08, -10940.72), FVector2D(-109289.58, -10011.04) }, { ECategory::Front, ECategory::Side,
		ECategory::Back, ECategory::Side, ECategory::Back, ECategory::Side }, 1979.39);
	Lot.Values.Add(TEXT("street_setback"), 200);
	Lot.Values.Add(TEXT("side_setback"), 150);
	Lot.Values.Add(TEXT("rear_setback"), 400);
	Lot.Values.Add(TEXT("coverage"), 0.573874);
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Canopy"), Grammar))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	TestEqual(FString::Printf(TEXT("no diagnostics: %s"), *DescribeDiagnostics(Output.Diagnostics)), Output.Diagnostics.Num(), 0);
	const auto Find = [&Output](const TCHAR* Material)
	{
		TArray<FVector2D> Points;
		for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			for (const FVector& Point : Polygon.Material == Material ? Polygon.Points : TArray<FVector>())
			{
				Points.Emplace(Point);
			}
		}
		return Points;
	};
	const TArray<FVector2D> Base = Find(TEXT("base"));
	const TArray<FVector2D> Canopy = Find(TEXT("canopy"));
	if (!TestTrue(TEXT("a canopy"), Canopy.Num() >= 3 && Base.Num() >= 3))
	{
		return false;
	}
	TestTrue(TEXT("simple"), DreamCity::Polygon::IsSimple(Canopy));
	// The larger part, the one along the street, its front grown 2.4 m out of the footprint's.
	const double Area = FMath::Abs(DreamCity::Polygon::SignedArea(Canopy));
	TestTrue(FString::Printf(TEXT("the larger part, grown: %.1f m2 of the footprint's %.1f m2"), Area / 1e4, FMath::Abs(DreamCity::Polygon::SignedArea(Base)) / 1e4),
		Area > 60e4 && Area < FMath::Abs(DreamCity::Polygon::SignedArea(Base)));
	const FVector2D Front = (FVector2D(-109849.32, -11345.92) - FVector2D(-110011.86, -10105.71)).GetSafeNormal();
	const FVector2D Inward(-Front.Y, Front.X);
	const auto Nearest = [&Inward](const TArray<FVector2D>& Points)
	{
		double Least = TNumericLimits<double>::Max();
		for (const FVector2D& Point : Points)
		{
			Least = FMath::Min(Least, FVector2D::DotProduct(Point - FVector2D(-110011.86, -10105.71), Inward));
		}
		return Least;
	};
	TestTrue(FString::Printf(TEXT("its front 2.4 m out of the footprint's: %.1f cm"), Nearest(Base) - Nearest(Canopy)), FMath::IsNearlyEqual(Nearest(Base) - Nearest(Canopy), 240.0, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPolygonInradiusTest, "DreamCity.Grammar.Polygon.TheInradiusIsTheLargestCircleAPolygonHolds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPolygonInradiusTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const auto Near = [this](const TCHAR* What, const double Got, const double Expected)
	{
		TestTrue(FString::Printf(TEXT("%s: %.2f, not %.2f"), What, Got, Expected), FMath::IsNearlyEqual(Got, Expected, 1.0));
	};
	Near(TEXT("a rectangle 10 m by 6 m"), DreamCity::Polygon::Inradius({ FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 600), FVector2D(0, 600) }), 300.0);
	// An L, its arms 4 m wide: in its corner, a circle touching both outer sides and the inner corner.
	Near(TEXT("an L"), DreamCity::Polygon::Inradius({ FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 400), FVector2D(400, 400), FVector2D(400, 2000),
		FVector2D(0, 2000) }), 400.0 / (2.0 + UE_SQRT_2) * 2.0);
	Near(TEXT("a triangle 3, 4, 5 m"), DreamCity::Polygon::Inradius({ FVector2D(0, 0), FVector2D(400, 0), FVector2D(0, 300) }), 100.0);

	// A city's footprint, bent round its neighbour, 26 m and more across its box and nowhere wide: a tower 4 m in from it
	// leaves nothing, as a grammar that asks can tell.
	const TArray<FVector2D> Bent = { FVector2D(41503.42, 18729.15), FVector2D(42131.57, 17453.06), FVector2D(42579.17, 16134.43), FVector2D(43063.21, 16513.51),
		FVector2D(41853.08, 18058.68), FVector2D(43790.36, 19575.90), FVector2D(44124.24, 19149.58), FVector2D(43994.83, 19463.88), FVector2D(44179.39, 19539.87),
		FVector2D(43969.25, 19942.95), FVector2D(42722.28, 19329.13) };
	const double Room = DreamCity::Polygon::Inradius(Bent);
	TestTrue(FString::Printf(TEXT("no room for a tower 4 m in: %.1f cm"), Room), Room > 200.0 && Room < 400.0);
	FDreamCityTrackedPolygon Footprint;
	Footprint.Points = Bent;
	for (int32 Index = 0; Index < Bent.Num(); ++Index)
	{
		Footprint.Edges.Add(Index);
	}
	FDreamCityTrackedPolygon Tower;
	TArray<double> In;
	In.Init(Room + 5.0, Bent.Num());
	TestFalse(TEXT("set in a little more than that, nothing is left"), DreamCity::Polygon::Offset(Footprint, In, Tower));
	In.Init(Room - 5.0, Bent.Num());
	TestTrue(TEXT("a little less, something is"), DreamCity::Polygon::Offset(Footprint, In, Tower));

	const TCHAR* const Source = TEXT(R"DCG(grammar Tower
{
    Lot  -> extrude(70m) Mass
    Mass when scope.inradius > 4m -> offset(-4m) comp(Faces) { Top: Cap }
    Mass -> comp(Faces) { Top: Cap }
    Cap  -> poly(Material = "roof")
}
)DCG");
	FDreamCityGrammarIR Grammar;
	if (CompileGrammar(*this, Source, TEXT("Tower"), Grammar))
	{
		const FDreamCityGrammarOutput Narrow = ExpandForTest(MakeLot(TEXT("Narrow"), Bent, {}, 7000.0), Grammar, FDreamCityKit());
		TestEqual(FString::Printf(TEXT("the bent lot asks and builds no tower: %s"), *DescribeDiagnostics(Narrow.Diagnostics)), Narrow.Diagnostics.Num(), 0);
		TestEqual(TEXT("its roof whole"), Narrow.Polygons.Num(), 1);
		const FDreamCityGrammarOutput Wide = ExpandForTest(MakeRectLot(TEXT("Wide"), FVector2D(0, 0), 0, 3000, 3000, 7000), Grammar, FDreamCityKit());
		if (TestEqual(TEXT("a wide lot builds its tower"), Wide.Polygons.Num(), 1))
		{
			FBox2D Roof(ForceInit);
			for (const FVector& Point : Wide.Polygons[0].Points)
			{
				Roof += FVector2D(Point);
			}
			TestTrue(FString::Printf(TEXT("4 m in: %s"), *Roof.ToString()), FMath::IsNearlyEqual(Roof.GetSize().X, 2200.0, 1.0));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
