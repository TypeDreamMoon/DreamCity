// Copyright DreamMoon. All Rights Reserved.

// Road surfaces between shaped junctions: a straight road joining two crosses vertex for vertex, a curved one
// whose offsets stay round its bend, and a block whose street lines -- the roads' and the corners' -- close
// round it without a gap.

#include "DreamCityRoadSurface.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoadSurfaceTests
{
	FDreamCityId RoadId(const uint64 Value)
	{
		return FDreamCityId(EDreamCityIdKind::Edge, Value);
	}

	/** A 12 m road with 3 m sidewalks and a 4 m crossing, leaving a node at the given angle. */
	FDreamCityJunctionLeg RoadLeg(const uint64 Id, const double Degrees)
	{
		FDreamCityJunctionLeg Leg;
		Leg.SubEdge = RoadId(Id);
		Leg.Direction = FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)));
		Leg.LeftHalfWidth = 600;
		Leg.RightHalfWidth = 600;
		Leg.LeftSidewalk = 300;
		Leg.RightSidewalk = 300;
		Leg.CornerRadius = 600;
		Leg.CrossingDepth = 400;
		Leg.Available = 5000;
		return Leg;
	}

	FDreamCityJunction Cross(const FVector2D& Center, const TArray<TPair<uint64, double>>& Legs)
	{
		FDreamCityJunctionInput Input;
		Input.Center = Center;
		for (const TPair<uint64, double>& Each : Legs)
		{
			Input.Legs.Add(RoadLeg(Each.Key, Each.Value));
		}
		return ShapeJunction(Input);
	}

	const FDreamCityJunctionCut& CutOf(const FDreamCityJunction& Junction, const uint64 Id)
	{
		return *Junction.Cuts.FindByPredicate([Id](const FDreamCityJunctionCut& Cut) { return Cut.SubEdge == RoadId(Id); });
	}

	FDreamCityRoadProfile Profile()
	{
		FDreamCityRoadProfile Profile;
		Profile.LeftHalfWidth = 600;
		Profile.RightHalfWidth = 600;
		Profile.LeftSidewalk = 300;
		Profile.RightSidewalk = 300;
		Profile.ForwardLanes = 2;
		Profile.BackwardLanes = 2;
		return Profile;
	}

	FDreamCityRoadSurfaceInput Between(const uint64 Id, const TArray<FVector>& Centerline, const FDreamCityJunction& From, const FDreamCityJunction& To)
	{
		FDreamCityRoadSurfaceInput Input;
		Input.SubEdge = RoadId(Id);
		Input.Centerline = Centerline;
		Input.Profile = Profile();
		Input.Start = { CutOf(From, Id), 400, true };
		Input.End = { CutOf(To, Id), 400, true };
		return Input;
	}

	bool SameXY(const FVector& A, const FVector2D& B)
	{
		return A.X == B.X && A.Y == B.Y;
	}

	TArray<FVector2D> Flat(const TArray<FVector>& Points)
	{
		TArray<FVector2D> Result;
		for (const FVector& Point : Points)
		{
			Result.Add(FVector2D(Point));
		}
		return Result;
	}

	TArray<FVector2D> Outline(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector2D> Result = Flat(Strip.Left);
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Result.Add(FVector2D(Strip.Right[Index]));
		}
		return Result;
	}

	double PolygonArea(const TArray<FVector2D>& Polygon)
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

	/** A 100 m square block with a cross at each corner; its roads run counter-clockwise round it, so the block
	 *  lies on each road's right. */
	struct FBlock
	{
		TArray<FDreamCityJunction> Junctions;
		TArray<FDreamCityRoadSurface> Roads;

		FBlock()
		{
			Junctions = {
				Cross(FVector2D(0, 0), { { 1, 0 }, { 4, 90 }, { 101, 180 }, { 102, 270 } }),
				Cross(FVector2D(10000, 0), { { 2, 90 }, { 1, 180 }, { 201, 0 }, { 202, 270 } }),
				Cross(FVector2D(10000, 10000), { { 3, 180 }, { 2, 270 }, { 301, 0 }, { 302, 90 } }),
				Cross(FVector2D(0, 10000), { { 4, 270 }, { 3, 0 }, { 401, 90 }, { 402, 180 } }),
			};
			const FVector Corners[] = { FVector(0, 0, 0), FVector(10000, 0, 0), FVector(10000, 10000, 0), FVector(0, 10000, 0) };
			for (int32 Side = 0; Side < 4; ++Side)
			{
				Roads.Add(BuildRoadSurface(Between(Side + 1, { Corners[Side], Corners[(Side + 1) % 4] }, Junctions[Side], Junctions[(Side + 1) % 4])));
			}
		}
	};
}

using namespace DreamCityRoadSurfaceTests;
using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadStraightTest, "DreamCity.Roads.AStraightRoadJoinsItsJunctionsVertexForVertex",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadStraightTest::RunTest(const FString& Parameters)
{
	const FDreamCityJunction West = Cross(FVector2D(0, 0), { { 1, 0 }, { 11, 90 }, { 12, 180 }, { 13, 270 } });
	const FDreamCityJunction East = Cross(FVector2D(10000, 0), { { 1, 180 }, { 21, 0 }, { 22, 90 }, { 23, 270 } });
	const FDreamCityRoadSurface Surface = BuildRoadSurface(Between(1, { FVector(0, 0, 0), FVector(10000, 0, 0) }, West, East));
	TestTrue(TEXT("no issues"), Surface.Issues.IsEmpty());

	// Driving east, +Y is on the right. The road starts where the west junction cut it and ends where the east
	// one did -- whose left, seen from its own node, is the road's right.
	const FDreamCityJunctionCut& Start = CutOf(West, 1);
	const FDreamCityJunctionCut& End = CutOf(East, 1);
	const FDreamCityRoadStrip& Way = Surface.Carriageway;
	TestTrue(TEXT("starts on the west cut"), SameXY(Way.Left[0], Start.Left) && SameXY(Way.Right[0], Start.Right));
	TestTrue(TEXT("ends on the east cut"), SameXY(Way.Left.Last(), End.Right) && SameXY(Way.Right.Last(), End.Left));
	TestTrue(TEXT("its right kerb is on +Y"), Way.Right[0].Equals(FVector(1200, 600, 0), 0.01));
	TestTrue(TEXT("the sidewalks end on the street lines"), SameXY(Surface.LeftSidewalk.Left[0], Start.StreetLeft) && SameXY(Surface.RightSidewalk.Right.Last(), End.StreetLeft));

	// Texture coordinates measure from the start node, whatever the cut.
	TestEqual(TEXT("U starts 12 m along"), Way.LeftUV[0].X, 1200.0, 0.01);
	TestEqual(TEXT("U ends 88 m along"), Way.RightUV.Last().X, 8800.0, 0.01);
	TestTrue(TEXT("V runs kerb to kerb"), Way.LeftUV[0].Y == -600.0 && Way.RightUV[0].Y == 600.0);

	TestTrue(TEXT("a 4 m crossing at each end"), Surface.StartCrossing.Left.Last().Equals(FVector(1600, -600, 0), 0.01) && Surface.EndCrossing.Right[0].Equals(FVector(8400, 600, 0), 0.01));
	TestTrue(TEXT("no median"), Surface.Median.IsEmpty());

	// Paint from 1 m past one crossing to 1 m short of the other: a centre line, a lane line each way, and a stop
	// line across the lanes arriving at each junction.
	TArray<EDreamCityRoadMarking> Kinds;
	for (const FDreamCityRoadMarking& Marking : Surface.Markings)
	{
		Kinds.Add(Marking.Kind);
	}
	TestEqual(TEXT("the paint"), Kinds, TArray<EDreamCityRoadMarking>({ EDreamCityRoadMarking::Centre, EDreamCityRoadMarking::Lane, EDreamCityRoadMarking::Lane, EDreamCityRoadMarking::Stop, EDreamCityRoadMarking::Stop }));
	if (Kinds.Num() == 5)
	{
		TestTrue(TEXT("the centre line"), Surface.Markings[0].Points[0].Equals(FVector(1700, 0, 0), 0.01) && Surface.Markings[0].Points.Last().Equals(FVector(8300, 0, 0), 0.01));
		TestEqual(TEXT("the westbound lane line"), Surface.Markings[1].Points[0].Y, -300.0, 0.01);
		TestEqual(TEXT("the eastbound lane line"), Surface.Markings[2].Points[0].Y, 300.0, 0.01);
		TestTrue(TEXT("westbound traffic stops at the west junction, on its right"), Surface.Markings[3].Points[0].Equals(FVector(1700, -600, 0), 0.01) && Surface.Markings[3].Points[1].Equals(FVector(1700, 0, 0), 0.01));
		TestTrue(TEXT("eastbound traffic stops at the east junction, on its right"), Surface.Markings[4].Points[0].Equals(FVector(8300, 0, 0), 0.01) && Surface.Markings[4].Points[1].Equals(FVector(8300, 600, 0), 0.01));
	}

	// Keeping left puts the eastbound lanes on -Y; a median replaces the centre line.
	FDreamCityRoadSurfaceInput Left = Between(1, { FVector(0, 0, 0), FVector(10000, 0, 0) }, West, East);
	Left.Profile.bKeepRight = false;
	Left.Profile.Median = 200;
	const FDreamCityRoadSurface KeptLeft = BuildRoadSurface(Left);
	TestTrue(TEXT("a 2 m median"), !KeptLeft.Median.IsEmpty() && KeptLeft.Median.LeftUV[0].Y == -100.0 && KeptLeft.Median.RightUV[0].Y == 100.0);
	const FDreamCityRoadMarking* Stop = KeptLeft.Markings.FindByPredicate([](const FDreamCityRoadMarking& Marking) { return Marking.Kind == EDreamCityRoadMarking::Stop && Marking.Points[0].X > 5000; });
	TestTrue(TEXT("eastbound traffic stops on -Y, short of the median"), Stop && Stop->Points[0].Equals(FVector(8300, -600, 0), 0.01) && Stop->Points[1].Equals(FVector(8300, -100, 0), 0.01));
	TestFalse(TEXT("and there is no centre line"), KeptLeft.Markings.ContainsByPredicate([](const FDreamCityRoadMarking& Marking) { return Marking.Kind == EDreamCityRoadMarking::Centre; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadCurveTest, "DreamCity.Roads.ACurvedRoadKeepsItsWidthRoundTheBend",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadCurveTest::RunTest(const FString& Parameters)
{
	// A quarter turn of 50 m radius round (0, 50 m), climbing 5 m, between two dead ends. Leaving east from the
	// origin it turns towards +Y: to the driver's right.
	const FVector2D Center(0, 5000);
	TArray<FVector> Centerline;
	for (int32 Step = 0; Step <= 32; ++Step)
	{
		const double Angle = FMath::DegreesToRadians(-90.0 + 90.0 * Step / 32);
		Centerline.Add(FVector(Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 5000, 500.0 * Step / 32));
	}
	double Length = 0;
	for (int32 Index = 1; Index < Centerline.Num(); ++Index)
	{
		Length += FVector2D::Distance(FVector2D(Centerline[Index - 1]), FVector2D(Centerline[Index]));
	}

	// Each dead end's road leaves along the centreline's first stretch, as a layout would aim it.
	const auto DeadEnd = [](const FVector& Node, const FVector& Next)
	{
		FDreamCityJunctionInput Input;
		Input.Center = FVector2D(Node);
		FDreamCityJunctionLeg Only = RoadLeg(1, 0);
		Only.Direction = FVector2D(Next - Node);
		Input.Legs = { Only };
		return ShapeJunction(Input);
	};
	FDreamCityRoadSurfaceInput Input = Between(1, Centerline, DeadEnd(Centerline[0], Centerline[1]), DeadEnd(Centerline.Last(), Centerline.Last(1)));
	Input.Start.Crossing = 0;
	Input.End.Crossing = 0;
	const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
	TestTrue(TEXT("no issues"), Surface.Issues.IsEmpty());

	const FDreamCityRoadStrip& Way = Surface.Carriageway;
	bool bRound = Way.Left.Num() == Centerline.Num();
	for (int32 Index = 0; bRound && Index < Way.Left.Num(); ++Index)
	{
		bRound &= FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Way.Right[Index]), Center), 4400.0, 0.5);
		bRound &= FMath::IsNearlyEqual(FVector2D::Distance(FVector2D(Way.Left[Index]), Center), 5600.0, 0.5);
	}
	TestTrue(TEXT("the right kerb runs 6 m inside the centreline all the way, the left 6 m outside"), bRound);
	TestEqual(TEXT("U ends at the centreline's length"), Way.LeftUV.Last().X, Length, 1e-6);
	TestTrue(TEXT("the road climbs with its centreline"), Way.Left[0].Z == 0.0 && Way.Right.Last().Z == 500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadBlockTest, "DreamCity.Roads.StreetLinesCloseRoundABlock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadBlockTest::RunTest(const FString& Parameters)
{
	const FBlock Block;
	for (const FDreamCityRoadSurface& Surface : Block.Roads)
	{
		TestTrue(FString::Printf(TEXT("road %s has no issues"), *Surface.SubEdge.ToString()), Surface.Issues.IsEmpty());
	}

	// Round the block: each road's right street line, then the corner's street line backwards to the next road.
	TArray<FVector2D> Lot;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const TArray<FVector2D> Along = Flat(Block.Roads[Side].RightSidewalk.Right);
		const FDreamCityJunction& Corner = Block.Junctions[(Side + 1) % 4];
		const TArray<FVector2D>* Line = Corner.StreetLines.FindByPredicate([&Along](const TArray<FVector2D>& Each) { return Each.Last() == Along.Last(); });
		if (!TestNotNull(TEXT("a corner street line meets the road's"), Line))
		{
			return false;
		}
		const FVector2D NextStart = FVector2D(Block.Roads[(Side + 1) % 4].RightSidewalk.Right[0]);
		TestTrue(TEXT("and leads exactly to the next road's"), (*Line)[0] == NextStart);
		Lot.Append(Along);
		for (int32 Index = Line->Num() - 2; Index > 0; --Index)
		{
			Lot.Add((*Line)[Index]);
		}
	}

	// 82 m square less a 3 m rounding at each corner; the roundings are polylines, hence the tolerance.
	const double Expected = 8200.0 * 8200.0 - 4 * (300.0 * 300.0 - UE_DOUBLE_PI * 300.0 * 300.0 / 4.0);
	TestTrue(FString::Printf(TEXT("the lot's area %.0f is the hand-worked %.0f"), PolygonArea(Lot), Expected), FMath::IsNearlyEqual(PolygonArea(Lot), Expected, 5000.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadDrawingTest, "DreamCity.Roads.DrawingShowsABlockWithItsRoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadDrawingTest::RunTest(const FString& Parameters)
{
	// Not a check: a drawing under Saved/DreamCity/Drawings, for a person to look at.
	const FBlock Block;
	FSvgLayer Sidewalks;
	Sidewalks.Fill = TEXT("#d8d3c6");
	Sidewalks.Stroke = TEXT("none");
	FSvgLayer Asphalt;
	Asphalt.Fill = TEXT("#5d636b");
	Asphalt.Stroke = TEXT("none");
	FSvgLayer Crossings;
	Crossings.Fill = TEXT("#e8e8e8");
	Crossings.Stroke = TEXT("none");
	Crossings.Opacity = 0.7;
	FSvgLayer Paint;
	Paint.Stroke = TEXT("#f2f2f2");
	Paint.StrokeWidth = 1.0;
	FSvgLayer Stops;
	Stops.Stroke = TEXT("#ffffff");
	Stops.StrokeWidth = 2.0;
	FSvgLayer Kerbs;
	Kerbs.Stroke = TEXT("#1d2026");
	Kerbs.StrokeWidth = 1.0;

	for (const FDreamCityJunction& Junction : Block.Junctions)
	{
		Asphalt.Polygons.Add(Junction.Polygon);
		for (int32 Corner = 0; Corner < Junction.Kerbs.Num(); ++Corner)
		{
			TArray<FVector2D> Piece = Junction.Kerbs[Corner];
			for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
			{
				Piece.Add(Junction.StreetLines[Corner][Index]);
			}
			Sidewalks.Polygons.Add(Piece);
			Kerbs.Lines.Add(Junction.Kerbs[Corner]);
		}
	}
	for (const FDreamCityRoadSurface& Surface : Block.Roads)
	{
		Asphalt.Polygons.Add(Outline(Surface.Carriageway));
		Sidewalks.Polygons.Add(Outline(Surface.LeftSidewalk));
		Sidewalks.Polygons.Add(Outline(Surface.RightSidewalk));
		Crossings.Polygons.Add(Outline(Surface.StartCrossing));
		Crossings.Polygons.Add(Outline(Surface.EndCrossing));
		Kerbs.Lines.Add(Flat(Surface.Carriageway.Left));
		Kerbs.Lines.Add(Flat(Surface.Carriageway.Right));
		for (const FDreamCityRoadMarking& Marking : Surface.Markings)
		{
			(Marking.Kind == EDreamCityRoadMarking::Stop ? Stops : Paint).Lines.Add(Flat(Marking.Points));
		}
	}
	TestTrue(TEXT("drawn"), WriteSvg(DrawingPath(TEXT("Road_Block")), { Sidewalks, Asphalt, Crossings, Paint, Stops, Kerbs }, 900.0, 600.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
