// Copyright DreamMoon. All Rights Reserved.

// What a fill keeps clear of. No road it lays runs into a hole of its block or across an obstacle; where its roads reach an
// obstacle with a frontage, a street runs along it, and from one without, each is taken back to the last road it crosses;
// none ends on nothing; a gap between an obstacle and the block's roads too narrow for a road is kept clear with it; and
// away from them a fill lays what it laid before.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFillObstacleTests
{
	TArray<FVector2D> Box(const FVector2D& Min, const FVector2D& Max)
	{
		return { Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y) };
	}

	/** A block 300 m by 240 m. */
	FDreamCityFillFrame Block()
	{
		FDreamCityFillFrame Frame;
		Frame.District = FDreamCityId(EDreamCityIdKind::District, 0xD157);
		Frame.Face = FDreamCityId(EDreamCityIdKind::Face, 0xFACE);
		Frame.Polygon = Box(FVector2D(0, 0), FVector2D(30000, 24000));
		Frame.Anchor = FVector2D(0, 0);
		Frame.Axis = FVector2D(1, 0);
		Frame.Seed = 1337;
		return Frame;
	}

	FDreamCityFillObstacle Obstacle(const TArray<FVector2D>& Ring, const bool bFrontage)
	{
		FDreamCityFillObstacle Out;
		Out.Id = FDreamCityId(EDreamCityIdKind::Lot, 0x0B57 + Ring.Num() + (bFrontage ? 1 : 0));
		Out.Ring = Ring;
		Out.bFrontage = bFrontage;
		return Out;
	}

	FDreamCityFillRoad Road(const uint64 Id, const TArray<FVector2D>& Points)
	{
		FDreamCityFillRoad Out;
		Out.ParentEdge = FDreamCityId(EDreamCityIdKind::Edge, Id);
		Out.Class = TEXT("Local");
		Out.Points = Points;
		return Out;
	}

	double ToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D Along = B - A;
		const double Length2 = Along.SizeSquared();
		const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(Point, A + Along * T);
	}

	double ToRing(const TArray<FVector2D>& Ring, const FVector2D& Point, const bool bClosed = true)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + (bClosed ? 0 : 1) < Ring.Num(); ++Index)
		{
			Best = FMath::Min(Best, ToSegment(Point, Ring[Index], Ring[(Index + 1) % Ring.Num()]));
		}
		return Best;
	}

	bool In(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Points of the roads, every 50 cm, more than Margin inside the ring. */
	int32 Within(const FDreamCityFillResult& Result, const TArray<FVector2D>& Ring, const double Margin = 5.0)
	{
		int32 Count = 0;
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			const int32 Edges = Road.bClosed ? Road.Points.Num() : Road.Points.Num() - 1;
			for (int32 Index = 0; Index < Edges; ++Index)
			{
				const FVector2D& A = Road.Points[Index];
				const FVector2D& B = Road.Points[(Index + 1) % Road.Points.Num()];
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / 50.0));
				for (int32 Step = 0; Step <= Steps; ++Step)
				{
					const FVector2D Point = FMath::Lerp(A, B, double(Step) / Steps);
					Count += In(Ring, Point) && ToRing(Ring, Point) > Margin ? 1 : 0;
				}
			}
		}
		return Count;
	}

	/** Road ends at the block's holes or obstacles that lie on nothing: not on the block's outline or a hole's, nor on
	 *  another road. (An organic fill's dropped lanes leave dead ends of its own elsewhere.) */
	int32 Loose(const FDreamCityFillFrame& Frame, const FDreamCityFillResult& Result)
	{
		const auto AtWhatItHolds = [&Frame](const FVector2D& End)
		{
			bool bNear = false;
			for (const TArray<FVector2D>& Hole : Frame.Holes)
			{
				bNear |= ToRing(Hole, End) < 100.0;
			}
			for (const FDreamCityFillObstacle& Obstacle : Frame.Obstacles)
			{
				bNear |= ToRing(Obstacle.Ring, End) < 100.0 || In(Obstacle.Ring, End);
			}
			return bNear;
		};
		int32 Count = 0;
		for (int32 Road = 0; Road < Result.Roads.Num(); ++Road)
		{
			if (Result.Roads[Road].bClosed)
			{
				continue;
			}
			for (const FVector2D& End : { Result.Roads[Road].Points[0], Result.Roads[Road].Points.Last() })
			{
				if (!AtWhatItHolds(End))
				{
					continue;
				}
				bool bOn = ToRing(Frame.Polygon, End) < 1.0;
				for (const TArray<FVector2D>& Hole : Frame.Holes)
				{
					bOn |= ToRing(Hole, End) < 1.0;
				}
				for (int32 Other = 0; Other < Result.Roads.Num() && !bOn; ++Other)
				{
					bOn = Other != Road && ToRing(Result.Roads[Other].Points, End, Result.Roads[Other].bClosed) < 1.0;
				}
				Count += bOn ? 0 : 1;
			}
		}
		return Count;
	}

	FDreamCityFillResult Grid(const FDreamCityFillFrame& Frame)
	{
		FDreamCityGridSettings Settings;
		Settings.Cell = FVector2D(6000, 6000);
		Settings.Class = TEXT("Local");
		FDreamCityFillResult Result = FillGrid(Frame, Settings);
		DreamCity::JoinFillEnds(Frame, Result);
		DreamCity::MeetObstacles(Frame, Result);
		return Result;
	}
}

namespace DreamCityFillObstacleTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillObstacleTest, "DreamCity.Fills.Obstacles.AFillLaysNoRoadIntoAHoleOrAcrossAnObstacle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillObstacleTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Ground = Box(FVector2D(11000, 8000), FVector2D(19000, 14000));
	const TArray<FVector2D> Hole = Box(FVector2D(23000, 17000), FVector2D(27000, 21000));
	FDreamCityFillFrame Plain = Block();
	FDreamCityFillFrame Held = Block();
	Held.Holes.Add(Hole);
	Held.Obstacles.Add(Obstacle(Ground, true));

	struct FKind
	{
		const TCHAR* Name;
		TFunction<FDreamCityFillResult(const FDreamCityFillFrame&)> Fill;
	};
	const TArray<FKind> Kinds = {
		{ TEXT("grid"), [](const FDreamCityFillFrame& Frame) { FDreamCityGridSettings Settings; Settings.Cell = FVector2D(6000, 6000); return FillGrid(Frame, Settings); } },
		{ TEXT("organic"), [](const FDreamCityFillFrame& Frame) { FDreamCityOrganicSettings Settings; Settings.Spacing = 5000; return FillOrganic(Frame, Settings); } },
		{ TEXT("patchwork"), [](const FDreamCityFillFrame& Frame) { FDreamCityPatchworkSettings Settings; Settings.Spacing = 9000; return FillPatchwork(Frame, Settings); } },
		{ TEXT("tensor"), [](const FDreamCityFillFrame& Frame) { FDreamCityTensorSettings Settings; Settings.Spacing = 5000; return FillTensor(Frame, Settings); } },
		{ TEXT("fields"), [](const FDreamCityFillFrame& Frame) { FDreamCityFieldSettings Settings; Settings.SizeMin = 4000; Settings.SizeMax = 7000; return FillFields(Frame, Settings); } },
	};
	for (const FKind& Kind : Kinds)
	{
		FDreamCityFillResult Result = Kind.Fill(Held);
		DreamCity::JoinFillEnds(Held, Result);
		const FDreamCityFillResult Before = Result;
		DreamCity::MeetObstacles(Held, Result);
		TestTrue(FString::Printf(TEXT("%s: it lays roads"), Kind.Name), Result.Roads.Num() > 3);
		TestEqual(FString::Printf(TEXT("%s: none across the obstacle"), Kind.Name), Within(Result, Ground), 0);
		TestEqual(FString::Printf(TEXT("%s: none into the hole"), Kind.Name), Within(Result, Hole), 0);
		TestEqual(FString::Printf(TEXT("%s: none ends on nothing"), Kind.Name), Loose(Held, Result), 0);
		// Where its roads reach the obstacle, a street along it, all the way round.
		bool bReached = false;
		for (const FDreamCityFillRoad& Road : Before.Roads)
		{
			bReached |= ToRing(Ground, Road.Points[0]) < 1.0 || ToRing(Ground, Road.Points.Last()) < 1.0;
		}
		const FDreamCityFillRoad* Frontage = Result.Roads.FindByPredicate([&Held](const FDreamCityFillRoad& Road) { return Road.Along == Held.Obstacles[0].Id; });
		TestEqual(FString::Printf(TEXT("%s: a street along it where its roads reach it"), Kind.Name), Frontage != nullptr, bReached);
		if (Frontage)
		{
			TestTrue(FString::Printf(TEXT("%s: all round it"), Kind.Name), Frontage->bClosed && !Frontage->Points.ContainsByPredicate([&Ground](const FVector2D& Point) { return ToRing(Ground, Point) > 1.0; }));
		}
	}

	// Away from them, a grid lays what it laid before, to the bit.
	const FDreamCityFillResult Bare = Grid(Plain);
	const FDreamCityFillResult Kept = Grid(Held);
	int32 Far = 0;
	int32 Same = 0;
	for (const FDreamCityFillRoad& Road : Bare.Roads)
	{
		FBox2D Bounds(Road.Points);
		if (Bounds.ExpandBy(3000.0).Intersect(FBox2D(Ground)) || Bounds.ExpandBy(3000.0).Intersect(FBox2D(Hole)))
		{
			continue;
		}
		++Far;
		const FDreamCityFillRoad* Found = Kept.Roads.FindByPredicate([&Road](const FDreamCityFillRoad& Other) { return Other.ParentEdge == Road.ParentEdge; });
		Same += Found && Found->Points == Road.Points ? 1 : 0;
		if (!Found || Found->Points != Road.Points)
		{
			FString Was;
			FString Is;
			for (const FVector2D& Point : Road.Points)
			{
				Was += FString::Printf(TEXT(" (%.3f, %.3f)"), Point.X, Point.Y);
			}
			for (const FVector2D& Point : Found ? Found->Points : TArray<FVector2D>())
			{
				Is += FString::Printf(TEXT(" (%.3f, %.3f)"), Point.X, Point.Y);
			}
			AddInfo(FString::Printf(TEXT("%s was%s, is%s"), *Road.ParentEdge.ToString(), *Was, Found ? *Is : TEXT(" gone")));
		}
	}
	TestTrue(FString::Printf(TEXT("away from them, the same roads (%d of %d)"), Same, Far), Far > 0 && Same == Far);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillTakenBackTest, "DreamCity.Fills.Obstacles.RoadsReachingWhatNoneGoesToAreTakenBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillTakenBackTest::RunTest(const FString& Parameters)
{
	// A strip across the block where a ramp comes down too low to pass under, from its west edge two thirds of the way.
	const TArray<FVector2D> Strip = Box(FVector2D(-1000, 11000), FVector2D(20000, 13000));
	FDreamCityFillFrame Frame = Block();
	Frame.Obstacles.Add(Obstacle(Strip, false));
	const FDreamCityFillResult Result = Grid(Frame);
	TestEqual(TEXT("no road across the strip"), Within(Result, Strip), 0);
	TestEqual(TEXT("none ends on nothing"), Loose(Frame, Result), 0);
	TestFalse(TEXT("no street along it"), Result.Roads.ContainsByPredicate([](const FDreamCityFillRoad& Road) { return Road.Along.IsValid(); }));
	int32 AtIt = 0;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		AtIt += ToRing(Strip, Road.Points[0]) < 100.0 || ToRing(Strip, Road.Points.Last()) < 100.0 ? 1 : 0;
	}
	TestEqual(TEXT("none reaches it: each taken back to the street before it"), AtIt, 0);
	TestTrue(TEXT("past its end, the streets cross where it does not"), Result.Roads.ContainsByPredicate([](const FDreamCityFillRoad& Road)
	{
		const FBox2D Bounds(Road.Points);
		return Bounds.Min.X > 20000.0 && Bounds.Min.Y < 11000.0 && Bounds.Max.Y > 13000.0;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillEndsMeetTest, "DreamCity.Fills.Obstacles.EndsTooNearEachOtherOnTheBlocksRoadsMeetAtOnePlace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillEndsMeetTest::RunTest(const FString& Parameters)
{
	// A grid turned 45 degrees, two of whose streets cross 3 m beyond the block's north road: they end on it 6 m apart.
	FDreamCityFillFrame Frame = Block();
	Frame.Polygon = Box(FVector2D(-10000, -10000), FVector2D(10000, 3943));
	Frame.Anchor = FVector2D(0, 0);
	FDreamCityGridSettings Settings;
	Settings.Cell = FVector2D(6000, 6000);
	Settings.Turn = FMath::DegreesToRadians(45.0);
	const auto EndsOnTheRoad = [&Frame](const FDreamCityFillResult& Result)
	{
		TArray<FVector2D> Ends;
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			for (const FVector2D& End : { Road.Points[0], Road.Points.Last() })
			{
				if (FMath::Abs(End.Y - 3943.0) < 1.0)
				{
					Ends.Add(End);
				}
			}
		}
		return Ends;
	};
	const auto Crowded = [](const TArray<FVector2D>& Ends, const double Room)
	{
		int32 Count = 0;
		for (int32 First = 0; First < Ends.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Ends.Num(); ++Second)
			{
				const double Apart = FVector2D::Distance(Ends[First], Ends[Second]);
				Count += Apart > 1.0 && Apart < Room ? 1 : 0;
			}
		}
		return Count;
	};
	FDreamCityFillResult Without = FillGrid(Frame, Settings);
	DreamCity::JoinFillEnds(Frame, Without);
	TestTrue(TEXT("without room asked, two ends lie 6 m apart"), Crowded(EndsOnTheRoad(Without), 1200.0) > 0);
	Frame.Room = 1200.0;
	FDreamCityFillResult With = FillGrid(Frame, Settings);
	DreamCity::JoinFillEnds(Frame, With);
	TestEqual(TEXT("with 12 m asked, no two ends nearer than that but at one place"), Crowded(EndsOnTheRoad(With), 1200.0), 0);
	TestTrue(TEXT("where the two meet"), EndsOnTheRoad(With).ContainsByPredicate([](const FVector2D& End) { return FMath::Abs(End.X - 4243.0) < 10.0; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillEndsStayJoinedTest, "DreamCity.Fills.Obstacles.EndsJoinedOnceStayAsTheyWereJoined",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillEndsStayJoinedTest::RunTest(const FString& Parameters)
{
	// Three of a fill's roads reaching the block's north road: West and Middle 6 m apart, which meet halfway, and East 12 m on,
	// too near where they meet for two junctions but met by neither; and a street along something the block holds, kept with
	// them, reaching the north road 15 m past East.
	FDreamCityFillFrame Frame = Block();
	Frame.Room = 2000.0;
	const auto Road = [](const TCHAR* Name, const TArray<FVector2D>& Points)
	{
		FDreamCityFillRoad Out;
		Out.ParentEdge = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(Name).Build();
		Out.Points = Points;
		return Out;
	};
	FDreamCityFillResult Result;
	Result.Roads = {
		Road(TEXT("West"), { FVector2D(5000, 12000), FVector2D(9000, 24000) }),
		Road(TEXT("Middle"), { FVector2D(13000, 12000), FVector2D(9600, 24000) }),
		Road(TEXT("East"), { FVector2D(17000, 14000), FVector2D(10800, 24000) }),
	};
	const FDreamCityFillResult Laid = Result;

	DreamCity::JoinFillEnds(Frame, Result);
	TestTrue(TEXT("West and Middle meet at one place"), Result.Roads[0].Points.Last() == Result.Roads[1].Points.Last()
		&& FMath::Abs(Result.Roads[0].Points.Last().X - 9300.0) < 1.0);
	TestTrue(TEXT("East stays where it reached the road"), Result.Roads[2].Points == Laid.Roads[2].Points);

	// Joined again, as a block that keeps its roads joins them: nothing moves, to the bit.
	FDreamCityFillResult Again = Result;
	DreamCity::JoinFillEnds(Frame, Again);
	bool bSame = true;
	for (int32 Index = 0; Index < Result.Roads.Num(); ++Index)
	{
		bSame &= Again.Roads[Index].Points == Result.Roads[Index].Points;
	}
	TestTrue(TEXT("joined again, the ends stay as they were joined"), bSame);

	// With the street along what the block holds, which MeetObstacles laid after them, kept with them.
	FDreamCityFillResult Kept = Laid;
	Kept.Roads.Add(Road(TEXT("Along"), { FVector2D(20000, 23000), FVector2D(12300, 24000) }));
	Kept.Roads.Last().Along = FDreamCityId(EDreamCityIdKind::Lot, 0x0B57);
	DreamCity::JoinFillEnds(Frame, Kept);
	bool bAsWithout = true;
	for (int32 Index = 0; Index < Result.Roads.Num(); ++Index)
	{
		bAsWithout &= Kept.Roads[Index].Points == Result.Roads[Index].Points;
	}
	TestTrue(TEXT("the fill's roads join as they did without it"), bAsWithout);
	TestTrue(TEXT("and it is neither joined nor joined to"), Kept.Roads[3].Points == TArray<FVector2D>({ FVector2D(20000, 23000), FVector2D(12300, 24000) }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillDrawnEndsTest, "DreamCity.Fills.Obstacles.ARoadDrawnNewByHandEndsWhereTheHandPutIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillDrawnEndsTest::RunTest(const FString& Parameters)
{
	// Two roads stopping 40 cm short of the block's north road: one a fill laid, joined onto it; one drawn by hand, left
	// where the hand put it. And two ends on the north road 6 m apart, one drawn by hand: neither is moved to meet the other.
	FDreamCityFillFrame Frame = Block();
	Frame.Room = 2000.0;
	const auto Road = [](const TCHAR* Name, const TArray<FVector2D>& Points, const bool bDrawn)
	{
		FDreamCityFillRoad Out;
		Out.ParentEdge = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(Name).Build();
		Out.Points = Points;
		Out.bDrawn = bDrawn;
		Out.bDrawnNew = bDrawn;
		return Out;
	};
	FDreamCityFillResult Result;
	Result.Roads = {
		Road(TEXT("Laid"), { FVector2D(5000, 12000), FVector2D(5000, 23960) }, false),
		Road(TEXT("Drawn"), { FVector2D(20000, 12000), FVector2D(20000, 23960) }, true),
		Road(TEXT("Near"), { FVector2D(13000, 12000), FVector2D(9000, 24000) }, false),
		Road(TEXT("Hand"), { FVector2D(13000, 6000), FVector2D(9600, 24000) }, true),
	};
	const FDreamCityFillResult Laid = Result;
	DreamCity::JoinFillEnds(Frame, Result);
	TestTrue(TEXT("the end a fill laid is joined onto the road"), Result.Roads[0].Points.Last().Equals(FVector2D(5000, 24000), 1.0));
	TestTrue(TEXT("the end drawn by hand stays where it was put"), Result.Roads[1].Points == Laid.Roads[1].Points);
	TestTrue(TEXT("the end a fill laid on the road stays, met by no other"), Result.Roads[2].Points == Laid.Roads[2].Points);
	TestTrue(TEXT("the end drawn by hand on the road stays"), Result.Roads[3].Points == Laid.Roads[3].Points);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillNarrowGapTest, "DreamCity.Fills.Obstacles.AGapTooNarrowForARoadIsKeptClearWithTheObstacle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillNarrowGapTest::RunTest(const FString& Parameters)
{
	// A ground 10 m from the block's south road, where a road and its sidewalks need 19 m.
	const TArray<FVector2D> Ground = Box(FVector2D(11000, 1000), FVector2D(19000, 7000));
	FDreamCityFillFrame Frame = Block();
	Frame.Obstacles.Add(Obstacle(Ground, true));
	Frame.Room = 1900.0;
	const FDreamCityFillResult Result = Grid(Frame);
	TestEqual(TEXT("none ends on nothing"), Loose(Frame, Result), 0);
	const FDreamCityFillRoad* Frontage = Result.Roads.FindByPredicate([](const FDreamCityFillRoad& Road) { return Road.Along.IsValid(); });
	if (!TestNotNull(TEXT("a street along the ground"), Frontage))
	{
		return true;
	}
	TestFalse(TEXT("not all round it"), Frontage->bClosed);
	TestTrue(TEXT("from the block's road round the ground and back to it"), Frontage->Points[0].Y < 1.0 && Frontage->Points.Last().Y < 1.0);
	TestEqual(TEXT("and nothing in the gap"), Within(Result, Box(FVector2D(11000, 0), FVector2D(19000, 1000)), 1.0), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillFootWayTest, "DreamCity.Fills.Obstacles.NoStreetAFillLaysEndsOnAWayForPeopleOnFoot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillFootWayTest::RunTest(const FString& Parameters)
{
	// A flight of steps across a town its grid fills: no car goes on it, so no street of the grid ends on it or crosses it.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Stepped(Seed = 5)
{
    Boundary = rect(Size = (300m, 300m));

    network {
        Main   = line((-160m, -100m), (160m, -100m), Class = Street);
        Stairs = line((-160m, 30m), (160m, 30m), Class = Steps);
        class Street { Width = 8m; Sidewalk = 2m; }
        class Steps  { Width = 4m; Sidewalk = 0m; Foot = true; }
    }

    district Town {
        Fill = grid(Cell = (50m, 40m), Class = Street);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 25m);
    }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TestFalse(TEXT("it builds"), City.HasErrors());
	const FDreamCityId Stairs = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Stairs"))));
	int32 Laid = 0;
	int32 OnTheSteps = 0;
	for (const FDreamCityNode& Node : City.Network.Nodes)
	{
		const bool bSteps = Node.Parents.Contains(Stairs);
		for (const FDreamCityNodeLink& Link : Node.Links)
		{
			const FDreamCitySubEdge& SubEdge = City.Network.SubEdges[Link.SubEdge];
			const bool bLaid = !City.Network.ParentEdges[SubEdge.ParentIndex].Source.IsValid();
			Laid += bLaid ? 1 : 0;
			OnTheSteps += bLaid && bSteps ? 1 : 0;
		}
	}
	TestTrue(TEXT("the grid lays streets"), Laid > 10);
	TestEqual(TEXT("none of them meets the steps"), OnTheSteps, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillEdgeGroundTest, "DreamCity.Fills.Obstacles.AGridKeepsOffAGroundCuttingIntoItsBlocksEdgeAsOffOneInIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillEdgeGroundTest::RunTest(const FString& Parameters)
{
	// A ground 10 m east of a street of a grid 60 m square, once 10 m in from the block's east edge and once cutting into it:
	// either way the grid lays none of that street beside it, nearer than half its spacing -- the street along the ground is
	// the street nearest it -- though a ground cutting into the edge leaves the block one ring, as if it held nothing.
	FDreamCityGridSettings Settings;
	Settings.Cell = FVector2D(6000, 6000);
	Settings.Class = TEXT("Local");
	const auto BesideIt = [&Settings](const TArray<FVector2D>& Ground)
	{
		FDreamCityFillFrame Frame = Block();
		Frame.Obstacles.Add(Obstacle(Ground, true));
		int32 Count = 0;
		for (const FDreamCityFillRoad& Road : FillGrid(Frame, Settings).Roads)
		{
			for (int32 Index = 0; Index + 1 < Road.Points.Num(); ++Index)
			{
				const FVector2D& A = Road.Points[Index];
				const FVector2D& B = Road.Points[Index + 1];
				const bool bAlong = FMath::Abs(A.X - B.X) < 1.0 && A.X > Ground[0].X - 3000.0 && A.X < Ground[0].X;
				Count += bAlong && FMath::Max(A.Y, B.Y) > Ground[0].Y && FMath::Min(A.Y, B.Y) < Ground[2].Y ? 1 : 0;
			}
		}
		return Count;
	};
	TestEqual(TEXT("a ground in the block: none of the street beside it"), BesideIt(Box(FVector2D(25000, 8000), FVector2D(29000, 14000))), 0);
	TestEqual(TEXT("a ground cutting into the block's edge: none either"), BesideIt(Box(FVector2D(25000, 8000), FVector2D(32000, 14000))), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillBesideTest, "DreamCity.Fills.Obstacles.ARoadRunningBesideTheStreetRoundAGroundIsTakenOutThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillBesideTest::RunTest(const FString& Parameters)
{
	// A ground 60 m square in the block with a frontage, which a road crosses to; a second the fill's roads do not reach.
	// The fill's roads reach 6 m from their middles, so they keep 12 m off the street to be laid round the first.
	const TArray<FVector2D> Ground = Box(FVector2D(10000, 8000), FVector2D(16000, 14000));
	const TArray<FVector2D> Unreached = Box(FVector2D(2000, 18000), FVector2D(6000, 22000));
	FDreamCityFillFrame Frame = Block();
	Frame.Obstacles.Add(Obstacle(Ground, true));
	Frame.Obstacles.Add(Obstacle(Unreached, true));
	Frame.Reach = 600.0;
	const FDreamCityFillRoad Across = Road(1, { FVector2D(13000, 0), FVector2D(13000, 8000) });
	const FDreamCityFillRoad Beside = Road(2, { FVector2D(9500, 0), FVector2D(9500, 24000) });
	const FDreamCityFillRoad Wholly = Road(3, { FVector2D(16500, 10000), FVector2D(16500, 12000) });
	const FDreamCityFillRoad Away = Road(4, { FVector2D(25000, 0), FVector2D(25000, 24000) });
	const FDreamCityFillRoad ByTheOther = Road(5, { FVector2D(6500, 15000), FVector2D(6500, 24000) });
	const TArray<FDreamCityFillRoad> Given = { Across, Beside, Wholly, Away, ByTheOther };
	const auto Find = [](const FDreamCityFillResult& Result, const FDreamCityFillRoad& Of)
	{
		return Result.Roads.FindByPredicate([&Of](const FDreamCityFillRoad& Each) { return Each.ParentEdge == Of.ParentEdge; });
	};
	FDreamCityFillResult Result;
	Result.Roads = Given;
	DreamCity::MeetObstacles(Frame, Result);

	// One that crosses to it, one far from it and one beside a ground no road reaches: as they were, to the bit.
	for (const FDreamCityFillRoad* Kept : { &Across, &Away, &ByTheOther })
	{
		const FDreamCityFillRoad* Same = Find(Result, *Kept);
		TestTrue(FString::Printf(TEXT("road %s as it was"), *Kept->ParentEdge.ToString()), Same && Same->Points == Kept->Points);
	}
	// One wholly beside it goes.
	TestNull(TEXT("the road wholly beside it is gone"), Find(Result, Wholly));
	// One running beside it 5 m off: taken out there, the part before it carried on to its nearest corner, and the part after
	// it from the other, as a road of its own.
	const FDreamCityFillRoad* Before = Find(Result, Beside);
	const FDreamCityFillRoad* After = Result.Roads.FindByPredicate([&Beside](const FDreamCityFillRoad& Each)
	{
		return !Each.Along.IsValid() && Each.ParentEdge != Beside.ParentEdge && Each.Points.Num() >= 2 && Each.Points.Last().Equals(Beside.Points.Last());
	});
	TestTrue(TEXT("the part before keeps its identity, and runs from where it ran to the ground's corner"), Before && Before->Points[0] == Beside.Points[0]
		&& Before->Points.Last().Equals(FVector2D(10000, 8000), 1.0));
	TestTrue(TEXT("the part after is a road of its own, from the other corner to where it ran"), After && After->Points[0].Equals(FVector2D(10000, 14000), 1.0));
	// None of what is left runs that near the street round it but on a stretch that runs to it.
	bool bClear = true;
	for (const FDreamCityFillRoad& Each : Result.Roads)
	{
		for (int32 Index = 0; !Each.Along.IsValid() && Index + 1 < Each.Points.Num(); ++Index)
		{
			const FVector2D& A = Each.Points[Index];
			const FVector2D& B = Each.Points[Index + 1];
			if (ToRing(Ground, A) < 1.0 || ToRing(Ground, B) < 1.0)
			{
				continue;
			}
			for (int32 Step = 0; Step <= 100; ++Step)
			{
				bClear &= ToRing(Ground, FMath::Lerp(A, B, Step / 100.0)) >= 1199.0;
			}
		}
	}
	TestTrue(TEXT("nothing else runs within 12 m of the street round it"), bClear);
	TestTrue(TEXT("a street is laid round it"), Result.Roads.ContainsByPredicate([&Frame](const FDreamCityFillRoad& Each) { return Each.Along == Frame.Obstacles[0].Id; }));

	// A fill that does not say how far its roads reach keeps them as it laid them.
	FDreamCityFillFrame Unsaid = Frame;
	Unsaid.Reach = 0.0;
	FDreamCityFillResult AsLaid;
	AsLaid.Roads = Given;
	DreamCity::MeetObstacles(Unsaid, AsLaid);
	bool bAsGiven = true;
	for (const FDreamCityFillRoad& Each : Given)
	{
		const FDreamCityFillRoad* Same = Find(AsLaid, Each);
		bAsGiven &= Same && Same->Points == Each.Points;
	}
	TestTrue(TEXT("told nothing of their reach, every road as given"), bAsGiven);
	return true;
}
}

#endif
