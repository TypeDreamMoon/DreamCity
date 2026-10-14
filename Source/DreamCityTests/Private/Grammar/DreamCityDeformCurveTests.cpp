// Copyright DreamMoon. All Rights Reserved.

// A curve a piece's mesh is bent along (Fit = Deform): it maps the straightened space onto the world continuously, its
// offsets across the curve kept, and a triangle across one of its joints is cut there.

#include "DreamCityDeform.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace DreamCityTests::Grammar;

namespace DreamCityDeformCurveTests
{
	/** How far a point is from the line through a point along a direction, in plan. */
	double FromLine(const FVector& Point, const FVector& On, const FVector& Direction)
	{
		return FMath::PointDistToLine(FVector(Point.X, Point.Y, 0.0), FVector(Direction.X, Direction.Y, 0.0), FVector(On.X, On.Y, 0.0));
	}
}

using namespace DreamCityDeformCurveTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformCurveTest, "DreamCity.Grammar.Deform.ACurveMapsSpaceContinuouslyAndKeepsTheOffsetAcrossIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformCurveTest::RunTest(const FString& Parameters)
{
	const FDreamCityDeformCurve Curve = BentCurve();
	if (!TestEqual(TEXT("three joints"), Curve.Points.Num(), 3))
	{
		return false;
	}
	const FVector Second(FMath::Cos(FMath::DegreesToRadians(60.0)), FMath::Sin(FMath::DegreesToRadians(60.0)), 0.0);

	// A point goes to where the curve is at its X, its offset to the right and its height kept.
	TestTrue(TEXT("the curve's start"), AreNear(Curve.Map(FVector::ZeroVector), FVector::ZeroVector));
	TestTrue(TEXT("the curve's end"), AreNear(Curve.Map(FVector(800.0, 0.0, 0.0)), Curve.Points[2]));
	const FVector Off = Curve.Map(FVector(200.0, 30.0, 50.0));
	TestEqual(TEXT("30 cm to the right of the first stretch"), FromLine(Off, FVector::ZeroVector, FVector::XAxisVector), 30.0, 1e-6);
	TestTrue(TEXT("on its right"), Off.Y > 0.0);
	TestEqual(TEXT("and 50 cm up"), Off.Z, 50.0, 1e-9);
	// The way the offset is mitred at the joint reaches back along the stretch, so the offset runs a little short of it.
	TestEqual(TEXT("half way along it at 30 cm across, a little short of half way along the stretch"), Off.X, 200.0 - 30.0 * FMath::Tan(FMath::DegreesToRadians(30.0)) * 0.5, 1e-6);
	for (const double Across : { -30.0, 0.0, 20.0, 45.0 })
	{
		const FVector Mapped = Curve.Map(FVector(600.0, Across, 12.0));
		TestEqual(FString::Printf(TEXT("a point %g cm across stands that far from the second stretch"), Across), FromLine(Mapped, Curve.Points[1], Second), FMath::Abs(Across), 1e-6);
		TestEqual(TEXT("at its height"), Mapped.Z, 12.0, 1e-9);
	}

	// Past the ends the end stretch carries on.
	TestTrue(TEXT("before the start"), AreNear(Curve.Map(FVector(-100.0, 10.0, 0.0)), FVector(-100.0, 10.0, 0.0)));
	TestTrue(TEXT("past the end"), AreNear(Curve.Map(FVector(900.0, 0.0, 0.0)), Curve.Points[2] + Second * 100.0));

	// Across a joint the map is one surface at every offset, not a stretch each on its own side of the corner.
	for (const double Across : { -40.0, -10.0, 0.0, 10.0, 40.0 })
	{
		const FVector Before = Curve.Map(FVector(400.0 - 1e-7, Across, 25.0));
		const FVector After = Curve.Map(FVector(400.0 + 1e-7, Across, 25.0));
		TestTrue(FString::Printf(TEXT("continuous at the joint %g cm across"), Across), AreNear(Before, After, 1e-5));
	}
	// The mitre keeps the offset square to both stretches there.
	const FVector Joint = Curve.Map(FVector(400.0, 20.0, 0.0));
	TestEqual(TEXT("20 cm from the first stretch"), FromLine(Joint, Curve.Points[0], FVector::XAxisVector), 20.0, 1e-6);
	TestEqual(TEXT("and from the second"), FromLine(Joint, Curve.Points[1], Second), 20.0, 1e-6);

	// Only a straight, level curve run a centimetre to the centimetre is not worth keeping.
	TestFalse(TEXT("a bend is not rigid"), Curve.IsRigid());
	TestTrue(TEXT("a straight run is rigid"), FDreamCityDeformCurve::Through({ FVector::ZeroVector, FVector(100, 0, 0), FVector(300, 0, 0) }, { 0.0, 100.0, 300.0 }).IsRigid());
	TestFalse(TEXT("a rising one is not"), FDreamCityDeformCurve::Through({ FVector::ZeroVector, FVector(300, 0, 20) }, { 0.0, 300.0 }).IsRigid());
	TestFalse(TEXT("nor one run at another speed"), FDreamCityDeformCurve::Through({ FVector::ZeroVector, FVector(300, 0, 0) }, { 0.0, 200.0 }).IsRigid());
	TestTrue(TEXT("no curve is rigid"), FDreamCityDeformCurve().IsRigid());

	// A piece keeps the stretches it stands on, and the sides they have in the whole curve.
	TestEqual(TEXT("inside the first stretch"), Curve.Slice(100.0, 300.0).Stations, TArray<double>({ 0.0, 400.0 }));
	TestEqual(TEXT("inside the second"), Curve.Slice(450.0, 700.0).Stations, TArray<double>({ 400.0, 800.0 }));
	TestEqual(TEXT("across the joint"), Curve.Slice(300.0, 500.0).Stations, TArray<double>({ 0.0, 400.0, 800.0 }));
	TestEqual(TEXT("ending at the joint, no further"), Curve.Slice(300.0, 400.0).Stations, TArray<double>({ 0.0, 400.0 }));
	TestTrue(TEXT("with the mitre at the joint as the whole curve has it"), Curve.Slice(100.0, 300.0).Sides[1].Equals(Curve.Sides[1], 1e-12));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformTrianglesTest, "DreamCity.Grammar.Deform.ATriangleAcrossAJointIsCutThereAndBent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformTrianglesTest::RunTest(const FString& Parameters)
{
	const FDreamCityDeformCurve Curve = BentCurve();

	// A triangle standing in the plane of the curve, reaching across its joint at 400.
	const TArray<FVector> Corners = { FVector(300, 0, 0), FVector(500, 0, 0), FVector(300, 0, 100) };
	const TArray<FVector2D> UVs = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1) };
	TArray<FVector> Bent;
	TArray<FVector2D> BentUVs;
	Curve.BendTriangles(Corners, UVs, Bent, BentUVs);

	// A quadrilateral before the joint and a triangle past it, three triangles.
	if (!TestEqual(TEXT("cut at the joint into three triangles"), Bent.Num(), 9) || !TestEqual(TEXT("each corner with its texture coordinate"), BentUVs.Num(), 9))
	{
		return false;
	}
	const FVector Cut = Curve.Map(FVector(400, 0, 50));
	bool bCutThere = false;
	for (int32 Index = 0; Index < 9; ++Index)
	{
		if (AreNear(Bent[Index], Cut))
		{
			bCutThere = true;
			// Half way along the edge from (500, 0, 0) to (300, 0, 100).
			TestTrue(TEXT("the texture runs on to the cut"), BentUVs[Index].Equals(FVector2D(0.5, 0.5), 1e-9));
		}
	}
	TestTrue(TEXT("a corner at the cut"), bCutThere);

	// Every part keeps the way the triangle winds: (b - a) x (c - a) faces -Y there, the curve's left, wherever the curve
	// runs.
	for (int32 Index = 0; Index < 9; Index += 3)
	{
		const FVector Normal = FVector::CrossProduct(Bent[Index + 1] - Bent[Index], Bent[Index + 2] - Bent[Index]).GetSafeNormal();
		const FVector Centre = (Bent[Index] + Bent[Index + 1] + Bent[Index + 2]) / 3.0;
		// Along the first stretch the curve's right is +Y, along the second it is turned with the curve.
		const FVector Right = FMath::Abs(Centre.Y) < 1e-6 ? FVector::YAxisVector : Curve.Sides[2];
		TestTrue(FString::Printf(TEXT("triangle %d keeps its winding"), Index / 3), FVector::DotProduct(Normal, -Right) > 0.99);
	}

	// A triangle that crosses no joint is bent whole; one off the curve's end is carried on.
	TArray<FVector> Whole;
	TArray<FVector2D> WholeUVs;
	Curve.BendTriangles({ FVector(100, 0, 0), FVector(200, 0, 0), FVector(100, 0, 50) }, {}, Whole, WholeUVs);
	TestEqual(TEXT("a triangle within a stretch stays one"), Whole.Num(), 3);
	Whole.Reset();
	Curve.BendTriangles({ FVector(900, 0, 0), FVector(1000, 0, 0), FVector(900, 0, 50) }, {}, Whole, WholeUVs);
	TestEqual(TEXT("and past the end"), Whole.Num(), 3);
	TestTrue(TEXT("on the end stretch carried on"), AreNear(Whole[1], Curve.Points[2] + FVector(Curve.Sides[2].Y, -Curve.Sides[2].X, 0.0) * 200.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
