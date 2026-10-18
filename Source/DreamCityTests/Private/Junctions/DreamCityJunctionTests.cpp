// Copyright DreamMoon. All Rights Reserved.

// Junction shaping, checked against geometry worked out by hand: a cross, a tee, a bend, roads carrying straight
// on, a dead end, an acute approach with and without room, a wide junction with branches, and the same junction
// with its roads listed in another order.

#include "DreamCityJunction.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityJunctionTests
{
	FDreamCityId Road(const uint64 Value)
	{
		return FDreamCityId(EDreamCityIdKind::Edge, Value);
	}

	FDreamCityJunctionLeg Leg(const uint64 Id, const double Degrees, const double Width, const double Radius = 600.0)
	{
		FDreamCityJunctionLeg Leg;
		Leg.SubEdge = Road(Id);
		Leg.Direction = FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)));
		Leg.LeftHalfWidth = Width * 0.5;
		Leg.RightHalfWidth = Width * 0.5;
		Leg.CornerRadius = Radius;
		return Leg;
	}

	double Area(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}

	bool Contains(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	bool HasIssue(const FDreamCityJunction& Junction, const EDreamCityJunctionIssue Kind)
	{
		return Junction.Issues.ContainsByPredicate([Kind](const FDreamCityJunctionIssue& Issue) { return Issue.Kind == Kind; });
	}

	bool HasVertex(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		return Polygon.ContainsByPredicate([&Point](const FVector2D& Vertex) { return Vertex.Equals(Point, 0.01); });
	}

	/** The polygon rotated to start at its smallest vertex, to compare faces whatever vertex they start at. */
	TArray<FVector2D> FromSmallest(const TArray<FVector2D>& Polygon)
	{
		int32 Start = 0;
		for (int32 Index = 1; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Start];
			if (A.X < B.X || (A.X == B.X && A.Y < B.Y))
			{
				Start = Index;
			}
		}
		TArray<FVector2D> Rotated;
		for (int32 Offset = 0; Offset < Polygon.Num(); ++Offset)
		{
			Rotated.Add(Polygon[(Start + Offset) % Polygon.Num()]);
		}
		return Rotated;
	}

	// The paved part of a 6 m fillet's corner square: the square less the quarter disc the kerb curves round.
	const double FilletPiece = 600.0 * 600.0 - UE_DOUBLE_PI * 600.0 * 600.0 / 4.0;
}

using namespace DreamCityJunctionTests;
using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionCrossTest, "DreamCity.Junctions.ACrossFollowsItsKerbsAndRoundsEachCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionCrossTest::RunTest(const FString& Parameters)
{
	// Four 12 m roads at right angles, 6 m kerb fillets.
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200), Leg(4, 270, 1200) };
	const FDreamCityJunction Junction = ShapeJunction(Input);

	TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());
	for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
	{
		// Half the other road's width to its kerb, plus the fillet's tangent length.
		TestEqual(TEXT("each road is cut 12 m out"), Cut.Setback, 1200.0, 0.01);
	}
	// Driving east in Unreal's world, +Y is on the right.
	TestTrue(TEXT("the east road's cut runs kerb to kerb"), Junction.Cuts[0].Right.Equals(FVector2D(1200, 600), 0.01) && Junction.Cuts[0].Left.Equals(FVector2D(1200, -600), 0.01));

	// The crossing square, four 6 m arms, four fillet pieces; the fillets are polylines, hence the tolerance.
	const double Expected = 1200.0 * 1200.0 + 4 * 600.0 * 1200.0 + 4 * FilletPiece;
	TestTrue(FString::Printf(TEXT("area %.0f is the hand-worked %.0f"), Area(Junction.Polygon), Expected), FMath::IsNearlyEqual(Area(Junction.Polygon), Expected, Expected * 0.005));

	// The kerb curves round each corner: the sidewalk corner itself is not paved.
	TestFalse(TEXT("the corner of the sidewalk stays out"), Contains(Junction.Polygon, FVector2D(1150, 1150)));
	TestTrue(TEXT("the sharp kerb corner is paved over by the fillet"), Contains(Junction.Polygon, FVector2D(650, 650)));
	TestEqual(TEXT("four kerbs"), Junction.Kerbs.Num(), 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionTeeTest, "DreamCity.Junctions.ATeeKeepsTheThroughKerbStraight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionTeeTest::RunTest(const FString& Parameters)
{
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200) };
	const FDreamCityJunction Junction = ShapeJunction(Input);

	TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());
	TestTrue(TEXT("the south kerb runs from the west cut..."), HasVertex(Junction.Polygon, FVector2D(-1200, -600)));
	TestTrue(TEXT("...straight to the east cut"), HasVertex(Junction.Polygon, FVector2D(1200, -600)));
	bool bAllAbove = true;
	for (const FVector2D& Vertex : Junction.Polygon)
	{
		bAllAbove &= Vertex.Y >= -600.0 - 0.01;
	}
	TestTrue(TEXT("nothing crosses the straight kerb"), bAllAbove);

	const double Expected = 2400.0 * 1200.0 + 1200.0 * 600.0 + 2 * FilletPiece;
	TestTrue(FString::Printf(TEXT("area %.0f is the hand-worked %.0f"), Area(Junction.Polygon), Expected), FMath::IsNearlyEqual(Area(Junction.Polygon), Expected, Expected * 0.005));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionBendTest, "DreamCity.Junctions.TheOutsideOfABendWrapsRoundTheNode",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionBendTest::RunTest(const FString& Parameters)
{
	// A road turning left: east and north legs. The inside corner gets a fillet, the outside a quarter circle round
	// the node at the half width.
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200) };
	const FDreamCityJunction Junction = ShapeJunction(Input);

	TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());
	TestTrue(TEXT("the outside wraps through the south-west, 6 m from the node"), Contains(Junction.Polygon, FVector2D(-400, -400)));
	TestFalse(TEXT("and no further"), Contains(Junction.Polygon, FVector2D(-450, -450)));

	// Both arms, their overlap counted once, the quarter disc outside, the fillet piece inside.
	const double Expected = 2 * 1200.0 * 1200.0 - 600.0 * 600.0 + UE_DOUBLE_PI * 600.0 * 600.0 / 4.0 + FilletPiece;
	TestTrue(FString::Printf(TEXT("area %.0f is the hand-worked %.0f"), Area(Junction.Polygon), Expected), FMath::IsNearlyEqual(Area(Junction.Polygon), Expected, Expected * 0.005));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionStraightTest, "DreamCity.Junctions.ARoadCarryingStraightOnNeedsAFaceOnlyToChangeWidth",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionStraightTest::RunTest(const FString& Parameters)
{
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 180, 1200) };
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestTrue(TEXT("same width: no face"), Junction.Polygon.IsEmpty());
		TestEqual(TEXT("and no cut"), Junction.Cuts[0].Setback, 0.0);
	}
	{
		// 12 m narrowing to 8 m tapers over four times the 2 m change on each side, half on each road.
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 180, 800) };
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());
		TestEqual(TEXT("a taper of four corners"), Junction.Polygon.Num(), 4);
		TestEqual(TEXT("cut 4 m out each way"), Junction.Cuts[0].Setback, 400.0, 0.01);
		TestEqual(TEXT("its area"), Area(Junction.Polygon), (800.0 + 1200.0) / 2.0 * 800.0, 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionDeadEndTest, "DreamCity.Junctions.ADeadEndNeedsNoFace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionDeadEndTest::RunTest(const FString& Parameters)
{
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 30, 800) };
	const FDreamCityJunction Junction = ShapeJunction(Input);
	TestTrue(TEXT("no face"), Junction.Polygon.IsEmpty());
	TestEqual(TEXT("one cut"), Junction.Cuts.Num(), 1);
	TestEqual(TEXT("at the end itself"), Junction.Cuts[0].Setback, 0.0);
	TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionAcuteTest, "DreamCity.Junctions.AnAcuteApproachIsReportedAndCutWhereItsKerbsPart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionAcuteTest::RunTest(const FString& Parameters)
{
	// Two 12 m roads leaving 25 degrees apart, and a third straight back.
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 25, 1200), Leg(3, 180, 1200) };
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestTrue(TEXT("reported as acute"), HasIssue(Junction, EDreamCityJunctionIssue::AcuteApproach));
		TestFalse(TEXT("with room enough, nothing is cut short"), HasIssue(Junction, EDreamCityJunctionIssue::Clamped));
		TestFalse(TEXT("and the face is sound"), HasIssue(Junction, EDreamCityJunctionIssue::SelfIntersecting));

		// The two facing kerbs, 6 m either side of centrelines 25 degrees apart, meet 6 m / tan(12.5 deg), about
		// 27 m, along each road. The cut must lie beyond that, so the face covers the whole wedge where the two
		// roads overlap instead of leaving it to the lots.
		const double Parting = 600.0 / FMath::Tan(FMath::DegreesToRadians(12.5));
		TestTrue(FString::Printf(TEXT("the first road is cut beyond the parting (%.0f > %.0f)"), Junction.Cuts[0].Setback, Parting), Junction.Cuts[0].Setback > Parting);
		TestTrue(TEXT("so is the second"), Junction.Cuts[1].Setback > Parting);

		// The nose between them is rounded tight, not at the roads' 6 m: a 6 m fillet's tangents would run out
		// 6 m / tan(12.5 deg), another 27 m, down both roads.
		const double Nose = Input.NoseRadius / FMath::Tan(FMath::DegreesToRadians(12.5));
		TestTrue(FString::Printf(TEXT("cut no further than the nose asks (%.0f <= %.0f)"), Junction.Cuts[0].Setback, Parting + Nose + 1.0),
			Junction.Cuts[0].Setback <= Parting + Nose + 1.0);
	}
	// The same with only 15 m before the next junction: cut short, and said so.
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 25, 1200), Leg(3, 180, 1200) };
		Input.Legs[0].Available = 1500;
		Input.Legs[1].Available = 1500;
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestTrue(TEXT("reported as acute"), HasIssue(Junction, EDreamCityJunctionIssue::AcuteApproach));
		TestTrue(TEXT("reported as cut short"), HasIssue(Junction, EDreamCityJunctionIssue::Clamped));
		TestTrue(TEXT("the first road's cut is clamped"), Junction.Cuts[0].bClamped);
		TestEqual(TEXT("to its room"), Junction.Cuts[0].Setback, 1500.0, 0.01);
		TestTrue(TEXT("and it needed more"), Junction.Cuts[0].Needed > 1500.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionNoseOpensTest, "DreamCity.Junctions.TheNoseOfAYOpensEvenlyToTheRoadsOwnRadius",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionNoseOpensTest::RunTest(const FString& Parameters)
{
	// Two 12 m roads with 6 m corners leaving Degrees apart, and a third straight back. Their facing kerbs meet
	// 6 m / tan(half the angle) along each; a fillet of radius r takes r / tan(half the angle) more.
	const auto Cut = [](const double Degrees)
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, Degrees, 1200), Leg(3, 180, 1200) };
		return ShapeJunction(Input).Cuts[0].Setback;
	};
	const auto Expected = [](const double Degrees, const double Radius)
	{
		return (600.0 + Radius) / FMath::Tan(FMath::DegreesToRadians(Degrees * 0.5));
	};
	// Below 30 degrees, the nose's half metre; from 60 degrees, the roads' own 6 m; in between, evenly from one to the
	// other: at 45 degrees halfway, 3.25 m.
	TestEqual(TEXT("at 29 degrees, the nose"), Cut(29.0), Expected(29.0, 50.0), 0.1);
	TestEqual(TEXT("at 45 degrees, halfway"), Cut(45.0), Expected(45.0, 325.0), 0.1);
	TestEqual(TEXT("at 60 degrees, the roads' own"), Cut(60.0), Expected(60.0, 600.0), 0.1);
	TestEqual(TEXT("at 90 degrees, the roads' own"), Cut(90.0), Expected(90.0, 600.0), 0.1);

	// So a road parting a degree wider never pushes the junction further down it: across the acute angle the cut
	// moves a few centimetres, not the 20 m a 6 m fillet's tangent adds at 30 degrees.
	double Previous = Cut(20.0);
	bool bNeverFurther = true;
	for (double Degrees = 20.5; Degrees <= 90.0; Degrees += 0.5)
	{
		const double Setback = Cut(Degrees);
		bNeverFurther &= Setback <= Previous + 0.01;
		Previous = Setback;
	}
	TestTrue(TEXT("from 20 to 90 degrees, every half degree wider cuts the road no further out"), bNeverFurther);
	TestTrue(FString::Printf(TEXT("across 30 degrees the cut moves %.0f cm"), Cut(29.9) - Cut(30.1)), FMath::Abs(Cut(29.9) - Cut(30.1)) < 50.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionCrossingTest, "DreamCity.Junctions.ACrossingNeedsRoomBeyondTheCut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionCrossingTest::RunTest(const FString& Parameters)
{
	// A tee whose stem has 15 m before the next junction and a 4 m crossing: the 12 m cut and the crossing fit.
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200) };
	Input.Legs[1].Available = 1600;
	Input.Legs[1].CrossingDepth = 400;
	TestFalse(TEXT("12 m plus 4 m fits in 16 m"), HasIssue(ShapeJunction(Input), EDreamCityJunctionIssue::Clamped));

	// With 14 m it does not, and the cut gives way to the crossing.
	Input.Legs[1].Available = 1400;
	const FDreamCityJunction Junction = ShapeJunction(Input);
	TestTrue(TEXT("12 m plus 4 m does not fit in 14 m"), HasIssue(Junction, EDreamCityJunctionIssue::Clamped));
	TestEqual(TEXT("the cut leaves the crossing its 4 m"), Junction.Cuts[1].Setback, 1000.0, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionOrderTest, "DreamCity.Junctions.TheOrderRoadsAreListedInChangesNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionOrderTest::RunTest(const FString& Parameters)
{
	// An irregular five-way junction of mixed widths.
	FDreamCityJunctionInput Input;
	Input.Center = FVector2D(123.0, -45.0);
	Input.Legs = { Leg(11, 5, 1800, 900), Leg(12, 80, 800), Leg(13, 150, 1200), Leg(14, 215, 800), Leg(15, 290, 1200) };
	const FDreamCityJunction Original = ShapeJunction(Input);
	TestTrue(TEXT("the junction shapes cleanly"), Original.Issues.IsEmpty());

	FDreamCityJunctionInput Shuffled = Input;
	Shuffled.Legs = { Input.Legs[3], Input.Legs[0], Input.Legs[4], Input.Legs[2], Input.Legs[1] };
	const FDreamCityJunction Again = ShapeJunction(Shuffled);

	const TArray<FVector2D> A = FromSmallest(Original.Polygon);
	const TArray<FVector2D> B = FromSmallest(Again.Polygon);
	TestEqual(TEXT("the same number of vertices"), A.Num(), B.Num());
	bool bSame = A.Num() == B.Num();
	for (int32 Index = 0; bSame && Index < A.Num(); ++Index)
	{
		bSame = A[Index] == B[Index];
	}
	TestTrue(TEXT("the same face, to the bit"), bSame);

	for (const FDreamCityJunctionCut& Cut : Original.Cuts)
	{
		const FDreamCityJunctionCut* Match = Again.Cuts.FindByPredicate([&Cut](const FDreamCityJunctionCut& Other) { return Other.SubEdge == Cut.SubEdge; });
		if (TestNotNull(TEXT("every road keeps its cut"), Match))
		{
			TestTrue(FString::Printf(TEXT("road %s is cut at the same place"), *Cut.SubEdge.ToString()), Match->Setback == Cut.Setback && Match->Left == Cut.Left && Match->Right == Cut.Right);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionWideTest, "DreamCity.Junctions.AWideJunctionLeavesTheLotCornersBetweenItsBranches",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionWideTest::RunTest(const FString& Parameters)
{
	// An 18 m arterial running east-west with two 8 m branches leaving north at 60 and 120 degrees: the case where
	// a convex face would pave over the lot corner between the branches.
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 0, 1800, 900), Leg(2, 60, 800), Leg(3, 120, 800), Leg(4, 180, 1800, 900) };
	const FDreamCityJunction Junction = ShapeJunction(Input);
	TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());

	// The branches' facing kerbs meet on the 90-degree line, 4 m / sin(30 deg) = 8 m out; their 6 m fillet curves
	// round a centre 12 m further out. Halfway from that centre to the curve is sidewalk.
	const FVector2D KerbCorner(0.0, 400.0 / FMath::Sin(FMath::DegreesToRadians(30.0)));
	const FVector2D FilletCentre = KerbCorner + FVector2D(0.0, 600.0 / FMath::Sin(FMath::DegreesToRadians(30.0)));
	TestFalse(TEXT("the lot corner between the branches is not paved"), Contains(Junction.Polygon, FilletCentre - FVector2D(0.0, 300.0)));
	TestTrue(TEXT("the kerb corner itself is, under the fillet"), Contains(Junction.Polygon, KerbCorner + FVector2D(0.0, 10.0)));

	// Every vertex is on a kerb, a fillet or a cut: none sits out over the lots beyond the arterial's kerbs.
	bool bWithinArterial = true;
	for (const FVector2D& Vertex : Junction.Polygon)
	{
		bWithinArterial &= Vertex.Y >= -900.0 - 0.01;
	}
	TestTrue(TEXT("nothing crosses the arterial's south kerb"), bWithinArterial);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionStreetLinesTest, "DreamCity.Junctions.StreetLinesRunBehindTheSidewalksRoundEachCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionStreetLinesTest::RunTest(const FString& Parameters)
{
	// The cross again, with 3 m sidewalks: each corner's street line turns a square corner 9 m out from both
	// centrelines, and joins the roads' cut lines carried across the sidewalks.
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200), Leg(4, 270, 1200) };
		for (FDreamCityJunctionLeg& Each : Input.Legs)
		{
			Each.LeftSidewalk = 300;
			Each.RightSidewalk = 300;
		}
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestTrue(TEXT("no issues"), Junction.Issues.IsEmpty());
		TestEqual(TEXT("cut where it was without sidewalks"), Junction.Cuts[0].Setback, 1200.0, 0.01);
		if (!TestEqual(TEXT("four street lines"), Junction.StreetLines.Num(), 4))
		{
			return false;
		}
		const TArray<FVector2D>& NorthEast = Junction.StreetLines[0];
		TestTrue(TEXT("from the east road's right street end"), NorthEast[0] == Junction.Cuts[0].StreetRight && NorthEast[0].Equals(FVector2D(1200, 900), 0.01));
		TestTrue(TEXT("to the north road's left street end"), NorthEast.Last() == Junction.Cuts[1].StreetLeft && NorthEast.Last().Equals(FVector2D(900, 1200), 0.01));
		TestTrue(TEXT("by the square corner"), NorthEast.Num() == 3 && NorthEast[1].Equals(FVector2D(900, 900), 0.01));

		// Asked for, the corner is rounded instead, round the kerb's centre when the sidewalks are equal.
		Input.StreetCornerRadius = 300;
		const TArray<FVector2D> Round = ShapeJunction(Input).StreetLines[0];
		bool bOnCircle = Round.Num() > 3;
		for (const FVector2D& Point : Round)
		{
			bOnCircle &= FMath::IsNearlyEqual(FVector2D::Distance(Point, FVector2D(1200, 1200)), 300.0, 0.01);
		}
		TestTrue(TEXT("rounded at 3 m round the kerb's centre"), bOnCircle);
	}

	// Sidewalks wider than the kerb's fillet: the street lines meet beyond the cuts, which only the kerbs decide; the
	// street line still turns its square corner there rather than cut inside the kerb.
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200, 200), Leg(2, 90, 1200, 200), Leg(3, 180, 1200, 200), Leg(4, 270, 1200, 200) };
		for (FDreamCityJunctionLeg& Each : Input.Legs)
		{
			Each.LeftSidewalk = 300;
			Each.RightSidewalk = 300;
		}
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestEqual(TEXT("cut where the kerb's fillet ends, 8 m out"), Junction.Cuts[0].Setback, 800.0, 0.01);
		const TArray<FVector2D>& Corner = Junction.StreetLines[0];
		TestTrue(TEXT("the street line turns its square corner 9 m out"), Corner.Num() == 3 && Corner[1].Equals(FVector2D(900, 900), 0.01));
	}

	// A big kerb fillet and a narrow sidewalk: a square street corner would lie inside the kerb's curve, so the street
	// line follows the curve a sidewalk's width out instead.
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200), Leg(4, 270, 1200) };
		for (FDreamCityJunctionLeg& Each : Input.Legs)
		{
			Each.LeftSidewalk = 100;
			Each.RightSidewalk = 100;
		}
		const TArray<FVector2D> Round = ShapeJunction(Input).StreetLines[0];
		bool bOnCircle = Round.Num() > 3;
		for (const FVector2D& Point : Round)
		{
			bOnCircle &= FMath::IsNearlyEqual(FVector2D::Distance(Point, FVector2D(1200, 1200)), 500.0, 0.01);
		}
		TestTrue(TEXT("round the kerb's centre at 5 m"), bOnCircle);
	}

	// A road with a sidewalk on one side only: its other side's street line is its kerb.
	{
		FDreamCityJunctionInput Input;
		Input.Legs = { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200) };
		Input.Legs[0].RightSidewalk = 400;
		const FDreamCityJunction Junction = ShapeJunction(Input);
		TestTrue(TEXT("the east road's street line is 4 m out on its right"), Junction.Cuts[0].StreetRight.Equals(Junction.Cuts[0].Right + FVector2D(0, 400), 0.01));
		TestTrue(TEXT("and on its kerb on its left"), Junction.Cuts[0].StreetLeft == Junction.Cuts[0].Left);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionDrawingsTest, "DreamCity.Junctions.DrawingsShowTheShapedFaces",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionDrawingsTest::RunTest(const FString& Parameters)
{
	// Not a check: drawings of the junctions above under Saved/DreamCity/Drawings, for a person to look at.
	TArray<TPair<FString, FDreamCityJunctionInput>> Junctions;
	const auto Add = [&Junctions](const TCHAR* Name, const TArray<FDreamCityJunctionLeg>& Legs, const TFunction<void(FDreamCityJunctionInput&)>& Adjust = nullptr)
	{
		FDreamCityJunctionInput Input;
		Input.Legs = Legs;
		if (Adjust)
		{
			Adjust(Input);
		}
		Junctions.Emplace(Name, Input);
	};
	Add(TEXT("Junction_Cross"), { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200), Leg(4, 270, 1200) });
	Add(TEXT("Junction_Tee"), { Leg(1, 0, 1200), Leg(2, 90, 1200), Leg(3, 180, 1200) });
	Add(TEXT("Junction_Bend"), { Leg(1, 0, 1200), Leg(2, 90, 1200) });
	Add(TEXT("Junction_Taper"), { Leg(1, 0, 1200), Leg(2, 180, 800) });
	Add(TEXT("Junction_Acute"), { Leg(1, 0, 1200), Leg(2, 25, 1200), Leg(3, 180, 1200) });
	Add(TEXT("Junction_AcuteCutShort"), { Leg(1, 0, 1200), Leg(2, 25, 1200), Leg(3, 180, 1200) }, [](FDreamCityJunctionInput& Input)
	{
		Input.Legs[0].Available = 1500;
		Input.Legs[1].Available = 1500;
	});
	Add(TEXT("Junction_FiveWay"), { Leg(11, 5, 1800, 900), Leg(12, 80, 800), Leg(13, 150, 1200), Leg(14, 215, 800), Leg(15, 290, 1200) });
	Add(TEXT("Junction_WideWithBranches"), { Leg(1, 0, 1800, 900), Leg(2, 60, 800), Leg(3, 120, 800), Leg(4, 180, 1800, 900) });

	for (TPair<FString, FDreamCityJunctionInput>& Entry : Junctions)
	{
		FDreamCityJunctionInput& Input = Entry.Value;
		for (FDreamCityJunctionLeg& Leg : Input.Legs)
		{
			Leg.LeftSidewalk = 300;
			Leg.RightSidewalk = 300;
		}
		const FDreamCityJunction Junction = ShapeJunction(Input);

		FSvgLayer Roads;
		Roads.Fill = TEXT("#c9c6bd");
		Roads.Stroke = TEXT("none");
		FSvgLayer Face;
		Face.Fill = TEXT("#6f7680");
		Face.Stroke = TEXT("#3b4048");
		Face.Opacity = 0.85;
		FSvgLayer Kerbs;
		Kerbs.Stroke = TEXT("#1d2026");
		Kerbs.StrokeWidth = 2.0;
		FSvgLayer Cuts;
		Cuts.Stroke = TEXT("#c0392b");
		Cuts.StrokeWidth = 2.0;
		FSvgLayer Streets;
		Streets.Stroke = TEXT("#2e7d4f");
		Streets.StrokeWidth = 1.5;
		for (int32 Index = 0; Index < Input.Legs.Num(); ++Index)
		{
			const FDreamCityJunctionLeg& In = Input.Legs[Index];
			const FDreamCityJunctionCut& Cut = Junction.Cuts[Index];
			const FVector2D D = In.Direction.GetSafeNormal();
			const FVector2D Right(-D.Y, D.X);
			const double Far = FMath::Min(Cut.Setback + 2000.0, In.Available);
			const double ToLeft = In.LeftHalfWidth + In.LeftSidewalk;
			const double ToRight = In.RightHalfWidth + In.RightSidewalk;
			Roads.Polygons.Add({ Input.Center - Right * ToLeft, Input.Center + D * Far - Right * ToLeft, Input.Center + D * Far + Right * ToRight, Input.Center + Right * ToRight });
			Cuts.Lines.Add({ Cut.StreetLeft, Cut.StreetRight });
			Streets.Lines.Add({ Cut.StreetLeft, Cut.StreetLeft + D * (Far - Cut.Setback) });
			Streets.Lines.Add({ Cut.StreetRight, Cut.StreetRight + D * (Far - Cut.Setback) });
		}
		if (!Junction.Polygon.IsEmpty())
		{
			Face.Polygons.Add(Junction.Polygon);
		}
		Kerbs.Lines = Junction.Kerbs;
		Streets.Lines.Append(Junction.StreetLines);
		TestTrue(FString::Printf(TEXT("%s drawn"), *Entry.Key), WriteSvg(DrawingPath(Entry.Key), { Roads, Face, Kerbs, Streets, Cuts }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionMergeTaperTest, "DreamCity.Junctions.ARampMeetingAFreewayIsATaperNotAJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionMergeTaperTest::RunTest(const FString& Parameters)
{
	// A freeway 22 m wide along X, and a ramp 5.5 m wide meeting it from behind on its +Y side at 15 degrees.
	FDreamCityJunctionInput Input;
	Input.Legs = { Leg(1, 0, 2200), Leg(2, 180, 2200), Leg(3, 165, 550) };
	Input.Legs[0].bControlled = true;
	Input.Legs[1].bControlled = true;
	const FDreamCityJunction Junction = ShapeJunction(Input);
	TestTrue(TEXT("a taper"), Junction.bMerge);
	TestFalse(TEXT("no acute approach said"), HasIssue(Junction, EDreamCityJunctionIssue::AcuteApproach));
	TestEqual(TEXT("the freeway carries on, cut at the node"), Junction.Cuts[0].Setback, 0.0);
	TestEqual(TEXT("both ways"), Junction.Cuts[1].Setback, 0.0);
	// Its nearer kerb, 275 cm in, meets the freeway's kerb, 1100 cm out: (1100 + 275 cos 15) / sin 15 along it.
	const double Sin = FMath::Sin(FMath::DegreesToRadians(15.0));
	const double Cos = FMath::Cos(FMath::DegreesToRadians(15.0));
	const double Nose = (1100.0 + 275.0 * Cos) / Sin;
	TestEqual(TEXT("the ramp cut at its nose"), Junction.Cuts[2].Setback, Nose, 1.0);
	TestTrue(TEXT("no face across the freeway"), Junction.Polygon.IsEmpty());
	if (TestEqual(TEXT("one taper"), Junction.Tapers.Num(), 1))
	{
		TestEqual(TEXT("from its nose, and on as a lane of its own"), Junction.Tapers[0].Num(), 4);
		TestTrue(TEXT("counter-clockwise"), Area(Junction.Tapers[0]) > 0.0);
		bool bOutside = true;
		bool bLane = false;
		bool bEases = false;
		for (const FVector2D& Vertex : Junction.Tapers[0])
		{
			bOutside &= Vertex.Y >= 1100.0 - 1.0;
			// The lane as wide as the ramp, AuxiliaryLength past the node, then easing into the kerb over AuxiliaryTaper.
			bLane |= Vertex.Equals(FVector2D(Input.AuxiliaryLength, 1100.0 + 550.0), 1.0);
			bEases |= Vertex.Equals(FVector2D(Input.AuxiliaryLength + Input.AuxiliaryTaper, 1100.0), 1.0);
		}
		TestTrue(TEXT("lying outside the freeway's kerb"), bOutside);
		TestTrue(TEXT("a lane as wide as the ramp past the node"), bLane);
		TestTrue(TEXT("easing into the freeway's kerb"), bEases);
	}

	// Two ramps at one place, one each side -- a diamond's or a cloverleaf's -- each a taper of its own.
	FDreamCityJunctionInput Both = Input;
	Both.Legs.Add(Leg(4, 195, 550));
	const FDreamCityJunction Pair = ShapeJunction(Both);
	TestTrue(TEXT("both a taper"), Pair.bMerge && Pair.Tapers.Num() == 2);
	TestEqual(TEXT("the other ramp cut at its nose too"), Pair.Cuts[3].Setback, Nose, 1.0);

	// Without a freeway, the same roads are an acute approach, as before.
	FDreamCityJunctionInput Plain = Input;
	Plain.Legs[0].bControlled = false;
	Plain.Legs[1].bControlled = false;
	const FDreamCityJunction Y = ShapeJunction(Plain);
	TestFalse(TEXT("a street is no taper"), Y.bMerge);
	TestTrue(TEXT("but an acute approach"), HasIssue(Y, EDreamCityJunctionIssue::AcuteApproach));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
