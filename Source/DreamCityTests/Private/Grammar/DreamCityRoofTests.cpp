// Copyright DreamMoon. All Rights Reserved.

// The roof solver: hip and gable roofs over a rectangle, regular pentagons and hexagons meeting at one apex, a
// trapezoid, a rectangle shrinking continuously into a square pyramid, per-edge pitches, overhangs. Every facet over a
// convex footprint is checked against the closed form it comes from -- and so is the skeleton's roof over each. Over a
// concave footprint the roof is its skeleton's: over a footprint all of right angles, at one pitch, as high at every point
// as the pitch makes its square distance to the outline; with gables, walls as high as the arms they close; at pitches of
// their own, facets meeting where they should; through a grammar, a valley over the reflex corner and no warning, and
// nothing over a notch. Every edge a gable, the roof runs along the longest; only every edge upright leaves it flat. Lots
// the library's cities roof, needles, jogs and notches narrower than their overhangs among them, each roofed once over.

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

namespace DreamCityRoofTests
{
	/** How high a roof stands over Point: the facet whose plan holds it, at its plane; lowest where two do. */
	double RoofAt(const FDreamCityRoofResult& Roof, const FVector2D& Point, bool& bFound)
	{
		double Height = TNumericLimits<double>::Max();
		bFound = false;
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			if (Face.bGable || Face.Points.Num() < 3)
			{
				continue;
			}
			TArray<FVector2D> Plan;
			for (const FVector& Corner : Face.Points)
			{
				Plan.Emplace(Corner.X, Corner.Y);
			}
			if (!DreamCity::Polygon::Contains(Plan, Point))
			{
				continue;
			}
			const FVector& Origin = Face.Points[0];
			Height = FMath::Min(Height, Origin.Z - (Face.Normal.X * (Point.X - Origin.X) + Face.Normal.Y * (Point.Y - Origin.Y)) / Face.Normal.Z);
			bFound = true;
		}
		return Height;
	}

	/** The square distance from a point inside a footprint all of right angles to its outline: what the skeleton of such
	 *  a footprint lifts each point by, at one pitch. */
	double SquareDistance(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D A = Polygon[Index];
			const FVector2D B = Polygon[(Index + 1) % Polygon.Num()];
			const FVector2D Low(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y));
			const FVector2D High(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y));
			const double Across = FMath::Max3(0.0, Low.X - Point.X, Point.X - High.X);
			const double Up = FMath::Max3(0.0, Low.Y - Point.Y, Point.Y - High.Y);
			Nearest = FMath::Min(Nearest, FMath::Max(Across, Up));
		}
		return Nearest;
	}

	double DomainArea(const TArray<FVector2D>& Polygon, const TArray<FDreamCityRoofEdge>& RoofEdges)
	{
		FDreamCityTrackedPolygon Footprint;
		Footprint.Points = Polygon;
		TArray<double> Inward;
		for (int32 Edge = 0; Edge < Polygon.Num(); ++Edge)
		{
			Footprint.Edges.Add(Edge);
			Inward.Add(-RoofEdges[Edge].Overhang);
		}
		FDreamCityTrackedPolygon Domain;
		return DreamCity::Polygon::Offset(Footprint, Inward, Domain) ? DreamCity::Polygon::SignedArea(Domain.Points) : DreamCity::Polygon::SignedArea(Polygon);
	}

	/** How many facets' plans hold a point. */
	int32 CountRoofsOver(const FDreamCityRoofResult& Roof, const FVector2D& Point)
	{
		int32 Over = 0;
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			if (Face.bGable || Face.Points.Num() < 3)
			{
				continue;
			}
			TArray<FVector2D> Plan;
			for (const FVector& Corner : Face.Points)
			{
				Plan.Emplace(Corner.X, Corner.Y);
			}
			Over += DreamCity::Polygon::Contains(Plan, Point) ? 1 : 0;
		}
		return Over;
	}

	/** Whether a standing face rises at Point from Low to High: a step between two facets there. */
	bool StepsBetween(const FDreamCityRoofResult& Roof, const FVector2D& Point, const double Low, const double High)
	{
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			if (!Face.bGable || Face.Edge != INDEX_NONE)
			{
				continue;
			}
			double Bottom = TNumericLimits<double>::Max();
			double Top = TNumericLimits<double>::Lowest();
			for (const FVector& Corner : Face.Points)
			{
				if (FVector2D::Distance(FVector2D(Corner), Point) < 1e-2)
				{
					Bottom = FMath::Min(Bottom, Corner.Z);
					Top = FMath::Max(Top, Corner.Z);
				}
			}
			if (Bottom <= Low + 1e-3 && Top >= High - 1e-3)
			{
				return true;
			}
		}
		return false;
	}

	/** Where two facets share a corner, they stand as high there -- or a step rises between them there. */
	void CheckFacetsMeet(FAutomationTestBase& Test, const TCHAR* What, const FDreamCityRoofResult& Roof)
	{
		int32 Shared = 0;
		for (int32 First = 0; First < Roof.Faces.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Roof.Faces.Num(); ++Second)
			{
				if (Roof.Faces[First].bGable || Roof.Faces[Second].bGable)
				{
					continue;
				}
				for (const FVector& A : Roof.Faces[First].Points)
				{
					for (const FVector& B : Roof.Faces[Second].Points)
					{
						if (FVector2D::Distance(FVector2D(A), FVector2D(B)) < 1e-3)
						{
							++Shared;
							if (!FMath::IsNearlyEqual(A.Z, B.Z, 1e-3) && !StepsBetween(Roof, FVector2D(A), FMath::Min(A.Z, B.Z), FMath::Max(A.Z, B.Z)))
							{
								Test.AddError(FString::Printf(TEXT("%s: facets of edges %d and %d meet at (%.1f, %.1f) at %.4f and %.4f"), What, Roof.Faces[First].Edge,
									Roof.Faces[Second].Edge, A.X, A.Y, A.Z, B.Z));
							}
						}
					}
				}
			}
		}
		Test.TestTrue(FString::Printf(TEXT("%s: the facets meet at corners they share (%d)"), What, Shared), Shared > 0);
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

	// No edge that could slope: flat, and said so.
	const FDreamCityRoofResult Flat = DreamCity::Roof::Solve(Polygon, RoofEdgesOf(4, 90));
	TestTrue(TEXT("every edge upright: flat"), Flat.bFlat);
	TestEqual(TEXT("and why"), static_cast<int32>(Flat.Fallback), static_cast<int32>(EDreamCityRoofFallback::NoPitchedEdge));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofAllGablesTest, "DreamCity.Grammar.Roof.EveryEdgeAGableTheRoofRunsAlongTheLongest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofAllGablesTest::RunTest(const FString& Parameters)
{
	// A 10 m by 6 m rectangle, every edge a gable: the long edges slope, the short ends are the gables.
	const TArray<FVector2D> Polygon = RectanglePlan(1000, 600);
	TArray<FDreamCityRoofEdge> AllGables = RoofEdgesOf(4, 30);
	for (FDreamCityRoofEdge& Edge : AllGables)
	{
		Edge.bGable = true;
	}
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, AllGables);
	TestFalse(TEXT("not flat"), Roof.bFlat);
	TestEqual(TEXT("two facets"), CountFaces(Roof, false), 2);
	TestEqual(TEXT("two gable ends"), CountFaces(Roof, true), 2);
	for (const FDreamCityRoofFace& Face : Roof.Faces)
	{
		TestTrue(FString::Printf(TEXT("edge %d: the long edges slope, the short ends stand"), Face.Edge), Face.bGable == (Face.Edge == 1 || Face.Edge == 3));
	}
	if (TestEqual(TEXT("one ridge"), CountLines(Roof, EDreamCityRoofLineKind::Ridge), 1))
	{
		TestEqual(TEXT("along the length"), FVector::Distance(Roof.Lines[0].A, Roof.Lines[0].B), 1000.0, 1e-6);
		TestEqual(TEXT("as high as the depth makes it"), Roof.Lines[0].A.Z, 300.0 * FMath::Tan(FMath::DegreesToRadians(30.0)), 1e-6);
	}

	// Turned the other way, the same roof turned: the longest edge decides, not the first.
	const TArray<FVector2D> Upright = RectanglePlan(600, 1000);
	const FDreamCityRoofResult Turned = DreamCity::Roof::Solve(Upright, AllGables);
	for (const FDreamCityRoofFace& Face : Turned.Faces)
	{
		TestTrue(FString::Printf(TEXT("turned, edge %d"), Face.Edge), Face.bGable == (Face.Edge == 0 || Face.Edge == 2));
	}

	// Through a grammar, a lot all of Side edges under a gabled roof: pitched, and no warning.
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, TEXT("grammar G {\n  Lot -> extrude(3m) Mass\n  Mass -> roof(Pitch = 30deg, Gable = { Side }) Roof\n  Roof -> poly(Material = \"/Game/M_Roof\")\n}"), TEXT("G"), Grammar))
	{
		return false;
	}
	using ECategory = EDreamCityEdgeCategory;
	const FDreamCityLot Lot = MakeLot(TEXT("G"), Polygon, { ECategory::Side, ECategory::Side, ECategory::Side, ECategory::Side }, 300);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	TestFalse(FString::Printf(TEXT("no flat-roof warning:\n%s"), *DescribeDiagnostics(Output.Diagnostics)), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::RoofNoPitch));
	double Top = TNumericLimits<double>::Lowest();
	for (const FDreamCityGrammarPolygon& Out : Output.Polygons)
	{
		for (const FVector& Point : Out.Points)
		{
			Top = FMath::Max(Top, Point.Z);
		}
	}
	TestEqual(TEXT("its ridge above the eaves"), Top, 300.0 + 300.0 * FMath::Tan(FMath::DegreesToRadians(30.0)), 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofConcaveTest, "DreamCity.Grammar.Roof.AnLShapeIsRoofedByItsSkeletonWithAValley",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofConcaveTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> LShape = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 400), FVector2D(400, 400), FVector2D(400, 1000), FVector2D(0, 1000) };
	const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(6, 30);
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(LShape, RoofEdges);
	TestFalse(TEXT("pitched, not flat"), Roof.bFlat);
	TestEqual(TEXT("no fallback"), static_cast<int32>(Roof.Fallback), static_cast<int32>(EDreamCityRoofFallback::None));
	TestEqual(TEXT("a facet for each edge"), CountFaces(Roof, false), 6);
	TestEqual(TEXT("a valley over the reflex corner"), CountLines(Roof, EDreamCityRoofLineKind::Valley), 1);
	TestEqual(TEXT("a hip over each convex corner"), CountLines(Roof, EDreamCityRoofLineKind::Hip), 5);
	TestTrue(TEXT("and ridges along the arms"), CountLines(Roof, EDreamCityRoofLineKind::Ridge) >= 1);
	double Top = 0.0;
	for (const FDreamCityRoofFace& Face : Roof.Faces)
	{
		for (const FVector& Point : Face.Points)
		{
			Top = FMath::Max(Top, Point.Z);
		}
	}
	TestEqual(TEXT("its ridges halfway across the 4 m arms"), Top, 200.0 * FMath::Tan(FMath::DegreesToRadians(30.0)), 1e-3);

	// Through a grammar: pitched, and no warning. A grammar may hand the valley on.
	FDreamCityGrammarIR Valleys;
	TestTrue(TEXT("Valley is a roof's category to hand on"), CompileGrammar(*this, TEXT("grammar V {\n  Lot -> extrude(3m) Mass\n  Mass -> roof(Pitch = 30deg) Roof\n  Roof -> comp(Faces) { Top: Tile  Valley: Gutter }\n  Tile -> poly(Material = \"/Game/M_Roof\")\n  Gutter -> poly(Material = \"/Game/M_Gutter\")\n}"), TEXT("V"), Valleys));
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, TEXT("grammar L {\n  Lot -> extrude(3m) Mass\n  Mass -> roof(Pitch = 30deg) Roof\n  Roof -> poly(Material = \"/Game/M_Roof\")\n}"), TEXT("L"), Grammar))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeLot(TEXT("L"), LShape, { EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side,
		EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side }, 300);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	TestFalse(FString::Printf(TEXT("no flat-roof warning:\n%s"), *DescribeDiagnostics(Output.Diagnostics)), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::RoofConcave));
	TestTrue(FString::Printf(TEXT("pitched: a facet for each edge (%d polygons)"), Output.Polygons.Num()), Output.Polygons.Num() >= 6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofSkeletonConvexTest, "DreamCity.Grammar.Roof.TheSkeletonRoofsAConvexFootprintAsTheClosedFormDoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofSkeletonConvexTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* What;
		TArray<FVector2D> Polygon;
		TArray<FDreamCityRoofEdge> Edges;
	};
	TArray<FCase> Cases;
	Cases.Add({ TEXT("hip"), RectanglePlan(1000, 600), RoofEdgesOf(4, 30) });
	Cases.Add({ TEXT("hip with eaves"), RectanglePlan(1000, 600), RoofEdgesOf(4, 30, 40) });
	{
		TArray<FDreamCityRoofEdge> Gable = RoofEdgesOf(4, 35, 30);
		Gable[1].bGable = true;
		Gable[3].bGable = true;
		Cases.Add({ TEXT("gable"), RectanglePlan(1000, 600), Gable });
	}
	{
		TArray<FDreamCityRoofEdge> Mixed = RoofEdgesOf(4, 30);
		Mixed[0].Pitch = 45;
		Mixed[2].Pitch = 20;
		Cases.Add({ TEXT("pitches of their own"), RectanglePlan(900, 700), Mixed });
	}
	{
		TArray<FDreamCityRoofEdge> Shed = RoofEdgesOf(4, 15);
		Shed[1].bGable = true;
		Shed[2].bGable = true;
		Shed[3].bGable = true;
		Cases.Add({ TEXT("shed"), RectanglePlan(1000, 600), Shed });
	}
	Cases.Add({ TEXT("pentagon"), RegularPlan(5, 500), RoofEdgesOf(5, 30) });
	Cases.Add({ TEXT("hexagon with eaves"), RegularPlan(6, 500), RoofEdgesOf(6, 25, 30) });
	Cases.Add({ TEXT("trapezoid"), TArray<FVector2D>{ FVector2D(0, 0), FVector2D(1200, 0), FVector2D(900, 500), FVector2D(300, 500) }, RoofEdgesOf(4, 30) });
	for (const FCase& Case : Cases)
	{
		const FDreamCityRoofResult Closed = DreamCity::Roof::Solve(Case.Polygon, Case.Edges);
		const FDreamCityRoofResult Skeleton = DreamCity::Roof::SolveBySkeleton(Case.Polygon, Case.Edges);
		if (!TestEqual(FString::Printf(TEXT("%s: no fallback"), Case.What), static_cast<int32>(Skeleton.Fallback), static_cast<int32>(EDreamCityRoofFallback::None)))
		{
			continue;
		}
		CheckAgainstClosedForm(*this, Case.What, Case.Polygon, Case.Edges, Skeleton, DomainArea(Case.Polygon, Case.Edges));
		TestEqual(FString::Printf(TEXT("%s: as many facets"), Case.What), CountFaces(Skeleton, false), CountFaces(Closed, false));
		TestEqual(FString::Printf(TEXT("%s: as many gable ends"), Case.What), CountFaces(Skeleton, true), CountFaces(Closed, true));
		TestEqual(FString::Printf(TEXT("%s: as many ridges"), Case.What), CountLines(Skeleton, EDreamCityRoofLineKind::Ridge), CountLines(Closed, EDreamCityRoofLineKind::Ridge));
		TestEqual(FString::Printf(TEXT("%s: as many hips"), Case.What), CountLines(Skeleton, EDreamCityRoofLineKind::Hip), CountLines(Closed, EDreamCityRoofLineKind::Hip));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofSkeletonSquareTest, "DreamCity.Grammar.Roof.OverRightAnglesTheSkeletonLiftsEachPointByItsSquareDistance",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofSkeletonSquareTest::RunTest(const FString& Parameters)
{
	// Footprints all of right angles, at one pitch: the skeleton is the outline's square medial axis, so the roof stands at
	// tan(pitch) times each point's square distance to the outline.
	struct FCase
	{
		const TCHAR* What;
		TArray<FVector2D> Polygon;
	};
	const TArray<FCase> Cases = {
		{ TEXT("L"), { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 400), FVector2D(400, 400), FVector2D(400, 1000), FVector2D(0, 1000) } },
		{ TEXT("T"), { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1200, 400), FVector2D(800, 400), FVector2D(800, 1100), FVector2D(400, 1100), FVector2D(400, 400), FVector2D(0, 400) } },
		{ TEXT("U"), { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1200, 900), FVector2D(800, 900), FVector2D(800, 400), FVector2D(400, 400), FVector2D(400, 900), FVector2D(0, 900) } },
		{ TEXT("cross"), { FVector2D(400, 0), FVector2D(800, 0), FVector2D(800, 400), FVector2D(1200, 400), FVector2D(1200, 800), FVector2D(800, 800), FVector2D(800, 1200),
			FVector2D(400, 1200), FVector2D(400, 800), FVector2D(0, 800), FVector2D(0, 400), FVector2D(400, 400) } },
		{ TEXT("arms of two widths"), { FVector2D(0, 0), FVector2D(1400, 0), FVector2D(1400, 300), FVector2D(500, 300), FVector2D(500, 1200), FVector2D(0, 1200) } },
		{ TEXT("stairs"), { FVector2D(0, 0), FVector2D(1500, 0), FVector2D(1500, 300), FVector2D(1100, 300), FVector2D(1100, 650), FVector2D(700, 650), FVector2D(700, 1000), FVector2D(0, 1000) } },
	};
	const double Tan = FMath::Tan(FMath::DegreesToRadians(30.0));
	for (const FCase& Case : Cases)
	{
		const TArray<FDreamCityRoofEdge> RoofEdges = RoofEdgesOf(Case.Polygon.Num(), 30);
		const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Case.Polygon, RoofEdges);
		if (!TestFalse(FString::Printf(TEXT("%s: pitched"), Case.What), Roof.bFlat))
		{
			continue;
		}
		double Covered = 0.0;
		for (const FDreamCityRoofFace& Face : Roof.Faces)
		{
			TArray<FVector2D> Plan;
			for (const FVector& Point : Face.Points)
			{
				Plan.Emplace(Point.X, Point.Y);
			}
			Covered += Face.bGable ? 0.0 : DreamCity::Polygon::SignedArea(Plan);
		}
		TestEqual(FString::Printf(TEXT("%s: the facets cover it once"), Case.What), Covered, DreamCity::Polygon::SignedArea(Case.Polygon), 1.0);
		FBox2D Bounds(Case.Polygon);
		int32 Wrong = 0;
		int32 Checked = 0;
		double Worst = 0.0;
		for (double X = Bounds.Min.X + 17.0; X < Bounds.Max.X; X += 37.0)
		{
			for (double Y = Bounds.Min.Y + 13.0; Y < Bounds.Max.Y; Y += 41.0)
			{
				const FVector2D Point(X, Y);
				if (!DreamCity::Polygon::Contains(Case.Polygon, Point))
				{
					continue;
				}
				bool bFound = false;
				const double Height = RoofAt(Roof, Point, bFound);
				const double Expected = Tan * SquareDistance(Case.Polygon, Point);
				++Checked;
				const double Off = bFound ? FMath::Abs(Height - Expected) : TNumericLimits<double>::Max();
				Worst = FMath::Max(Worst, bFound ? Off : 1e9);
				Wrong += Off > 1e-3 ? 1 : 0;
			}
		}
		TestTrue(FString::Printf(TEXT("%s: every point as high as its square distance makes it (%d of %d off, %.4f cm at worst)"), Case.What, Wrong, Checked, Worst), Wrong == 0 && Checked > 50);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofSkeletonGablesTest, "DreamCity.Grammar.Roof.AConcaveRoofGetsItsGablesAndPitchesOfItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofSkeletonGablesTest::RunTest(const FString& Parameters)
{
	// An L of two 4 m arms, each closed at its end by a gable: a ridge along each arm's middle, a wall at each end as high.
	const TArray<FVector2D> LShape = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 400), FVector2D(400, 400), FVector2D(400, 1000), FVector2D(0, 1000) };
	TArray<FDreamCityRoofEdge> Gabled = RoofEdgesOf(6, 30);
	Gabled[1].bGable = true;
	Gabled[4].bGable = true;
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(LShape, Gabled);
	TestFalse(TEXT("gabled: pitched"), Roof.bFlat);
	TestEqual(TEXT("a wall at each arm's end"), CountFaces(Roof, true), 2);
	const double Ridge = 200.0 * FMath::Tan(FMath::DegreesToRadians(30.0));
	for (const FDreamCityRoofFace& Face : Roof.Faces)
	{
		if (!Face.bGable)
		{
			continue;
		}
		double Top = 0.0;
		for (const FVector& Point : Face.Points)
		{
			Top = FMath::Max(Top, Point.Z);
		}
		TestEqual(FString::Printf(TEXT("the wall of edge %d is as high as its arm's ridge"), Face.Edge), Top, Ridge, 1e-3);
	}
	TestEqual(TEXT("no hip at a gabled end: one, at the outer corner"), CountLines(Roof, EDreamCityRoofLineKind::Hip), 1);
	TestEqual(TEXT("a valley at the inner"), CountLines(Roof, EDreamCityRoofLineKind::Valley), 1);
	CheckFacetsMeet(*this, TEXT("gabled"), Roof);

	// Pitches of their own, with eaves: the facets still meet where they should, and cover the roof once.
	TArray<FDreamCityRoofEdge> Mixed = RoofEdgesOf(6, 30, 30);
	Mixed[0].Pitch = 40;
	Mixed[3].Pitch = 22;
	const FDreamCityRoofResult Steeper = DreamCity::Roof::Solve(LShape, Mixed);
	TestFalse(TEXT("pitches of their own: pitched"), Steeper.bFlat);
	CheckFacetsMeet(*this, TEXT("pitches of their own"), Steeper);
	double Covered = 0.0;
	for (const FDreamCityRoofFace& Face : Steeper.Faces)
	{
		TArray<FVector2D> Plan;
		for (const FVector& Point : Face.Points)
		{
			Plan.Emplace(Point.X, Point.Y);
		}
		Covered += Face.bGable ? 0.0 : DreamCity::Polygon::SignedArea(Plan);
	}
	// The eaves falling apart at the reflex corner, the valley misses the overhang's corner by a sliver.
	const double Domain = DomainArea(LShape, Mixed);
	TestEqual(TEXT("over its eaves once"), Covered, Domain, Domain * 2e-4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofNotchTest, "DreamCity.Grammar.Roof.ANotchedFootprintIsRoofedAroundItsNotch",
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
	// Hipped at 30 degrees, the notch too shallow to reach the ridge: it stands 3.5 m * tan(30) above the eaves.
	TestEqual(TEXT("its ridge as the whole house's"), Top, 300.0 + 350.0 * FMath::Tan(FMath::DegreesToRadians(30.0)), 1.0);
	// Nothing over the notch: the roof turns its corner with a valley rather than reaching across it.
	int32 OverNotch = 0;
	FVector2D Far(TNumericLimits<double>::Lowest());
	for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
	{
		for (const FVector& Point : Polygon.Points)
		{
			OverNotch += Point.X > 851.0 && Point.Y > 601.0 ? 1 : 0;
			Far = FVector2D(FMath::Max(Far.X, Point.X), FMath::Max(Far.Y, Point.Y));
		}
	}
	TestEqual(TEXT("the roof where the lot is: out to its far side"), Far.X, 1000.0, 1.0);
	TestEqual(TEXT("and its back"), Far.Y, 700.0, 1.0);
	TestEqual(TEXT("no roof over the notch"), OverNotch, 0);
	const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Notched, RoofEdgesOf(Notched.Num(), 30));
	TestEqual(TEXT("a valley at its inner corner"), CountLines(Roof, EDreamCityRoofLineKind::Valley), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoofRealLotsTest, "DreamCity.Grammar.Roof.RealLotsAreRoofedOnceOverByTheirSkeletons",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoofRealLotsTest::RunTest(const FString& Parameters)
{
	// Footprints the library's cities roof: a needle a few millimetres wide, zigzag backs, notches narrower than their
	// overhangs, short gables beside long slopes, a slope and a gable come into one line, jogs of a few centimetres.
	struct FCorner
	{
		double X;
		double Y;
		double Pitch;
		bool bGable;
		double Overhang;
	};
	const TArray<TArray<FCorner>> Lots = {
		{ { 0, 0, 30, false, 60 }, { 1124.1144199091073, 0, 30, false, 60 }, { 1084.2398184307203, 0.34246946830592151, 30, true, 60 }, { 1090.1569260065457, 384.64665583242299, 30, true, 60 }, { 336.59237692485635, 1741.7091164659985, 30, true, 60 }, { 548.73416524197876, 1852.1611020482833, 30, true, 60 }, { 285.39525429596256, 2399.7860149366716, 30, false, 60 }, { 132.29853673606686, 2399.8732708019807, 30, false, 60 }, { 6.3664629124104977e-12, 2377.2681635020904, 30, true, 60 }, { 2.8421709430404007e-13, 332.68210741080759, 30, true, 60 } },
		{ { 0, 0, 52, true, 40 }, { 598.48064736928427, 0, 52, false, 40 }, { 525.88510262629268, 1598.1394562035391, 52, false, 40 }, { 400.1901245031255, 1598.3949085004897, 52, false, 40 }, { 238.02183375954746, 1598.7244862050354, 52, false, 40 }, { 237.9784576182029, 1577.3813109724865, 52, false, 40 }, { 362.77687040979646, 1366.3964925366586, 52, false, 40 }, { 189.29956102898601, 1261.4261624285032, 52, false, 40 }, { 514.75823926136832, 711.53007928090153, 52, false, 40 }, { 13.051998167419356, 414.66472326173255, 52, false, 40 } },
		{ { 0, 277.3793677513836, 52, true, 40 }, { 70.035098355267849, 277.3793677513836, 52, true, 40 }, { 138.22383173035053, 261.40402292461579, 52, true, 40 }, { 865.16588691133904, 0, 52, false, 40 }, { 1031.7059882219457, 492.92034012538397, 52, false, 40 }, { 788.21058457676008, 756.32707485542323, 52, false, 40 }, { 1324.6992309444936, 1360.1128524433725, 52, false, 40 }, { 1347.3456884959583, 1427.1411505592821, 52, false, 40 }, { 8.9609739465004168, 1875.0267489070848, 52, true, 40 }, { 1.3187673175707459e-11, 1846.3847978164947, 52, false, 40 } },
		{ { 0, 285.98525165415754, 52, true, 40 }, { 75.918343019330791, 285.98525165415754, 52, true, 40 }, { 149.48483133526997, 267.23514222347717, 52, true, 40 }, { 829.70786649177762, 0, 52, false, 40 }, { 1329.5670949305415, 1306.7882730125095, 52, true, 40 }, { 799.30342599621474, 1454.9654747929615, 52, true, 40 }, { 853.12948673786002, 1647.586229606758, 52, false, 40 }, { 2.2737367544323206e-12, 1885.9852516541569, 52, false, 40 }, { 1.2505552149377763e-12, 1584.132293358768, 52, false, 40 }, { 2.2737367544323206e-12, 1234.6932209167164, 52, false, 40 } },
		{ { 2.8421709430404007e-12, 227.97247606413589, 52, true, 40 }, { 69.631402548026017, 227.97247606413589, 52, true, 40 }, { 137.44818483894983, 212.17955801487267, 52, true, 40 }, { 199.91568571664843, 181.41686055673972, 52, true, 40 }, { 481.71154975331859, 0, 52, false, 40 }, { 1224.0893598796463, 1181.1177708164173, 52, true, 40 }, { 385.24839495803246, 1478.9546113887698, 52, false, 40 }, { 452.16700018673947, 1667.4271565359197, 52, false, 40 }, { 3.0695446184836328e-12, 1827.9724760641359, 52, false, 40 }, { 0, 1592.489625157599, 52, false, 40 } },
		{ { 40.42545129434194, 0, 52, true, 40 }, { 884.41383857942196, 0, 52, false, 40 }, { 908.26240941751644, 1465.9358967062465, 52, false, 40 }, { 909.62488298941253, 1540.8725468475343, 52, false, 40 }, { 416.76458652874157, 1599.5736856610829, 52, false, 40 }, { 416.83941724406856, 1399.5736996601734, 52, true, 40 }, { 310.0543231217776, 1399.5337456324796, 52, true, 40 }, { 309.97949240645062, 1599.5337316333892, 52, false, 40 }, { 278.02733655006153, 1599.5217766191572, 52, false, 40 }, { 0, 1591.6140504624939, 52, false, 40 } },
		{ { 424.72540802030517, 0, 52, true, 40 }, { 1338.5061724721716, 0, 52, false, 40 }, { 1331.9736410661192, 1409.8689352040465, 52, false, 40 }, { 1206.8444452549522, 1409.8712998404803, 52, false, 40 }, { 1206.8406657430462, 1209.8712998761921, 52, true, 40 }, { 1135.2044447043556, 1209.8726536259439, 52, true, 40 }, { 1135.2082242162617, 1409.8726535902322, 52, false, 40 }, { 424.72540802029107, 1409.886079981575, 52, false, 40 }, { 424.72540802029454, 830.54838628779271, 52, false, 40 }, { 0, 484.22933367017004, 52, true, 40 } },
		{ { 9.9475983006414026e-12, 235.53343878957639, 52, true, 40 }, { 65.378031432400633, 235.53343878957639, 52, true, 40 }, { 129.25407700376269, 221.60010479734387, 52, true, 40 }, { 188.6931778233548, 194.37364179289443, 52, true, 40 }, { 515.2364031570612, 0, 52, false, 40 }, { 1318.7559541648313, 1383.5888263008699, 52, false, 40 }, { 109.13118145098593, 1798.1336080206299, 52, false, 40 }, { 44.292029165426754, 1608.9356050425592, 52, true, 40 }, { 8.4400698471844748, 1621.2222603633377, 52, false, 40 }, { 0, 1480.5434549799791, 52, false, 40 } },
		{ { 0, 0, 52, true, 40 }, { 892.0459791318616, 0, 52, false, 40 }, { 859.12470397294578, 872.90679120875575, 52, false, 40 }, { 838.56236039496901, 1399.7121443218907, 52, true, 40 }, { 614.93287093664549, 1399.4388823351358, 52, true, 40 }, { 614.68848296848626, 1599.4387330213826, 52, false, 40 }, { 542.63032485474321, 1599.3506822213985, 52, false, 40 }, { 52.962232987051607, 1428.5805769820097, 52, false, 40 }, { 62.450438853937555, 1394.3075236981147, 52, false, 40 }, { 225.99635122830648, 810.83243424720388, 52, false, 40 }, { 332.36073246884973, 429.39282017043047, 52, false, 40 } },
		{ { 0, 362.67591754623817, 52, true, 40 }, { 77.973288185995216, 362.67591754623817, 52, true, 40 }, { 153.39852679975132, 342.90555966898046, 52, true, 40 }, { 221.34614953830896, 304.65697492764446, 52, true, 40 }, { 629.78249985585103, 0, 52, false, 40 }, { 1478.3816899026062, 1105.6223205521699, 52, true, 40 }, { 909.61831316011819, 1351.5209443015983, 52, false, 40 }, { 1250.7101831652346, 1415.3479372446336, 52, false, 40 }, { 340.21826682467849, 1268.3703780086616, 52, false, 40 }, { 66.194233908165756, 1934.0575646709312, 52, false, 40 }, { 2.9558577807620168e-12, 1590.9453545319261, 52, false, 40 } },
		{ { 1.0622898116707802e-09, 14.205061826093072, 52, true, 40 }, { 362.01666822000817, 14.205061826093072, 52, true, 40 }, { 375.44278086422946, 13.09254297366698, 52, true, 40 }, { 388.91467870616674, 13.016676205608633, 52, true, 40 }, { 396.88381836914698, 11.640690828005802, 52, true, 40 }, { 869.96091027274497, 8.5840149994893977, 52, true, 40 }, { 1643.0671821564449, 0, 52, false, 40 }, { 1952.9661606595948, 76.622606043046858, 52, true, 40 }, { 757.53692519165133, 870.81528918017011, 52, true, 40 }, { 868.21053627080619, 1037.4026590816723, 52, false, 40 }, { 662.6469772631948, 1173.9704036538278, 52, false, 40 }, { 551.97336618403858, 1007.3830337523264, 52, true, 40 }, { 271.75601878270913, 1193.5476015839959, 52, false, 40 }, { 241.15140833327064, 1121.2069648329307, 52, false, 40 }, { 0, 1337.5767156209583, 52, false, 40 } },
		{ { 147.76792028559134, 367.82696521546222, 52, true, 40 }, { 216.88422362822223, 367.82696521546222, 52, true, 40 }, { 284.22588057369001, 352.26532559777115, 52, true, 40 }, { 346.33473080093074, 321.9411749715531, 52, true, 40 }, { 400.02133153140954, 278.41173332848166, 52, true, 40 }, { 673.22199859288946, 0, 52, false, 40 }, { 1654.9212042533547, 983.32628541988799, 52, true, 40 }, { 1004.3646793754997, 1311.5854539279985, 52, true, 40 }, { 1094.4613305125308, 1490.1424292997046, 52, false, 40 }, { 442.96002134209084, 1818.8783190371678, 52, true, 40 }, { 332.20049870380279, 1250.9717258716371, 52, true, 40 }, { 309.52896176824879, 1181.0260186050409, 52, true, 40 }, { 270.77693870506363, 1118.5385697808611, 52, true, 40 }, { 218.19660859386818, 1067.1410072176222, 52, true, 40 }, { 154.84382013919776, 1029.8204398711596, 52, true, 40 }, { 84.400492722669696, 1008.7458538839448, 52, true, 40 }, { 10.960631657192039, 1005.1420560639996, 52, true, 40 }, { 0, 1007.2799303185885, 52, false, 40 } },
		{ { 0, 0, 52, true, 40 }, { 696.75381573539607, 0, 52, false, 40 }, { 688.297316177384, 1399.9693207559758, 52, true, 40 }, { 211.98340241835334, 1398.8590899358828, 52, false, 40 }, { 224.87550545241325, 1413.7970695633173, 52, false, 40 }, { 49.077811591520515, 1210.1950520056225, 52, false, 40 } },
		{ { 0, 0, 52, true, 40 }, { 843.56259924717165, 0, 52, false, 40 }, { 775.57037798500676, 1397.8463085950996, 52, true, 40 }, { 377.69325524281811, 1398.6832764456381, 52, false, 40 }, { 373.09272059575613, 1391.4644409846835, 52, false, 40 }, { 361.72230617470149, 1398.716872674765, 52, true, 40 }, { 36.354110082826764, 1399.4013119251827, 52, false, 40 } },
		{ { 0, 0, 52, false, 40 }, { 1162.4504009525228, 0, 52, false, 40 }, { 1115.0333275333812, 846.33115531137923, 52, false, 40 }, { 1113.6748320199176, 846.25504340045791, 52, true, 40 }, { 1019.0681172557775, 385.84639771636193, 52, true, 40 }, { 237.08689100264797, 546.56562387138024, 52, true, 40 }, { 248.06449083717035, 597.44417011218775, 52, false, 40 }, { 0.15760591388857392, 583.55478545495691, 52, true, 40 } },
		{ { 0, 0, 52, true, 40 }, { 742.27523683016932, 0, 52, false, 40 }, { 732.56613872306912, 1599.9667439048867, 52, false, 40 }, { 465.73050953966168, 1599.9557713095935, 52, false, 40 }, { 465.73873377516946, 1399.9557714786886, 52, true, 40 }, { 286.46564154372692, 1399.9483995580285, 52, false, 40 }, { 309.81716656814785, 1481.9903469207893, 52, false, 40 }, { 182.37205885278874, 1036.0820769557718, 52, false, 40 }, { 3.3711324075621292, 404.15683141005661, 52, false, 40 } },
	};
	for (int32 Lot = 0; Lot < Lots.Num(); ++Lot)
	{
		TArray<FVector2D> Polygon;
		TArray<FDreamCityRoofEdge> RoofEdges;
		for (const FCorner& Corner : Lots[Lot])
		{
			Polygon.Emplace(Corner.X, Corner.Y);
			FDreamCityRoofEdge& Edge = RoofEdges.AddDefaulted_GetRef();
			Edge.Pitch = Corner.Pitch;
			Edge.bGable = Corner.bGable;
			Edge.Overhang = Corner.Overhang;
		}
		const FString What = FString::Printf(TEXT("lot %d"), Lot);
		const FDreamCityRoofResult Roof = DreamCity::Roof::Solve(Polygon, RoofEdges);
		if (!TestFalse(FString::Printf(TEXT("%s is pitched"), *What), Roof.bFlat))
		{
			continue;
		}
		CheckFacetsMeet(*this, *What, Roof);
		// Every point of the footprint under one facet: none left open, none roofed twice.
		FBox2D Bounds(Polygon);
		int32 Open = 0;
		int32 Twice = 0;
		int32 Samples = 0;
		for (int32 Row = 0; Row < 24; ++Row)
		{
			for (int32 Column = 0; Column < 24; ++Column)
			{
				const FVector2D Point = Bounds.Min + Bounds.GetSize() * FVector2D((Column + 0.4142) / 24.0, (Row + 0.7321) / 24.0);
				if (!DreamCity::Polygon::Contains(Polygon, Point))
				{
					continue;
				}
				++Samples;
				const int32 Over = CountRoofsOver(Roof, Point);
				Open += Over == 0 ? 1 : 0;
				Twice += Over > 1 ? 1 : 0;
			}
		}
		TestTrue(FString::Printf(TEXT("%s: sampled (%d)"), *What, Samples), Samples > 100);
		TestEqual(FString::Printf(TEXT("%s: no point left open"), *What), Open, 0);
		TestEqual(FString::Printf(TEXT("%s: no point roofed twice"), *What), Twice, 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
