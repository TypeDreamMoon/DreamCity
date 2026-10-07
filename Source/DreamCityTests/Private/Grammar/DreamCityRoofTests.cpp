// Copyright DreamMoon. All Rights Reserved.

// The roof solver: hip and gable roofs over a rectangle, regular pentagons and hexagons meeting at one apex, a
// trapezoid, a rectangle shrinking continuously into a square pyramid, per-edge pitches, overhangs, and an L shape
// that falls back to a flat roof with a warning. Every facet is checked against the closed form it comes from.

#include "DreamCityDcgCompiler.h"
#include "DreamCityPolygon.h"
#include "DreamCityRoof.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoofTests
{
	using namespace DreamCityTests::Grammar;

	TArray<FVector2D> RectanglePlan(const double Width, const double Depth)
	{
		return { FVector2D(0, 0), FVector2D(Width, 0), FVector2D(Width, Depth), FVector2D(0, Depth) };
	}

	TArray<FVector2D> RegularPlan(const int32 Sides, const double Radius)
	{
		TArray<FVector2D> Points;
		for (int32 Index = 0; Index < Sides; ++Index)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Index / Sides - UE_DOUBLE_PI / 2.0;
			Points.Emplace(Radius * FMath::Cos(Angle), Radius * FMath::Sin(Angle));
		}
		return Points;
	}

	TArray<FDreamCityRoofEdge> RoofEdgesOf(const int32 Count, const double Pitch, const double Overhang = 0)
	{
		TArray<FDreamCityRoofEdge> Result;
		Result.SetNum(Count);
		for (FDreamCityRoofEdge& Edge : Result)
		{
			Edge.Pitch = Pitch;
			Edge.Overhang = Overhang;
		}
		return Result;
	}

	int32 CountLines(const FDreamCityRoofResult& Roof, const EDreamCityRoofLineKind Kind)
	{
		int32 Count = 0;
		for (const FDreamCityRoofLine& Line : Roof.Lines)
		{
			Count += Line.Kind == Kind ? 1 : 0;
		}
		return Count;
	}

	int32 CountFaces(const FDreamCityRoofResult& Roof, const bool bGable)
	{
		int32 Count = 0;
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			Count += Face.bGable == bGable ? 1 : 0;
		}
		return Count;
	}

	/** Each facet lies on its own plane, which is the lowest of all at every one of its points (its corners and its
	 *  centroid); together the facets cover the domain once. */
	void CheckAgainstClosedForm(FAutomationTestBase& Test, const TCHAR* What, const TArray<FVector2D>& Polygon, const TArray<FDreamCityRoofEdge>& RoofEdges,
		const FDreamCityRoofResult& Roof, const double DomainArea)
	{
		double Covered = 0;
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			if (Face.bGable)
			{
				continue;
			}
			TArray<FVector2D> Plan;
			for (const FVector& Point : Face.Points)
			{
				Plan.Emplace(Point.X, Point.Y);
				const double Expected = DreamCity::Roof::HeightAt(Polygon, RoofEdges, Plan.Last());
				if (!FMath::IsNearlyEqual(Point.Z, Expected, 1e-6))
				{
					Test.AddError(FString::Printf(TEXT("%s: facet of edge %d has a corner at %.6f, the closed form says %.6f"), What, Face.Edge, Point.Z, Expected));
				}
			}
			Covered += DreamCity::Polygon::SignedArea(Plan);
			const FVector2D Centre = DreamCity::Polygon::Centroid(Plan);
			// The plane through the facet's first corner, with its normal, at the centroid.
			const FVector& Origin = Face.Points[0];
			const double OnPlane = Origin.Z - (Face.Normal.X * (Centre.X - Origin.X) + Face.Normal.Y * (Centre.Y - Origin.Y)) / Face.Normal.Z;
			const double Expected = DreamCity::Roof::HeightAt(Polygon, RoofEdges, Centre);
			if (!FMath::IsNearlyEqual(OnPlane, Expected, 1e-6))
			{
				Test.AddError(FString::Printf(TEXT("%s: facet of edge %d is not the lowest plane at its centroid (%.6f against %.6f)"), What, Face.Edge, OnPlane, Expected));
			}
		}
		Test.TestEqual(FString::Printf(TEXT("%s: the facets cover the domain once"), What), Covered, DomainArea, 1e-3);
	}
}

using namespace DreamCityRoofTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofHipTest, "DreamCity.Grammar.Roof.ARectangleHipsWithARidgeAndFourFacets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofHipTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Polygon = RectanglePlan(1000, 600);
	const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(4, 30);
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
	const double Top = 300.0 * FMath::Tan(FMath::DegreesToRadians(30.0));

	TestFalse(TEXT("pitched"), Roof.bFlat);
	TestEqual(TEXT("four facets"), CountFaces(Roof, false), 4);
	TestEqual(TEXT("no gable ends"), CountFaces(Roof, true), 0);
	TestEqual(TEXT("one ridge"), CountLines(Roof, EDreamCityRoofLineKind::Ridge), 1);
	TestEqual(TEXT("four hips"), CountLines(Roof, EDreamCityRoofLineKind::Hip), 4);
	for (const FDreamCityRoofLine& Line : Roof.Lines)
	{
		if (Line.Kind == EDreamCityRoofLineKind::Ridge)
		{
			TestEqual(TEXT("the ridge is 1000 - 600 long"), FVector::Distance(Line.A, Line.B), 400.0, 1e-6);
			TestEqual(TEXT("at half the depth times tan(30)"), Line.A.Z, Top, 1e-6);
			TestEqual(TEXT("down the middle"), Line.A.Y, 300.0, 1e-6);
			TestTrue(TEXT("between the long sides"), Line.EdgeA == 0 && Line.EdgeB == 2);
		}
	}
	TestEqual(TEXT("the long sides are trapezoids"), Roof.Faces[0].Points.Num(), 4);
	TestEqual(TEXT("the short sides are triangles"), Roof.Faces[1].Points.Num(), 3);
	CheckAgainstClosedForm(*this, TEXT("hip"), Polygon, RoofEdges, Roof, 600000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofGableTest, "DreamCity.Grammar.Roof.ARectangleGableHasTwoFacetsAndTwoGableEnds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofGableTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Polygon = RectanglePlan(1000, 600);
	TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(4, 30);
	RoofEdges[1].bGable = true;
	RoofEdges[3].Pitch = 90;
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
	const double Top = 300.0 * FMath::Tan(FMath::DegreesToRadians(30.0));

	TestEqual(TEXT("two facets"), CountFaces(Roof, false), 2);
	TestEqual(TEXT("two gable ends, one marked and one at 90 degrees"), CountFaces(Roof, true), 2);
	TestEqual(TEXT("one ridge"), CountLines(Roof, EDreamCityRoofLineKind::Ridge), 1);
	TestEqual(TEXT("no hips"), CountLines(Roof, EDreamCityRoofLineKind::Hip), 0);
	if (Roof.Lines.Num() == 1)
	{
		TestEqual(TEXT("the ridge runs the whole length"), FVector::Distance(Roof.Lines[0].A, Roof.Lines[0].B), 1000.0, 1e-6);
	}
	for (const FDreamCityRoofFace& Face : Roof.Faces)
	{
		if (!Face.bGable)
		{
			TestEqual(TEXT("a facet is a rectangle"), Face.Points.Num(), 4);
			continue;
		}
		TestEqual(TEXT("a gable end is a triangle"), Face.Points.Num(), 3);
		TestEqual(TEXT("whose apex is the ridge"), Face.Points[2].Z, Top, 1e-6);
		TestEqual(TEXT("standing on its edge"), Face.Normal.Z, 0.0, 1e-12);
	}
	CheckAgainstClosedForm(*this, TEXT("gable"), Polygon, RoofEdges, Roof, 600000.0);

	// A steeper front pushes the ridge back: tan 45 * y = tan 30 * (600 - y).
	TArray<FDreamCityRoofEdge> Uneven = RoofEdges;
	Uneven[0].Pitch = 45;
	const FDreamCityRoofResult Shifted = DreamCity::Roof::Solve(Polygon, Uneven);
	const double Tan30 = FMath::Tan(FMath::DegreesToRadians(30.0));
	const double RidgeY = 600.0 * Tan30 / (1.0 + Tan30);
	if (TestEqual(TEXT("still one ridge"), Shifted.Lines.Num(), 1))
	{
		TestEqual(TEXT("the ridge moves towards the shallower side"), Shifted.Lines[0].A.Y, RidgeY, 1e-6);
		TestEqual(TEXT("and stands as high as the steep side rises to it"), Shifted.Lines[0].A.Z, RidgeY, 1e-6);
	}
	CheckAgainstClosedForm(*this, TEXT("uneven gable"), Polygon, Uneven, Shifted, 600000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofRegularTest, "DreamCity.Grammar.Roof.RegularPentagonAndHexagonMeetAtOneApex",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofRegularTest::RunTest(const FString& Parameters)
{
	for (const int32 Sides : { 5, 6 })
	{
		const TArray<FVector2D> Polygon = RegularPlan(Sides, 500);
		const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(Sides, 35);
		const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
		const double Apothem = 500.0 * FMath::Cos(UE_DOUBLE_PI / Sides);
		const double Apex = Apothem * FMath::Tan(FMath::DegreesToRadians(35.0));
		const FString Name = FString::Printf(TEXT("%d sides"), Sides);

		TestEqual(Name + TEXT(": one facet per side"), CountFaces(Roof, false), Sides);
		TestEqual(Name + TEXT(": no ridge"), CountLines(Roof, EDreamCityRoofLineKind::Ridge), 0);
		TestEqual(Name + TEXT(": one hip per corner"), CountLines(Roof, EDreamCityRoofLineKind::Hip), Sides);
		double Highest = 0;
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			TestEqual(Name + TEXT(": every facet is a triangle"), Face.Points.Num(), 3);
			for (const FVector& Point : Face.Points)
			{
				Highest = FMath::Max(Highest, Point.Z);
			}
		}
		TestEqual(Name + TEXT(": the apex is the apothem times tan(pitch)"), Highest, Apex, 1e-6);
		CheckAgainstClosedForm(*this, *Name, Polygon, RoofEdges, Roof, DreamCity::Polygon::SignedArea(Polygon));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofTrapezoidTest, "DreamCity.Grammar.Roof.ATrapezoidHipsAlongItsMiddle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofTrapezoidTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Polygon = { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(900, 400), FVector2D(300, 400) };
	const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(4, 30);
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
	TestEqual(TEXT("four facets"), CountFaces(Roof, false), 4);
	TestEqual(TEXT("one ridge"), CountLines(Roof, EDreamCityRoofLineKind::Ridge), 1);
	TestEqual(TEXT("four hips"), CountLines(Roof, EDreamCityRoofLineKind::Hip), 4);
	for (const FDreamCityRoofLine& Line : Roof.Lines)
	{
		if (Line.Kind == EDreamCityRoofLineKind::Ridge)
		{
			TestEqual(TEXT("the ridge is centred"), (Line.A.X + Line.B.X) * 0.5, 600.0, 1e-6);
		}
	}
	CheckAgainstClosedForm(*this, TEXT("trapezoid"), Polygon, RoofEdges, Roof, DreamCity::Polygon::SignedArea(Polygon));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofPyramidTest, "DreamCity.Grammar.Roof.ARectangleBecomesAPyramidAsItBecomesSquare",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofPyramidTest::RunTest(const FString& Parameters)
{
	// The ridge of a hip roof is its length minus its depth, so it shrinks with the difference and is gone at zero:
	// no jump between a nearly square roof and a pyramid.
	for (const double Extra : { 100.0, 10.0, 1.0, 0.1 })
	{
		const TArray<FVector2D> Polygon = RectanglePlan(600 + Extra, 600);
		const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdgesOf(4, 40));
		const FString Name = FString::Printf(TEXT("600 + %g by 600"), Extra);
		if (TestEqual(Name + TEXT(": one ridge"), CountLines(Roof, EDreamCityRoofLineKind::Ridge), 1))
		{
			for (const FDreamCityRoofLine& Line : Roof.Lines)
			{
				if (Line.Kind == EDreamCityRoofLineKind::Ridge)
				{
					TestEqual(Name + TEXT(": the ridge is as long as the difference"), FVector::Distance(Line.A, Line.B), Extra, 1e-6);
				}
			}
		}
	}

	const TArray<FVector2D> Square = RectanglePlan(600, 600);
	const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(4, 40);
	const FDreamCityRoofResult Pyramid = DreamCity::Roof::Solve(Square, RoofEdges);
	TestEqual(TEXT("a square: four triangles"), CountFaces(Pyramid, false), 4);
	TestEqual(TEXT("a square: no ridge"), CountLines(Pyramid, EDreamCityRoofLineKind::Ridge), 0);
	TestEqual(TEXT("a square: four hips"), CountLines(Pyramid, EDreamCityRoofLineKind::Hip), 4);
	for (const FDreamCityRoofLine& Line : Pyramid.Lines)
	{
		const FVector Apex = Line.A.Z > Line.B.Z ? Line.A : Line.B;
		TestTrue(TEXT("every hip ends at the apex over the centre"), Apex.Equals(FVector(300, 300, 300.0 * FMath::Tan(FMath::DegreesToRadians(40.0))), 1e-6));
	}
	CheckAgainstClosedForm(*this, TEXT("pyramid"), Square, RoofEdges, Pyramid, 360000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofOverhangTest, "DreamCity.Grammar.Roof.OverhangsCarryTheSlopesPastTheEaves",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofOverhangTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Polygon = RectanglePlan(1000, 600);
	const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(4, 45, 50);
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
	double Lowest = TNumericLimits<double>::Max();
	double Highest = -TNumericLimits<double>::Max();
	for (const FDreamCityRoofFace& Face : Roof.Faces)
	{
		for (const FVector& Point : Face.Points)
		{
			Lowest = FMath::Min(Lowest, Point.Z);
			Highest = FMath::Max(Highest, Point.Z);
		}
	}
	TestEqual(TEXT("at 45 degrees the eave drops as far as it reaches out"), Lowest, -50.0, 1e-6);
	TestEqual(TEXT("the ridge does not move"), Highest, 300.0, 1e-6);
	CheckAgainstClosedForm(*this, TEXT("overhang"), Polygon, RoofEdges, Roof, 1100.0 * 700.0);

	// Rakes overhang too: a gable roof reaches past its gable ends, the walls under them stay on the footprint.
	TArray<FDreamCityRoofEdge> Gabled = RoofEdges;
	Gabled[1].bGable = true;
	Gabled[3].bGable = true;
	const FDreamCityRoofResult Rake = DreamCity::Roof::Solve(Polygon, Gabled);
	for (const FDreamCityRoofFace& Face : Rake.Faces)
	{
		for (const FVector& Point : Face.Points)
		{
			if (Face.bGable)
			{
				TestTrue(TEXT("a gable end stands on the footprint"), FMath::IsNearlyEqual(Point.X, 0.0, 1e-6) || FMath::IsNearlyEqual(Point.X, 1000.0, 1e-6));
			}
		}
	}
	CheckAgainstClosedForm(*this, TEXT("rake"), Polygon, Gabled, Rake, 1100.0 * 700.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofShedTest, "DreamCity.Grammar.Roof.AShedRoofRisesFromItsOnlyPitchedEdge",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofShedTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Polygon = RectanglePlan(1000, 600);
	TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(4, 15);
	RoofEdges[1].bGable = true;
	RoofEdges[2].bGable = true;
	RoofEdges[3].bGable = true;
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
	const double Top = 600.0 * FMath::Tan(FMath::DegreesToRadians(15.0));
	TestEqual(TEXT("one facet"), CountFaces(Roof, false), 1);
	TestEqual(TEXT("three walls under it"), CountFaces(Roof, true), 3);
	TestEqual(TEXT("no ridge or hip"), Roof.Lines.Num(), 0);
	for (const FDreamCityRoofFace& Face : Roof.Faces)
	{
		if (Face.bGable && Face.Edge == 2)
		{
			TestEqual(TEXT("the back wall is a rectangle"), Face.Points.Num(), 4);
			TestEqual(TEXT("as tall as the roof's high edge"), Face.Points[2].Z, Top, 1e-6);
		}
		else if (Face.bGable)
		{
			TestEqual(TEXT("a side wall is a triangle"), Face.Points.Num(), 3);
		}
	}
	CheckAgainstClosedForm(*this, TEXT("shed"), Polygon, RoofEdges, Roof, 600000.0);

	// No edge left to slope: flat, and said so.
	TArray<FDreamCityRoofEdge> AllGables = RoofEdges;
	AllGables[0].bGable = true;
	const FDreamCityRoofResult Flat = DreamCity::Roof::Solve(Polygon, AllGables);
	TestTrue(TEXT("every edge a gable: flat"), Flat.bFlat);
	TestEqual(TEXT("and why"), static_cast<int32>(Flat.Fallback), static_cast<int32>(EDreamCityRoofFallback::NoPitchedEdge));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofConcaveTest, "DreamCity.Grammar.Roof.AnLShapeFallsBackToFlatWithAWarning",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofConcaveTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> LShape = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 400), FVector2D(400, 400), FVector2D(400, 1000), FVector2D(0, 1000) };
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(LShape, RoofEdgesOf(6, 30));
	TestTrue(TEXT("flat"), Roof.bFlat);
	TestEqual(TEXT("because the footprint is concave"), static_cast<int32>(Roof.Fallback), static_cast<int32>(EDreamCityRoofFallback::Concave));
	if (TestEqual(TEXT("one face"), Roof.Faces.Num(), 1))
	{
		TestEqual(TEXT("the footprint itself"), Roof.Faces[0].Points.Num(), 6);
	}

	// Through a grammar, the fallback is a warning at the roof operator.
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, TEXT("grammar L {\n  Lot -> extrude(3m) Mass\n  Mass -> roof(Pitch = 30deg) Roof\n  Roof -> poly(Material = \"/Game/M_Roof\")\n}"), TEXT("L"), Grammar))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeLot(TEXT("L"), LShape, { EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side,
		EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side }, 300);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	TestTrue(FString::Printf(TEXT("DCG5030 at the roof operator:\n%s"), *DescribeDiagnostics(Output.Diagnostics)),
		HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::RoofConcave, 3, 11));
	if (TestEqual(TEXT("one roof polygon"), Output.Polygons.Num(), 1))
	{
		for (const FVector& Point : Output.Polygons[0].Points)
		{
			TestEqual(TEXT("level with the top of the mass"), Point.Z, 300.0, 1e-6);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofNotchTest, "DreamCity.Grammar.Roof.ANotchedFootprintIsRoofedOverItsHull",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofNotchTest::RunTest(const FString& Parameters)
{
	// A 10 m by 7 m house with a 1.5 m by 1 m notch out of a back corner: concave, but 99% of its hull.
	const TArray<FVector2D> Notched = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 600), FVector2D(850, 600), FVector2D(850, 700), FVector2D(0, 700) };
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, TEXT("grammar N {\n  Lot -> extrude(3m) Mass\n  Mass -> roof(Pitch = 30deg) Roof\n  Roof -> poly(Material = \"/Game/M_Roof\")\n}"), TEXT("N"), Grammar))
	{
		return false;
	}
	using ECategory = EDreamCityEdgeCategory;
	const FDreamCityLot Lot = MakeLot(TEXT("N"), Notched, { ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side, ECategory::Back, ECategory::Side }, 300);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	TestFalse(FString::Printf(TEXT("no flat-roof warning:\n%s"), *DescribeDiagnostics(Output.Diagnostics)), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::RoofConcave));
	double Top = TNumericLimits<double>::Lowest();
	for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
	{
		for (const FVector& Point : Polygon.Points)
		{
			Top = FMath::Max(Top, Point.Z);
		}
	}
	TestTrue(FString::Printf(TEXT("pitched: several facets (%d)"), Output.Polygons.Num()), Output.Polygons.Num() >= 4);
	// Hipped over the 10 m by 7 m hull at 30 degrees: the ridge stands 3.5 m * tan(30) above the eaves.
	TestEqual(TEXT("its ridge as the hull's"), Top, 300.0 + 350.0 * FMath::Tan(FMath::DegreesToRadians(30.0)), 1.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
