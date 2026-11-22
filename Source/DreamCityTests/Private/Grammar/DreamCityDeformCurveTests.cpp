// Copyright DreamMoon. All Rights Reserved.

// A curve a piece's mesh is bent along (Fit = Deform): it maps the straightened space onto the world continuously, its
// offsets across the curve kept, and a triangle across one of its joints is cut there.

#include "DreamCityDeform.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDeformCurveTests
{
	using namespace DreamCityTests::Grammar;

	/** How far a point is from the line through a point along a direction, in plan. */
	double FromLine(const FVector& Point, const FVector& On, const FVector& Direction)
	{
		return FMath::PointDistToLine(FVector(Point.X, Point.Y, 0.0), FVector(Direction.X, Direction.Y, 0.0), FVector(On.X, On.Y, 0.0));
	}

	/** Corners at Positions with a texture coordinate to each, carried as the first two floats. */
	TArray<FDreamCityMeshCorner> CornersAt(const TArray<FVector>& Positions, const TArray<FVector2D>& UVs = {})
	{
		TArray<FDreamCityMeshCorner> Corners;
		for (int32 Index = 0; Index < Positions.Num(); ++Index)
		{
			FDreamCityMeshCorner& Corner = Corners.AddDefaulted_GetRef();
			Corner.Position = Positions[Index];
			Corner.Carried[0] = UVs.IsValidIndex(Index) ? static_cast<float>(UVs[Index].X) : 0.0f;
			Corner.Carried[1] = UVs.IsValidIndex(Index) ? static_cast<float>(UVs[Index].Y) : 0.0f;
		}
		return Corners;
	}
}

namespace DreamCityDeformCurveTests
{
	using namespace DreamCityTests::Grammar;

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
	TArray<FDreamCityMeshCorner> Bent;
	Curve.BendTriangles(CornersAt({ FVector(300, 0, 0), FVector(500, 0, 0), FVector(300, 0, 100) }, { FVector2D(0, 0), FVector2D(1, 0), FVector2D(0, 1) }), 2, Bent);

	// A quadrilateral before the joint and a triangle past it, three triangles.
	if (!TestEqual(TEXT("cut at the joint into three triangles"), Bent.Num(), 9))
	{
		return false;
	}
	const FVector Cut = Curve.Map(FVector(400, 0, 50));
	bool bCutThere = false;
	for (int32 Index = 0; Index < 9; ++Index)
	{
		if (AreNear(Bent[Index].Position, Cut))
		{
			bCutThere = true;
			// Half way along the edge from (500, 0, 0) to (300, 0, 100).
			TestTrue(TEXT("the texture runs on to the cut"), FMath::IsNearlyEqual(Bent[Index].Carried[0], 0.5f, 1e-6f) && FMath::IsNearlyEqual(Bent[Index].Carried[1], 0.5f, 1e-6f));
		}
	}
	TestTrue(TEXT("a corner at the cut"), bCutThere);

	// Every part keeps the way the triangle winds: (b - a) x (c - a) faces -Y there, the curve's left, wherever the curve
	// runs.
	for (int32 Index = 0; Index < 9; Index += 3)
	{
		const FVector Normal = FVector::CrossProduct(Bent[Index + 1].Position - Bent[Index].Position, Bent[Index + 2].Position - Bent[Index].Position).GetSafeNormal();
		const FVector Centre = (Bent[Index].Position + Bent[Index + 1].Position + Bent[Index + 2].Position) / 3.0;
		// Along the first stretch the curve's right is +Y, along the second it is turned with the curve.
		const FVector Right = FMath::Abs(Centre.Y) < 1e-6 ? FVector::YAxisVector : Curve.Sides[2];
		TestTrue(FString::Printf(TEXT("triangle %d keeps its winding"), Index / 3), FVector::DotProduct(Normal, -Right) > 0.99);
	}

	// A triangle that crosses no joint is bent whole; one off the curve's end is carried on.
	TArray<FDreamCityMeshCorner> Whole;
	Curve.BendTriangles(CornersAt({ FVector(100, 0, 0), FVector(200, 0, 0), FVector(100, 0, 50) }), 2, Whole);
	TestEqual(TEXT("a triangle within a stretch stays one"), Whole.Num(), 3);
	Whole.Reset();
	Curve.BendTriangles(CornersAt({ FVector(900, 0, 0), FVector(1000, 0, 0), FVector(900, 0, 50) }), 2, Whole);
	TestEqual(TEXT("and past the end"), Whole.Num(), 3);
	TestTrue(TEXT("on the end stretch carried on"), AreNear(Whole[1].Position, Curve.Points[2] + FVector(Curve.Sides[2].Y, -Curve.Sides[2].X, 0.0) * 200.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformFrameTest, "DreamCity.Grammar.Deform.ANormalAndATangentAreTurnedWithTheFrameOfTheCurveWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformFrameTest::RunTest(const FString& Parameters)
{
	// A road that runs 4 m along X and then turns 90 degrees towards its right.
	const FDreamCityDeformCurve Corner = FDreamCityDeformCurve::Through({ FVector::ZeroVector, FVector(400, 0, 0), FVector(400, 400, 0) }, { 0.0, 400.0, 800.0 });
	const FVector Across(0.0, 1.0, 0.0);
	const FVector Down(0.0, 0.0, -1.0);

	// The frame: on the first stretch the map only moves, on the second it turns a right angle.
	FVector Along;
	FVector Side;
	FVector Up;
	Corner.Frame(FVector(200, 0, 0), Along, Side, Up);
	TestTrue(TEXT("along the first stretch is X"), Along.Equals(FVector(1, 0, 0), 1e-9));
	Corner.Frame(FVector(600, 0, 0), Along, Side, Up);
	TestTrue(TEXT("along the second is Y"), Along.Equals(FVector(0, 1, 0), 1e-9));
	TestTrue(TEXT("and up is up"), Up.Equals(FVector::UpVector));

	// Triangles with a normal to the right of the curve, a tangent along it, and a corner with a normal pointing down,
	// one on each stretch: each is turned with its stretch, a right angle from the one to the other.
	const auto Triangle = [&Across, &Down](const double At)
	{
		TArray<FDreamCityMeshCorner> Corners = CornersAt({ FVector(At, 0, 0), FVector(At + 10, 0, 0), FVector(At, 0, 10) });
		for (FDreamCityMeshCorner& Each : Corners)
		{
			Each.Normal = Across;
			Each.Tangent = FVector(1, 0, 0);
			Each.BinormalSign = -1.0;
		}
		Corners[2].Normal = Down;
		Corners[2].Tangent = Across;
		return Corners;
	};
	TArray<FDreamCityMeshCorner> First;
	TArray<FDreamCityMeshCorner> Second;
	Corner.BendTriangles(Triangle(100), 2, First);
	Corner.BendTriangles(Triangle(500), 2, Second);
	if (!TestEqual(TEXT("one triangle on each stretch"), First.Num() + Second.Num(), 6))
	{
		return false;
	}
	TestTrue(TEXT("a normal to the right stays to the right on the first stretch"), First[0].Normal.Equals(FVector(0, 1, 0), 1e-9));
	TestTrue(TEXT("and turns a right angle on the second, to its right there"), Second[0].Normal.Equals(FVector(-1, 0, 0), 1e-9));
	TestTrue(TEXT("a tangent along the curve is along it"), First[0].Tangent.Equals(FVector(1, 0, 0), 1e-9) && Second[0].Tangent.Equals(FVector(0, 1, 0), 1e-9));
	TestTrue(TEXT("down is down"), First[2].Normal.Equals(Down, 1e-9) && Second[2].Normal.Equals(Down, 1e-9));
	// A tangent across the curve goes by the frame's across, which the mitre leans along the curve between two joints.
	Corner.Frame(FVector(100, 0, 10), Along, Side, Up);
	TestTrue(TEXT("a tangent across the curve is turned with the frame's across"), First[2].Tangent.Equals(Side.GetSafeNormal(), 1e-9) && First[2].Tangent.Y > 0.9);
	Corner.Frame(FVector(500, 0, 10), Along, Side, Up);
	TestTrue(TEXT("on the second stretch too"), Second[2].Tangent.Equals(Side.GetSafeNormal(), 1e-9) && Second[2].Tangent.X < -0.7);
	TestEqual(TEXT("the frame does not mirror: the binormal's sign stays"), First[0].BinormalSign + Second[0].BinormalSign, -2.0);

	// A corner on the joint takes the frame of the stretch its triangle is on, whichever side of the joint it lies.
	TArray<FDreamCityMeshCorner> OnJoint = CornersAt({ FVector(300, 0, 0), FVector(400, 0, 0), FVector(300, 0, 10) });
	for (FDreamCityMeshCorner& Each : OnJoint)
	{
		Each.Normal = Across;
	}
	TArray<FDreamCityMeshCorner> Joint;
	Corner.BendTriangles(OnJoint, 2, Joint);
	if (TestEqual(TEXT("a triangle ending at the joint"), Joint.Num(), 3))
	{
		TestTrue(TEXT("keeps the first stretch's normals"), Joint[0].Normal.Equals(FVector(0, 1, 0), 1e-9) && Joint[1].Normal.Equals(FVector(0, 1, 0), 1e-9));
	}

	// Off the curve the surface is the plane of the stretch, sheared by the mitre, and a normal across the curve is still
	// square to it.
	TArray<FDreamCityMeshCorner> AtOffset = CornersAt({ FVector(500, 20, 0), FVector(550, 20, 0), FVector(500, 20, 50) });
	for (FDreamCityMeshCorner& Each : AtOffset)
	{
		Each.Normal = Across;
	}
	TArray<FDreamCityMeshCorner> Offset;
	Corner.BendTriangles(AtOffset, 2, Offset);
	if (TestEqual(TEXT("a triangle 20 cm off the curve"), Offset.Num(), 3))
	{
		const FVector Face = FVector::CrossProduct(Offset[1].Position - Offset[0].Position, Offset[2].Position - Offset[0].Position).GetSafeNormal();
		TestTrue(TEXT("its normal is square to the triangle bent"), FMath::Abs(FVector::DotProduct(Face, Offset[0].Normal)) > 1.0 - 1e-9);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
