// Copyright DreamMoon. All Rights Reserved.

// A road's paint as its class says: the centre line white, yellow, two yellow or broken; the lines between lanes unbroken,
// or broken but for the last 30 m before the stop line their lanes come to; a shoulder and a bicycle lane by each kerb; a yellow
// line along each kerb nobody parks by; a diamond in each lane before a crossing; and the junctions its roads come into paved in
// colour.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityRoadSurface.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLinePaintTests
{
	/** A road 100 m along +X, 12 m wide with 3 m sidewalks, two lanes each way, cut 10 m in from each node with a 4 m crossing and
	 *  a stop line at each end: its paint runs from 15 m to 85 m. */
	FDreamCityRoadSurfaceInput Road()
	{
		FDreamCityRoadSurfaceInput Input;
		Input.SubEdge = FDreamCityId(EDreamCityIdKind::Edge, 1);
		Input.Centerline = { FVector(0.0, 0.0, 0.0), FVector(10000.0, 0.0, 0.0) };
		FDreamCityRoadProfile& Profile = Input.Profile;
		Profile.LeftHalfWidth = 600;
		Profile.RightHalfWidth = 600;
		Profile.LeftSidewalk = 300;
		Profile.RightSidewalk = 300;
		Profile.ForwardLanes = 2;
		Profile.BackwardLanes = 2;
		// Seen from each end's node: at the start driving along +X, its right +Y; at the end driving back, its right -Y.
		FDreamCityJunctionCut Start;
		Start.Setback = 1000;
		Start.Left = FVector2D(1000, -600);
		Start.Right = FVector2D(1000, 600);
		Start.StreetLeft = FVector2D(1000, -900);
		Start.StreetRight = FVector2D(1000, 900);
		FDreamCityJunctionCut End;
		End.Setback = 1000;
		End.Left = FVector2D(9000, 600);
		End.Right = FVector2D(9000, -600);
		End.StreetLeft = FVector2D(9000, 900);
		End.StreetRight = FVector2D(9000, -900);
		Input.Start = { Start, 400, true };
		Input.End = { End, 400, true };
		return Input;
	}

	constexpr double PaintFrom = 1500.0;
	constexpr double PaintTo = 8500.0;

	/** The markings of a kind whose points all lie Y off the centreline, each as the span of X it runs over. */
	TArray<TPair<double, double>> Spans(const FDreamCityRoadSurface& Surface, const EDreamCityRoadMarking Kind, const double Y, bool* bOutYellow = nullptr)
	{
		TArray<TPair<double, double>> Out;
		for (const FDreamCityRoadMarking& Line : Surface.Markings)
		{
			if (Line.Kind == Kind && Line.Points.Num() >= 2 && !Line.Points.ContainsByPredicate([Y](const FVector& Point) { return FMath::Abs(Point.Y - Y) > 0.5; }))
			{
				Out.Emplace(Line.Points[0].X, Line.Points.Last().X);
				if (bOutYellow)
				{
					*bOutYellow = Line.bYellow;
				}
			}
		}
		Out.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
		return Out;
	}
}

using namespace DreamCityLinePaintTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCentreLineTest, "DreamCity.Roads.Paint.ACentreLineIsPaintedAsItsClassSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCentreLineTest::RunTest(const FString& Parameters)
{
	// As a road has always been: one white line, unbroken, from paint's start to its end.
	{
		bool bYellow = true;
		const TArray<TPair<double, double>> White = Spans(BuildRoadSurface(Road()), EDreamCityRoadMarking::Centre, 0.0, &bYellow);
		TestTrue(FString::Printf(TEXT("white: one unbroken line (%d)"), White.Num()), White.Num() == 1 && FMath::IsNearlyEqual(White[0].Key, PaintFrom, 1.0)
			&& FMath::IsNearlyEqual(White[0].Value, PaintTo, 1.0) && !bYellow);
	}
	// Yellow: the same line, yellow.
	{
		FDreamCityRoadSurfaceInput Input = Road();
		Input.Profile.CentreLine = EDreamCityCentreLine::Yellow;
		bool bYellow = false;
		const TArray<TPair<double, double>> Yellow = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::Centre, 0.0, &bYellow);
		TestTrue(TEXT("yellow: one unbroken yellow line"), Yellow.Num() == 1 && bYellow);
	}
	// Two yellow lines, 15 cm either side of the middle, and none on it.
	{
		FDreamCityRoadSurfaceInput Input = Road();
		Input.Profile.CentreLine = EDreamCityCentreLine::DoubleYellow;
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
		bool bLeft = false;
		bool bRight = false;
		const TArray<TPair<double, double>> Left = Spans(Surface, EDreamCityRoadMarking::Centre, -15.0, &bLeft);
		const TArray<TPair<double, double>> Right = Spans(Surface, EDreamCityRoadMarking::Centre, 15.0, &bRight);
		TestTrue(TEXT("double yellow: a yellow line each side of the middle"), Left.Num() == 1 && Right.Num() == 1 && bLeft && bRight);
		TestEqual(TEXT("and none on it"), Spans(Surface, EDreamCityRoadMarking::Centre, 0.0).Num(), 0);
	}
	// Broken: white dashes 5 m long, 5 m apart, from where the paint starts.
	{
		FDreamCityRoadSurfaceInput Input = Road();
		Input.Profile.CentreLine = EDreamCityCentreLine::Dashed;
		bool bYellow = true;
		const TArray<TPair<double, double>> Dashes = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::Centre, 0.0, &bYellow);
		bool bEven = Dashes.Num() == 7 && !bYellow;
		for (int32 Dash = 0; bEven && Dash < Dashes.Num(); ++Dash)
		{
			bEven &= FMath::IsNearlyEqual(Dashes[Dash].Key, PaintFrom + 1000.0 * Dash, 1.0) && FMath::IsNearlyEqual(Dashes[Dash].Value - Dashes[Dash].Key, 500.0, 1.0);
		}
		TestTrue(FString::Printf(TEXT("dashed: seven white dashes 5 m long every 10 m (%d)"), Dashes.Num()), bEven);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLaneLineTest, "DreamCity.Roads.Paint.ALaneLineIsBrokenButBeforeItsStopLine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLaneLineTest::RunTest(const FString& Parameters)
{
	// Unbroken, as a road has always been.
	TestEqual(TEXT("solid: one line between the lanes each way"), Spans(BuildRoadSurface(Road()), EDreamCityRoadMarking::Lane, 300.0).Num(), 1);

	// Broken: the lanes going +X, right of the middle, come to the stop line at 85 m and the line between them is unbroken over
	// the 30 m before it, dashes 6 m long and 9 m apart before that; the lanes going back come to the one at 15 m.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.LaneLine = EDreamCityLaneLine::Dashed;
	const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
	const TArray<TPair<double, double>> Forward = Spans(Surface, EDreamCityRoadMarking::Lane, 300.0);
	const TArray<TPair<double, double>> Backward = Spans(Surface, EDreamCityRoadMarking::Lane, -300.0);
	TestTrue(FString::Printf(TEXT("forward: dashes, then unbroken over the last 30 m (%d pieces)"), Forward.Num()), Forward.Num() >= 3
		&& FMath::IsNearlyEqual(Forward.Last().Key, PaintTo - 3000.0, 1.0) && FMath::IsNearlyEqual(Forward.Last().Value, PaintTo, 1.0)
		&& FMath::IsNearlyEqual(Forward[0].Key, PaintFrom, 1.0) && FMath::IsNearlyEqual(Forward[0].Value - Forward[0].Key, 600.0, 1.0)
		&& FMath::IsNearlyEqual(Forward[1].Key - Forward[0].Value, 900.0, 1.0));
	TestTrue(FString::Printf(TEXT("backward: unbroken over the first 30 m, then dashes (%d pieces)"), Backward.Num()), Backward.Num() >= 3
		&& FMath::IsNearlyEqual(Backward[0].Key, PaintFrom, 1.0) && FMath::IsNearlyEqual(Backward[0].Value, PaintFrom + 3000.0, 1.0)
		&& FMath::IsNearlyEqual(Backward[1].Value - Backward[1].Key, 600.0, 1.0));

	// Where its lanes stop at no line, broken all the way.
	Input.End.bStop = false;
	const TArray<TPair<double, double>> Running = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::Lane, 300.0);
	TestTrue(TEXT("no stop line: no unbroken stretch"), !Running.IsEmpty() && Running.Last().Value - Running.Last().Key <= 600.0 + 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKerbStripsTest, "DreamCity.Roads.Paint.AShoulderAndABicycleLaneRunByTheKerb",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKerbStripsTest::RunTest(const FString& Parameters)
{
	// A lane each way, 6 m from the middle to each kerb.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.ForwardLanes = 1;
	Input.Profile.BackwardLanes = 1;

	// A shoulder of 75 cm: a line along its inside each side, the lanes narrower by it.
	{
		FDreamCityRoadSurfaceInput Shouldered = Input;
		Shouldered.Profile.Shoulder = 75;
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Shouldered);
		TestTrue(TEXT("a line along the inside of each shoulder"), Spans(Surface, EDreamCityRoadMarking::Edge, 525.0).Num() == 1 && Spans(Surface, EDreamCityRoadMarking::Edge, -525.0).Num() == 1);
		TestTrue(TEXT("no bicycle lane"), Surface.LeftBikeLane.IsEmpty() && Surface.RightBikeLane.IsEmpty());
		const FDreamCityRoadLane* Lane = Surface.Lanes.FindByPredicate([](const FDreamCityRoadLane& Each) { return Each.bForward; });
		TestTrue(FString::Printf(TEXT("the lane between the middle and the shoulder (%.0f wide)"), Lane ? Lane->Width : 0.0), Lane && FMath::IsNearlyEqual(Lane->Width, 525.0, 0.5)
			&& FMath::IsNearlyEqual(Lane->Points[Lane->Points.Num() / 2].Y, 262.5, 0.5));
	}
	// A bicycle lane of 1.5 m by each kerb, parking of 2 m inside it: the bicycle lane painted from the kerb in, a line along its
	// inside and one between the parking and the lane; the parking where it was, moved in.
	{
		FDreamCityRoadSurfaceInput Cycled = Input;
		Cycled.Profile.BikeLane = 150;
		Cycled.Profile.LeftParking = 200;
		Cycled.Profile.RightParking = 200;
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Cycled);
		const auto Across = [](const FDreamCityRoadStrip& Strip, const int32 Row) { return TPair<double, double>(Strip.Left[Row].Y, Strip.Right[Row].Y); };
		TestTrue(TEXT("a bicycle lane each side, in one piece, from the kerb 1.5 m in"), Surface.RightBikeLane.Num() == 1 && Surface.LeftBikeLane.Num() == 1
			&& FMath::IsNearlyEqual(Across(Surface.RightBikeLane[0], 0).Key, 450.0, 0.5) && FMath::IsNearlyEqual(Across(Surface.RightBikeLane[0], 0).Value, 600.0, 0.5)
			&& FMath::IsNearlyEqual(Across(Surface.LeftBikeLane[0], 0).Key, -600.0, 0.5) && FMath::IsNearlyEqual(Across(Surface.LeftBikeLane[0], 0).Value, -450.0, 0.5));
		TestTrue(TEXT("painted where the rest is: crossing to crossing"), Surface.RightBikeLane.Num() == 1 && FMath::IsNearlyEqual(Surface.RightBikeLane[0].Left[0].X, PaintFrom, 1.0)
			&& FMath::IsNearlyEqual(Surface.RightBikeLane[0].Left.Last().X, PaintTo, 1.0));
		TestTrue(TEXT("the parking inside it"), !Surface.RightParking.IsEmpty() && FMath::IsNearlyEqual(Across(Surface.RightParking, 0).Key, 250.0, 0.5)
			&& FMath::IsNearlyEqual(Across(Surface.RightParking, 0).Value, 450.0, 0.5));
		TestTrue(TEXT("a line along the bicycle lane's inside, and the parking's"), Spans(Surface, EDreamCityRoadMarking::Edge, 450.0).Num() == 1
			&& Spans(Surface, EDreamCityRoadMarking::Parking, 250.0).Num() == 1);
	}
	// More than the road has room for: each lane keeps 2 m, the rest shared in proportion.
	{
		FDreamCityRoadSurfaceInput Crowded = Input;
		Crowded.Profile.Shoulder = 300;
		Crowded.Profile.BikeLane = 300;
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Crowded);
		const FDreamCityRoadLane* Lane = Surface.Lanes.FindByPredicate([](const FDreamCityRoadLane& Each) { return Each.bForward; });
		TestTrue(FString::Printf(TEXT("each lane 2 m (%.0f)"), Lane ? Lane->Width : 0.0), Lane && FMath::IsNearlyEqual(Lane->Width, 200.0, 0.5));
		TestTrue(TEXT("the shoulder and the bicycle lane narrower in proportion, 2 m each"), Spans(Surface, EDreamCityRoadMarking::Edge, 400.0).Num() == 1
			&& Spans(Surface, EDreamCityRoadMarking::Edge, 200.0).Num() == 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNoParkingTest, "DreamCity.Roads.Paint.AYellowLineAlongAKerbSaysNobodyParksThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNoParkingTest::RunTest(const FString& Parameters)
{
	// As a road has always been: none.
	TestEqual(TEXT("none unless the class says"), Spans(BuildRoadSurface(Road()), EDreamCityRoadMarking::NoParking, 580.0).Num(), 0);

	// Unbroken: a yellow line 20 cm in from each kerb, where the rest of the paint runs.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.NoParking = EDreamCityNoParking::Solid;
	{
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
		bool bLeftYellow = false;
		bool bRightYellow = false;
		const TArray<TPair<double, double>> Left = Spans(Surface, EDreamCityRoadMarking::NoParking, -580.0, &bLeftYellow);
		const TArray<TPair<double, double>> Right = Spans(Surface, EDreamCityRoadMarking::NoParking, 580.0, &bRightYellow);
		TestTrue(TEXT("solid: one yellow line by each kerb, crossing to crossing"), Left.Num() == 1 && Right.Num() == 1 && bLeftYellow && bRightYellow
			&& FMath::IsNearlyEqual(Right[0].Key, PaintFrom, 1.0) && FMath::IsNearlyEqual(Right[0].Value, PaintTo, 1.0));
	}
	// Broken: dashes a metre long a metre apart.
	Input.Profile.NoParking = EDreamCityNoParking::Dashed;
	{
		const TArray<TPair<double, double>> Dashes = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::NoParking, 580.0);
		bool bEven = Dashes.Num() == 35;
		for (int32 Dash = 0; bEven && Dash < Dashes.Num(); ++Dash)
		{
			bEven &= FMath::IsNearlyEqual(Dashes[Dash].Key, PaintFrom + 200.0 * Dash, 1.0) && FMath::IsNearlyEqual(Dashes[Dash].Value - Dashes[Dash].Key, 100.0, 1.0);
		}
		TestTrue(FString::Printf(TEXT("dashed: a dash a metre long every 2 m (%d)"), Dashes.Num()), bEven);
	}
	// Where cars park by a kerb, no line by it.
	Input.Profile.NoParking = EDreamCityNoParking::Solid;
	Input.Profile.RightParking = 200;
	{
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
		TestEqual(TEXT("none by the kerb cars park by"), Spans(Surface, EDreamCityRoadMarking::NoParking, 580.0).Num(), 0);
		TestEqual(TEXT("still one by the other"), Spans(Surface, EDreamCityRoadMarking::NoParking, -580.0).Num(), 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDiamondsTest, "DreamCity.Roads.Paint.ADiamondSaysACrossingIsAhead",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDiamondsTest::RunTest(const FString& Parameters)
{
	const auto Sides = [](const FDreamCityRoadSurface& Surface)
	{
		return Surface.Markings.FilterByPredicate([](const FDreamCityRoadMarking& Line) { return Line.Kind == EDreamCityRoadMarking::Diamond; });
	};
	TestEqual(TEXT("none unless the class says"), Sides(BuildRoadSurface(Road())).Num(), 0);

	// The lanes going +X come to the crossing at the end, its near side at 86 m: a diamond in each 38 m and 58 m before it,
	// centred on 48 m and 28 m; the lanes going back, to the one at the start, its near side at 14 m: on 52 m and 72 m.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.bDiamonds = true;
	const TArray<FDreamCityRoadMarking> Diamonds = Sides(BuildRoadSurface(Input));
	TestEqual(TEXT("four sides of a diamond in each of the four lanes, twice"), Diamonds.Num(), 32);
	int32 Astray = 0;
	for (const FDreamCityRoadMarking& Side : Diamonds)
	{
		for (const FVector& Point : Side.Points)
		{
			const bool bForward = Point.Y > 0.0;
			const double Lane = bForward ? (Point.Y < 300.0 ? 150.0 : 450.0) : (Point.Y > -300.0 ? -150.0 : -450.0);
			const bool bAlong = bForward ? FMath::Abs(Point.X - 4800.0) <= 151.0 || FMath::Abs(Point.X - 2800.0) <= 151.0
				: FMath::Abs(Point.X - 5200.0) <= 151.0 || FMath::Abs(Point.X - 7200.0) <= 151.0;
			Astray += bAlong && FMath::Abs(Point.Y - Lane) <= 75.5 ? 0 : 1;
		}
	}
	TestEqual(TEXT("each in the middle of its lane, where it should be"), Astray, 0);

	// A road too short for a diamond before its crossings has none.
	Input.Centerline = { FVector(0.0, 0.0, 0.0), FVector(5000.0, 0.0, 0.0) };
	Input.End.Cut.Left = FVector2D(4000, 600);
	Input.End.Cut.Right = FVector2D(4000, -600);
	TestEqual(TEXT("no room, none"), Sides(BuildRoadSurface(Input)).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityJunctionPavingTest, "DreamCity.Roads.Paint.AJunctionIsPavedInColourWhereItsRoadsSay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityJunctionPavingTest::RunTest(const FString& Parameters)
{
	// An avenue along X whose class paves its junctions, two streets crossing it at x = 0 and x = 60 m, and a third street along
	// y = 50 m crossing them, of a class that does not.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Paved.dct"), TEXT(R"DCT(city Paved(Seed = 1)
{
    Boundary = rect(Size = (200m, 200m), Center = (30m, 0m));
    network {
        Main = line((-60m, 0m), (120m, 0m), Class = Avenue);
        West = line((0m, -90m), (0m, 90m), Class = Street);
        East = line((60m, -90m), (60m, 90m), Class = Street);
        North = line((-60m, 50m), (120m, 50m), Class = Street);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); JunctionPaving = true; }
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); }
    }
    district Town { Fill = none; }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Paved.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityNetwork& Network = Built.Layout.Network;
	const auto JunctionAt = [&](const FVector2D& At) -> const FDreamCityJunction*
	{
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Built.Layout.Streets.Junctions.Num(); ++Node)
		{
			if (FVector2D::Distance(FVector2D(Network.Nodes[Node].Position), At) < 100.0)
			{
				return &Built.Layout.Streets.Junctions[Node];
			}
		}
		return nullptr;
	};
	for (const FVector2D& Avenue : { FVector2D(0.0, 0.0), FVector2D(6000.0, 0.0) })
	{
		const FDreamCityJunction* Junction = JunctionAt(Avenue);
		TestTrue(FString::Printf(TEXT("the avenue's junction at %s paved"), *Avenue.ToString()), Junction && Junction->bPaved);
	}
	for (const FVector2D& Streets : { FVector2D(0.0, 5000.0), FVector2D(6000.0, 5000.0) })
	{
		const FDreamCityJunction* Junction = JunctionAt(Streets);
		TestTrue(FString::Printf(TEXT("the streets' junction at %s not"), *Streets.ToString()), Junction && !Junction->bPaved);
	}

	// Baked: the paved faces drawn in ColourPaving, over the avenue's junctions and none of the streets'.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const auto Covered = [&Data](const EDreamCitySurfaceKind Kind, const FVector2D& At)
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == Kind && Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector2D A(Surface.Positions[Surface.Indices[Index]].X, Surface.Positions[Surface.Indices[Index]].Y);
				const FVector2D B(Surface.Positions[Surface.Indices[Index + 1]].X, Surface.Positions[Surface.Indices[Index + 1]].Y);
				const FVector2D C(Surface.Positions[Surface.Indices[Index + 2]].X, Surface.Positions[Surface.Indices[Index + 2]].Y);
				const double D1 = FVector2D::CrossProduct(B - A, At - A);
				const double D2 = FVector2D::CrossProduct(C - B, At - B);
				const double D3 = FVector2D::CrossProduct(A - C, At - C);
				if ((D1 >= 0 && D2 >= 0 && D3 >= 0) || (D1 <= 0 && D2 <= 0 && D3 <= 0))
				{
					return true;
				}
			}
		}
		return false;
	};
	TestTrue(TEXT("the avenue's junction drawn in colour, not asphalt"), Covered(EDreamCitySurfaceKind::ColourPaving, FVector2D(0.0, 0.0)) && !Covered(EDreamCitySurfaceKind::Carriageway, FVector2D(0.0, 0.0)));
	TestTrue(TEXT("the streets' junction in asphalt"), Covered(EDreamCitySurfaceKind::Carriageway, FVector2D(0.0, 5000.0)) && !Covered(EDreamCitySurfaceKind::ColourPaving, FVector2D(0.0, 5000.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTactileTest, "DreamCity.Roads.Tactile.ASidewalkGuidesPeopleToItsCrossings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTactileTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("none unless the class says"), BuildRoadSurface(Road()).RightTactile.IsEmpty());

	// 3 m sidewalks, kerbs 6 m off the middle, crossings 4 m deep at each end from 10 m and to 90 m; the guiding strip 1.6 m in.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.Tactile = 160;
	const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
	const auto Spread = [](const FDreamCityRoadStrip& Strip)
	{
		FBox2D Box(ForceInit);
		for (const TArray<FVector>* Side : { &Strip.Left, &Strip.Right })
		{
			for (const FVector& Point : *Side)
			{
				Box += FVector2D(Point);
			}
		}
		return Box;
	};
	const auto Has = [&Spread](const TArray<FDreamCityRoadStrip>& Strips, const FBox2D& Want)
	{
		return Strips.ContainsByPredicate([&](const FDreamCityRoadStrip& Strip)
		{
			const FBox2D Box = Spread(Strip);
			return Box.Min.Equals(Want.Min, 1.0) && Box.Max.Equals(Want.Max, 1.0);
		});
	};
	TestEqual(TEXT("a guiding strip, and at each crossing its warning and a piece across to it: the right"), Surface.RightTactile.Num(), 5);
	TestEqual(TEXT("and the left"), Surface.LeftTactile.Num(), 5);
	TestTrue(TEXT("the guiding strip 1.6 m in, from one crossing's middle to the other's"), Has(Surface.RightTactile, FBox2D(FVector2D(1200, 745), FVector2D(8800, 775))));
	TestTrue(TEXT("the warning by the kerb, as wide as each crossing"), Has(Surface.RightTactile, FBox2D(FVector2D(1000, 600), FVector2D(1400, 660)))
		&& Has(Surface.RightTactile, FBox2D(FVector2D(8600, 600), FVector2D(9000, 660))));
	TestTrue(TEXT("a piece from each warning across to the strip, at the crossing's middle"), Has(Surface.RightTactile, FBox2D(FVector2D(1185, 660), FVector2D(1215, 745)))
		&& Has(Surface.RightTactile, FBox2D(FVector2D(8785, 660), FVector2D(8815, 745))));
	TestTrue(TEXT("the left the same, mirrored"), Has(Surface.LeftTactile, FBox2D(FVector2D(1200, -775), FVector2D(8800, -745))));
	const FDreamCityRoadStrip* Guide = Surface.RightTactile.FindByPredicate([&Spread](const FDreamCityRoadStrip& Strip) { return Spread(Strip).GetSize().X > 7000.0; });
	TestTrue(TEXT("a row every metre along it"), Guide && Guide->Left.Num() >= 76);

	// A sidewalk too narrow for the strip and the paving outside it has none.
	Input.Profile.LeftSidewalk = 180;
	Input.Profile.RightSidewalk = 180;
	TestTrue(TEXT("too narrow, none"), BuildRoadSurface(Input).RightTactile.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHumpsTest, "DreamCity.Roads.Paint.AHumpLiesBeforeEachStopLine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHumpsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("none unless the class says"), BuildRoadSurface(Road()).Humps.IsEmpty());

	const auto Span = [](const FDreamCityRoadStrip& Strip)
	{
		FBox2D Box(ForceInit);
		for (const TArray<FVector>* Side : { &Strip.Left, &Strip.Right })
		{
			for (const FVector& Point : *Side)
			{
				Box += FVector2D(Point);
			}
		}
		return Box;
	};
	const auto Has = [&Span](const TArray<FDreamCityRoadStrip>& Strips, const FBox2D& Want)
	{
		return Strips.ContainsByPredicate([&](const FDreamCityRoadStrip& Strip) { return Span(Strip).Min.Equals(Want.Min, 1.0) && Span(Strip).Max.Equals(Want.Max, 1.0); });
	};

	// The paint from 15 m to 85 m, a stop line at each end: a hump 1 m before each, 40 cm deep, from kerb to kerb.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.bHumps = true;
	const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
	TestEqual(TEXT("one before each stop line"), Surface.Humps.Num(), 2);
	TestTrue(TEXT("the start's"), Has(Surface.Humps, FBox2D(FVector2D(PaintFrom + 100, -600), FVector2D(PaintFrom + 140, 600))));
	TestTrue(TEXT("the end's"), Has(Surface.Humps, FBox2D(FVector2D(PaintTo - 140, -600), FVector2D(PaintTo - 100, 600))));

	// Where traffic does not stop, none; a median parts each in two.
	Input.Start.bStop = false;
	TestEqual(TEXT("none where traffic does not stop"), BuildRoadSurface(Input).Humps.Num(), 1);
	Input.Profile.Median = 200;
	const FDreamCityRoadSurface Divided = BuildRoadSurface(Input);
	TestTrue(TEXT("either side of the median"), Divided.Humps.Num() == 2 && Has(Divided.Humps, FBox2D(FVector2D(PaintTo - 140, -600), FVector2D(PaintTo - 100, -100)))
		&& Has(Divided.Humps, FBox2D(FVector2D(PaintTo - 140, 100), FVector2D(PaintTo - 100, 600))));

	// Baked: an avenue along X and a lane of a class with humps coming into it from the north, stopping there.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Humps.dct"), TEXT(R"DCT(city Humps(Seed = 1)
{
    Boundary = rect(Size = (200m, 200m), Center = (0m, 0m));
    network {
        Main = line((-90m, 0m), (90m, 0m), Class = Avenue);
        Lane = line((0m, 0m), (0m, 90m), Class = Alley);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); }
        class Alley { Width = 6m; Sidewalk = 2m; Lanes = (1, 1); Humps = true; }
    }
    district Town { Fill = none; }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Humps.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Humps = 0;
	for (const FDreamCityRoadSurface& Road : Built.Layout.Streets.Roads)
	{
		Humps += Road.Humps.Num();
	}
	TestEqual(TEXT("the lane has one, where it comes into the avenue; the avenue none"), Humps, 1);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const auto Heights = [&Data](const EDreamCitySurfaceKind Kind)
	{
		FFloatInterval Range(MAX_flt, -MAX_flt);
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			for (int32 Index = 0; Surface.Kind == Kind && Index < Surface.Indices.Num(); ++Index)
			{
				Range.Include(Surface.Positions[Surface.Indices[Index]].Z);
			}
		}
		return Range;
	};
	const FFloatInterval Dark = Heights(EDreamCitySurfaceKind::Hump);
	const FFloatInterval Yellow = Heights(EDreamCitySurfaceKind::HumpYellow);
	TestTrue(TEXT("its dark blocks 4 cm high"), Dark.IsValid() && FMath::IsNearlyEqual(Dark.Max - Dark.Min, 4.0f, 0.1f));
	TestTrue(TEXT("and its yellow ones"), Yellow.IsValid() && FMath::IsNearlyEqual(Yellow.Max - Yellow.Min, 4.0f, 0.1f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPaintWordsTest, "DreamCity.Roads.Paint.TheDctSaysHowAClassIsPainted",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPaintWordsTest::RunTest(const FString& Parameters)
{
	const auto Compile = [](const FString& Class)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Painted.dct"), FString::Printf(TEXT(R"DCT(city Painted(Seed = 1)
{
    Boundary = rect(Size = (200m, 200m), Center = (0m, 0m));
    network {
        Main = line((-90m, 0m), (90m, 0m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (2, 2); %s }
    }
    district Town { Fill = none; }
}
)DCT"), *Class));
		return DreamCity::Project::CompileCity(TEXT("Cities/Painted.dct"), DreamCityTests::SmallSources(Files));
	};
	const FDreamCityCompiledCity Painted = Compile(TEXT("CentreLine = DoubleYellow; LaneLine = Dashed; EdgeLine = 75cm; BikeLane = 1.5m; Diamonds = true; JunctionPaving = true; Tactile = 1.6m; Humps = true;"));
	const FDreamCityRoadClass* Avenue = Painted.Definition.Classes.FindByPredicate([](const FDreamCityRoadClass& Each) { return Each.Name == TEXT("Avenue"); });
	TestTrue(TEXT("read"), !Painted.HasErrors() && Avenue && Avenue->Street.CentreLine == EDreamCityCentreLine::DoubleYellow && Avenue->Street.LaneLine == EDreamCityLaneLine::Dashed
		&& FMath::IsNearlyEqual(Avenue->Street.Shoulder, 75.0) && FMath::IsNearlyEqual(Avenue->Street.BikeLane, 150.0) && Avenue->Street.bDiamonds
		&& Avenue->Street.bJunctionPaving && FMath::IsNearlyEqual(Avenue->Street.Tactile, 160.0) && Avenue->Street.bHumps);
	// What a class says of itself alone, as its street class reads it; none where it does not compile.
	const auto StreetOf = [&Compile](const TCHAR* Class)
	{
		const FDreamCityCompiledCity City = Compile(Class);
		const FDreamCityRoadClass* Found = City.HasErrors() ? nullptr : City.Definition.Classes.FindByPredicate([](const FDreamCityRoadClass& Each) { return Each.Name == TEXT("Avenue"); });
		return Found ? TOptional<FDreamCityStreetClass>(Found->Street) : TOptional<FDreamCityStreetClass>();
	};
	TestTrue(TEXT("read an unbroken line along each kerb"), StreetOf(TEXT("NoParking = Solid;")).Get(FDreamCityStreetClass()).NoParking == EDreamCityNoParking::Solid);
	TestTrue(TEXT("read a broken one"), StreetOf(TEXT("NoParking = Dashed;")).Get(FDreamCityStreetClass()).NoParking == EDreamCityNoParking::Dashed);
	TestTrue(TEXT("read a box with a grid"), StreetOf(TEXT("KeepClear = Grid;")).Get(FDreamCityStreetClass()).KeepClear == EDreamCityKeepClear::Grid);
	TestTrue(TEXT("read a box with an X"), StreetOf(TEXT("KeepClear = Cross;")).Get(FDreamCityStreetClass()).KeepClear == EDreamCityKeepClear::Cross);
	TestTrue(TEXT("read the posts"), StreetOf(TEXT("CornerPosts = true;")).Get(FDreamCityStreetClass()).bCornerPosts);
	const auto Says = [](const FDreamCityCompiledCity& City, const TCHAR* What)
	{
		return City.Diagnostics.ContainsByPredicate([What](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error && Each.Message.Contains(What); });
	};
	TestTrue(TEXT("a centre line it does not know"), Says(Compile(TEXT("CentreLine = Purple;")), TEXT("CentreLine is White")));
	TestTrue(TEXT("a lane line it does not know"), Says(Compile(TEXT("LaneLine = Dotted;")), TEXT("LaneLine is Solid")));
	TestTrue(TEXT("a kerb line it does not know"), Says(Compile(TEXT("NoParking = Red;")), TEXT("NoParking is Solid")));
	TestTrue(TEXT("a box it does not know"), Says(Compile(TEXT("KeepClear = Box;")), TEXT("KeepClear is Grid")));
	TestTrue(TEXT("posts that are not true or false"), Says(Compile(TEXT("CornerPosts = 3;")), TEXT("CornerPosts is true")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
