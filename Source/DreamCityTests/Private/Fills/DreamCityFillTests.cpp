// Copyright DreamMoon. All Rights Reserved.

// Fills: a grid's streets where its spacing puts them and nowhere along the block's own roads, identities that
// survive dragging the block and jittering the streets, merges and turns, a street the outline cuts in two; a
// patchwork that tiles its block, borders that run between the nearest two sites, identities that survive a
// corner moving; organic lanes meeting three at a time; a frame's axis toward the next junction of a road a hand bent; and
// drawings of them all, an island town and an old one.

#include "DreamCityBlocks.h"
#include "DreamCityFills.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityRandom.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Hash/xxhash.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFillTests
{
	FDreamCityFillFrame Frame(const TArray<FVector2D>& Polygon)
	{
		FDreamCityFillFrame Frame;
		Frame.District = FDreamCityId(EDreamCityIdKind::District, 0xD157);
		Frame.Face = FDreamCityId(EDreamCityIdKind::Face, 0xFACE);
		Frame.Polygon = Polygon;
		Frame.Anchor = Polygon[0];
		Frame.Axis = FVector2D(1, 0);
		Frame.Seed = 1337;
		return Frame;
	}

	TArray<FDreamCityId> Ids(const FDreamCityFillResult& Result)
	{
		TArray<FDreamCityId> Out;
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			Out.Add(Road.ParentEdge);
		}
		Out.Sort();
		return Out;
	}

	double RoadLength(const FDreamCityFillResult& Result)
	{
		double Sum = 0;
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
			{
				Sum += FVector2D::Distance(Road.Points[Index - 1], Road.Points[Index]);
			}
		}
		return Sum;
	}

	double FillArea(const TArray<FVector2D>& Polygon)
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

	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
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

	const TArray<FVector2D> Oblong = { FVector2D(0, 0), FVector2D(10000, 0), FVector2D(10000, 6000), FVector2D(0, 6000) };

	/** A muted colour of its own for each patch. */
	FString PatchColour(const uint64 Seed)
	{
		static const TCHAR* Colours[] = { TEXT("#c9b79c"), TEXT("#a9b8a0"), TEXT("#b7a7b5"), TEXT("#9fb3bf"), TEXT("#c4a99a"), TEXT("#b9b98f"), TEXT("#a3a7b8") };
		return Colours[Seed % UE_ARRAY_COUNT(Colours)];
	}
}

namespace DreamCityFillTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridPlacesTest, "DreamCity.Fills.AGridLaysItsStreetsAtItsSpacingAndNotAlongTheBlocksRoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridPlacesTest::RunTest(const FString& Parameters)
{
	// 100 m by 60 m, streets every 25 m one way and 20 m the other: two streets along, three across. The streets
	// that would lie on the block's own roads are left out.
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(2500, 2000);
	const FDreamCityFillResult Result = FillGrid(Frame(Oblong), Grid);
	if (!TestEqual(TEXT("five streets"), Result.Roads.Num(), 5))
	{
		return false;
	}
	int32 Along = 0;
	int32 Across = 0;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		const FVector2D Start = Road.Points[0];
		const FVector2D End = Road.Points.Last();
		if (FMath::IsNearlyEqual(Start.Y, End.Y))
		{
			++Along;
			TestTrue(TEXT("a street along runs wall to wall"), FMath::IsNearlyEqual(FMath::Min(Start.X, End.X), 0.0) && FMath::IsNearlyEqual(FMath::Max(Start.X, End.X), 10000.0));
			TestTrue(TEXT("at 20 or 40 m"), FMath::IsNearlyEqual(Start.Y, 2000.0) || FMath::IsNearlyEqual(Start.Y, 4000.0));
			TestEqual(TEXT("with a vertex where each street across meets it"), Road.Points.Num(), 5);
		}
		else
		{
			++Across;
			TestTrue(TEXT("at 25, 50 or 75 m"), FMath::IsNearlyEqual(FMath::Fmod(Start.X, 2500.0), 0.0) && Start.X > 0 && Start.X < 10000);
		}
	}
	TestTrue(TEXT("two along, three across"), Along == 2 && Across == 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridIdentityTest, "DreamCity.Fills.AGridsIdentitiesSurviveDraggingTheBlockAndJitter",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridIdentityTest::RunTest(const FString& Parameters)
{
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(2500, 2000);
	const TArray<FDreamCityId> Before = Ids(FillGrid(Frame(Oblong), Grid));

	const FDreamCityFillResult Dragged = FillGrid(Frame({ FVector2D(0, 0), FVector2D(10400, 300), FVector2D(10200, 6300), FVector2D(-200, 5800) }), Grid);
	TestEqual(TEXT("the corners dragged: the same streets"), Ids(Dragged), Before);

	Grid.Jitter = 0.5;
	const FDreamCityFillResult Jittered = FillGrid(Frame(Oblong), Grid);
	TestEqual(TEXT("jittered: the same streets"), Ids(Jittered), Before);
	bool bMoved = false;
	for (const FDreamCityFillRoad& Road : Jittered.Roads)
	{
		bMoved |= !FMath::IsNearlyEqual(FMath::Fmod(Road.Points[0].Y, 2000.0), 0.0) && Road.Points[0].Y != 0;
	}
	TestTrue(TEXT("but not where they were"), bMoved);

	const FDreamCityFillResult Again = FillGrid(Frame(Oblong), Grid);
	bool bSame = Again.Roads.Num() == Jittered.Roads.Num();
	for (int32 Index = 0; bSame && Index < Again.Roads.Num(); ++Index)
	{
		bSame = Again.Roads[Index].ParentEdge == Jittered.Roads[Index].ParentEdge && Again.Roads[Index].Points == Jittered.Roads[Index].Points;
	}
	TestTrue(TEXT("and to the bit the same every time"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridShapesTest, "DreamCity.Fills.AGridMergesTurnsAndIsCutByTheOutline",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridShapesTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(8000, 0), FVector2D(8000, 8000), FVector2D(0, 8000) };
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(1600, 1600);
	const double Whole = RoadLength(FillGrid(Frame(Square), Grid));

	Grid.Merge = 0.4;
	const double Merged = RoadLength(FillGrid(Frame(Square), Grid));
	TestTrue(FString::Printf(TEXT("merging leaves some street out (%.0f of %.0f)"), Merged, Whole), Merged < Whole * 0.9 && Merged > Whole * 0.3);
	Grid.Merge = 1.0;
	TestEqual(TEXT("merging everything leaves no street"), FillGrid(Frame(Square), Grid).Roads.Num(), 0);

	Grid.Merge = 0;
	Grid.Turn = FMath::DegreesToRadians(30.0);
	const FDreamCityFillResult Turned = FillGrid(Frame(Square), Grid);
	bool bTurned = !Turned.Roads.IsEmpty();
	const FVector2D Along(FMath::Cos(FMath::DegreesToRadians(30.0)), FMath::Sin(FMath::DegreesToRadians(30.0)));
	for (const FDreamCityFillRoad& Road : Turned.Roads)
	{
		const FVector2D Direction = (Road.Points.Last() - Road.Points[0]).GetSafeNormal();
		bTurned &= FMath::IsNearlyEqual(FMath::Abs(FVector2D::DotProduct(Direction, Along)), 1.0, 1e-9) || FMath::IsNearlyEqual(FVector2D::DotProduct(Direction, Along), 0.0, 1e-9);
	}
	TestTrue(TEXT("turned 30 degrees, every street runs at 30 or 120"), bTurned);

	// A U-shaped block: the street 60 m up crosses both arms, and each piece is a road of its own.
	const TArray<FVector2D> Horseshoe = { FVector2D(0, 0), FVector2D(10000, 0), FVector2D(10000, 10000), FVector2D(7000, 10000),
		FVector2D(7000, 4000), FVector2D(3000, 4000), FVector2D(3000, 10000), FVector2D(0, 10000) };
	Grid.Turn = 0;
	Grid.Cell = FVector2D(2000, 2000);
	TArray<FDreamCityId> Pieces;
	for (const FDreamCityFillRoad& Road : FillGrid(Frame(Horseshoe), Grid).Roads)
	{
		if (FMath::IsNearlyEqual(Road.Points[0].Y, 6000.0) && FMath::IsNearlyEqual(Road.Points.Last().Y, 6000.0))
		{
			Pieces.AddUnique(Road.ParentEdge);
		}
	}
	TestEqual(TEXT("the street through both arms is two roads"), Pieces.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridAlleyTest, "DreamCity.Fills.AGridsBackAlleysRunDownTheMiddleOfItsCells",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridAlleyTest::RunTest(const FString& Parameters)
{
	// 100 m by 60 m in cells 25 m along and 20 m across: the cells are long along X, so their alleys run along X, 10, 30
	// and 50 m up, between the streets 20 and 40 m up and the block's own roads, broken at the three streets across.
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(2500, 2000);
	const FDreamCityFillResult Plain = FillGrid(Frame(Oblong), Grid);
	TestEqual(TEXT("no alley without the chance of one"), Plain.Alleys.Num(), 0);

	Grid.Alley = 1.0;
	const FDreamCityFillResult Every = FillGrid(Frame(Oblong), Grid);
	TestEqual(TEXT("the streets are the same with alleys"), Ids(Every), Ids(Plain));
	if (!TestEqual(TEXT("an alley in every cell: three rows of four"), Every.Alleys.Num(), 12))
	{
		return false;
	}
	bool bPlaced = true;
	for (const FDreamCityFillAlley& Alley : Every.Alleys)
	{
		const FVector2D& A = Alley.Points[0];
		const FVector2D& B = Alley.Points.Last();
		bPlaced &= FMath::IsNearlyEqual(A.Y, B.Y) && (FMath::IsNearlyEqual(A.Y, 1000.0) || FMath::IsNearlyEqual(A.Y, 3000.0) || FMath::IsNearlyEqual(A.Y, 5000.0));
		bPlaced &= FMath::IsNearlyEqual(FMath::Abs(B.X - A.X), 2500.0) && Alley.Width == 260.0;
	}
	TestTrue(TEXT("each down the middle of its cell, a cell long, 2.6 m wide"), bPlaced);

	// Drawn stretch by stretch: about half at even odds, the same half every time, and following jittered streets.
	Grid.Alley = 0.5;
	const FDreamCityFillResult Half = FillGrid(Frame(Oblong), Grid);
	TestTrue(FString::Printf(TEXT("about half the cells (%d)"), Half.Alleys.Num()), Half.Alleys.Num() >= 2 && Half.Alleys.Num() <= 10);
	const FDreamCityFillResult Again = FillGrid(Frame(Oblong), Grid);
	bool bSame = Again.Alleys.Num() == Half.Alleys.Num();
	for (int32 Index = 0; bSame && Index < Half.Alleys.Num(); ++Index)
	{
		bSame = Again.Alleys[Index].Points == Half.Alleys[Index].Points;
	}
	TestTrue(TEXT("the same alleys every time"), bSame);

	Grid.Alley = 1.0;
	Grid.Jitter = 0.5;
	const FDreamCityFillResult Jittered = FillGrid(Frame(Oblong), Grid);
	bool bMidway = true;
	for (const FDreamCityFillAlley& Alley : Jittered.Alleys)
	{
		// Midway between the streets along either side of it, or between a street and the block's edge.
		const double Y = Alley.Points[0].Y;
		double Below = 0;
		double Above = 6000;
		for (const FDreamCityFillRoad& Road : Jittered.Roads)
		{
			const double RoadY = Road.Points[0].Y;
			if (FMath::IsNearlyEqual(RoadY, Road.Points.Last().Y))
			{
				Below = RoadY < Y ? FMath::Max(Below, RoadY) : Below;
				Above = RoadY > Y ? FMath::Min(Above, RoadY) : Above;
			}
		}
		bMidway &= FMath::Abs(Y - (Below + Above) * 0.5) < 600.0;
	}
	TestTrue(TEXT("jittered, each still runs between the streets either side"), bMidway && Jittered.Alleys.Num() == 12);
	return true;
}
}

namespace DreamCityFillTests
{
	using namespace DreamCityTests;

	/** How far a point is from the nearest segment of the polylines, or of the closed outline. */
	double FromLines(const FVector2D& Point, const TArray<FVector2D>& Outline, const TArray<FDreamCityFillRoad>& Roads, const FDreamCityFillRoad* Except)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			Best = FMath::Min(Best, FMath::PointDistToSegment(FVector(Point, 0), FVector(Outline[Index], 0), FVector(Outline[(Index + 1) % Outline.Num()], 0)));
		}
		for (const FDreamCityFillRoad& Road : Roads)
		{
			for (int32 Index = 0; &Road != Except && Index + 1 < Road.Points.Num(); ++Index)
			{
				Best = FMath::Min(Best, FMath::PointDistToSegment(FVector(Point, 0), FVector(Road.Points[Index], 0), FVector(Road.Points[Index + 1], 0)));
			}
		}
		return Best;
	}
}

namespace DreamCityFillTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFieldsTest, "DreamCity.Fills.FieldsCutTheBlockUntilEveryFieldIsItsSize",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFieldsTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Farm = { FVector2D(0, 0), FVector2D(32000, 0), FVector2D(36000, 18000), FVector2D(8000, 24000), FVector2D(-2000, 12000) };
	FDreamCityFieldSettings Fields;
	Fields.SizeMin = 6000;
	Fields.SizeMax = 14000;
	FDreamCityFillFrame Plot = Frame(Farm);
	Plot.bRecordRecipes = true;
	const FDreamCityFillResult Result = FillFields(Plot, Fields);
	TestTrue(FString::Printf(TEXT("tracks between the fields (%d)"), Result.Roads.Num()), Result.Roads.Num() >= 8);
	bool bNamed = true;
	bool bEnds = true;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		bNamed &= Road.Recipe.Contains(TEXT("fields")) && Road.Points.Num() == 2;
		// Every track runs from the outline or a track cut before it to another.
		for (const FVector2D& End : { Road.Points[0], Road.Points.Last() })
		{
			bEnds &= FromLines(End, Farm, Result.Roads, &Road) < 1.0;
		}
	}
	TestTrue(TEXT("each a straight track named by its cuts"), bNamed);
	TestTrue(TEXT("each ending on the outline or on another track"), bEnds);

	// Drawn from the pieces' own identities: the same tracks whatever the seed, and every time.
	FDreamCityFillFrame Reseeded = Plot;
	Reseeded.Seed = 99991;
	const FDreamCityFillResult Again = FillFields(Reseeded, Fields);
	bool bSame = Again.Roads.Num() == Result.Roads.Num();
	for (int32 Index = 0; bSame && Index < Again.Roads.Num(); ++Index)
	{
		bSame = Again.Roads[Index].ParentEdge == Result.Roads[Index].ParentEdge && Again.Roads[Index].Points == Result.Roads[Index].Points;
	}
	TestTrue(TEXT("the same tracks whatever the city's seed"), bSame);

	// A corner dragged half a metre: the same tracks, moved.
	TArray<FVector2D> Dragged = Farm;
	Dragged[2] += FVector2D(50, -30);
	TestEqual(TEXT("the corner dragged: the same tracks"), Ids(FillFields(Frame(Dragged), Fields)), Ids(Result));

	// Larger fields, fewer tracks; no track where the block is already its size.
	Fields.SizeMin = 20000;
	Fields.SizeMax = 30000;
	TestTrue(TEXT("larger fields, fewer tracks"), FillFields(Plot, Fields).Roads.Num() < Result.Roads.Num());
	Fields.SizeMin = 40000;
	Fields.SizeMax = 50000;
	TestEqual(TEXT("a block already its size is one field"), FillFields(Plot, Fields).Roads.Num(), 0);

	FSvgLayer Outline;
	Outline.Fill = TEXT("#c9c39a");
	Outline.Stroke = TEXT("#7f8f72");
	Outline.Polygons.Add(Farm);
	FSvgLayer Tracks;
	Tracks.Stroke = TEXT("#6b5a44");
	Tracks.StrokeWidth = 2.0;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		Tracks.Lines.Add(Road.Points);
	}
	WriteSvg(DrawingPath(TEXT("Fill_Fields")), { Outline, Tracks });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPatchworkTest, "DreamCity.Fills.APatchworkTilesItsBlockWithBordersBetweenNearestSites",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPatchworkTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(60000, 0), FVector2D(60000, 60000), FVector2D(0, 60000) };
	FDreamCityPatchworkSettings Settings;
	Settings.Spacing = 21000;
	Settings.Jitter = 0.5;
	const FDreamCityFillResult Result = FillPatchwork(Frame(Square), Settings);

	double Area = 0;
	bool bWound = true;
	for (const FDreamCityPatch& Patch : Result.Patches)
	{
		Area += FillArea(Patch.Polygon);
		bWound &= FillArea(Patch.Polygon) > 0;
	}
	TestTrue(FString::Printf(TEXT("%d patches"), Result.Patches.Num()), Result.Patches.Num() >= 9 && Result.Patches.Num() <= 25);
	TestTrue(TEXT("each wound counter-clockwise"), bWound);
	TestTrue(FString::Printf(TEXT("together exactly the block (%.6g)"), Area), FMath::IsNearlyEqual(Area, 60000.0 * 60000.0, 1.0));

	// Every border runs where its two nearest sites are equally near, and no site is nearer.
	bool bBetween = !Result.Roads.IsEmpty();
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		const FVector2D Middle = (Road.Points[0] + Road.Points.Last()) * 0.5;
		TArray<double> Distances;
		for (const FDreamCityPatch& Patch : Result.Patches)
		{
			Distances.Add(FVector2D::Distance(Middle, Patch.Site));
		}
		Distances.Sort();
		bBetween &= FMath::IsNearlyEqual(Distances[0], Distances[1], 1e-6 * Settings.Spacing);
	}
	TestTrue(TEXT("borders lie between the two nearest sites"), bBetween);

	// The patch a point is in is the patch whose site is nearest.
	FDreamCityRandom Random(7);
	bool bNearest = true;
	for (int32 Sample = 0; Sample < 200; ++Sample)
	{
		const FVector2D Point(Random.Range(0, 60000), Random.Range(0, 60000));
		const FDreamCityPatch* Nearest = nullptr;
		for (const FDreamCityPatch& Patch : Result.Patches)
		{
			if (!Nearest || FVector2D::DistSquared(Point, Patch.Site) < FVector2D::DistSquared(Point, Nearest->Site))
			{
				Nearest = &Patch;
			}
		}
		bNearest &= Nearest && Inside(Nearest->Polygon, Point);
	}
	TestTrue(TEXT("a point lies in the patch of its nearest site"), bNearest);

	// Moving the far corner keeps every patch away from it, where it was.
	const FDreamCityFillResult Moved = FillPatchwork(Frame({ FVector2D(0, 0), FVector2D(60000, 0), FVector2D(61000, 59000), FVector2D(0, 60000) }), Settings);
	bool bKept = true;
	for (const FDreamCityPatch& Patch : Result.Patches)
	{
		if (Patch.Site.X < 40000 && Patch.Site.Y < 40000 && Patch.Site.X > 0 && Patch.Site.Y > 0)
		{
			const FDreamCityPatch* Same = Moved.Patches.FindByPredicate([&Patch](const FDreamCityPatch& Other) { return Other.Id == Patch.Id; });
			bKept &= Same && Same->Site == Patch.Site;
		}
	}
	TestTrue(TEXT("patches away from the moved corner keep their identities and sites"), bKept);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPatchworkRoomTest, "DreamCity.Fills.APatchworkCarriesABorderOnToTheRoadPastACornerTooNearIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPatchworkRoomTest::RunTest(const FString& Parameters)
{
	// The patchwork above, keeping the room a road of the fill needs beside the block's own (Room): 22 m, as an arterial's
	// and a collector's half widths and sidewalks.
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(60000, 0), FVector2D(60000, 60000), FVector2D(0, 60000) };
	FDreamCityPatchworkSettings Settings;
	Settings.Spacing = 21000;
	Settings.Jitter = 0.5;
	Settings.bRoom = false;
	// Keeping it as a patchwork does unless told not to.
	FDreamCityPatchworkSettings Keeping;
	Keeping.Spacing = Settings.Spacing;
	Keeping.Jitter = Settings.Jitter;
	constexpr double Room = 2200.0;
	FDreamCityFillFrame WithRoom = Frame(Square);
	WithRoom.Room = Room;
	const FDreamCityFillResult Drawn = FillPatchwork(Frame(Square), Settings);
	const FDreamCityFillResult Laid = FillPatchwork(WithRoom, Keeping);
	const auto ToRoad = [](const FVector2D& Point)
	{
		return FMath::Min(FMath::Min(Point.X, 60000.0 - Point.X), FMath::Min(Point.Y, 60000.0 - Point.Y));
	};
	const auto OnRoad = [&ToRoad](const FVector2D& Point) { return ToRoad(Point) <= 1.0; };
	const auto InRoom = [&ToRoad, &OnRoad](const FVector2D& Point) { return !OnRoad(Point) && ToRoad(Point) < Room; };

	// As drawn, some borders end at a corner within the room: the block has something to carry on.
	int32 ByTheRoad = 0;
	for (const FDreamCityFillRoad& Road : Drawn.Roads)
	{
		ByTheRoad += InRoom(Road.Points[0]) || InRoom(Road.Points.Last()) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("drawn, %d borders end at a corner within 22 m of the road"), ByTheRoad), ByTheRoad > 0);

	// Laid, none does, nor lies wholly within it.
	int32 EndsInRoom = 0;
	int32 WhollyInRoom = 0;
	for (const FDreamCityFillRoad& Road : Laid.Roads)
	{
		EndsInRoom += InRoom(Road.Points[0]) || InRoom(Road.Points.Last()) ? 1 : 0;
		WhollyInRoom += ToRoad((Road.Points[0] + Road.Points.Last()) * 0.5) < Room && ToRoad(Road.Points[0]) < Room && ToRoad(Road.Points.Last()) < Room ? 1 : 0;
	}
	TestEqual(TEXT("laid, no border ends within 22 m of the road but on it"), EndsInRoom, 0);
	TestEqual(TEXT("and none lies wholly within it"), WhollyInRoom, 0);

	// Every border drawn to no such corner is laid as drawn, to the bit and by the same identity; one drawn to one is carried
	// on along its own line to the road, by the same identity, or left out.
	int32 AsDrawn = 0;
	int32 CarriedOn = 0;
	int32 LeftOut = 0;
	bool bAsDrawn = true;
	bool bOnItsLine = true;
	for (const FDreamCityFillRoad& Road : Drawn.Roads)
	{
		const FDreamCityFillRoad* Same = Laid.Roads.FindByPredicate([&Road](const FDreamCityFillRoad& Other) { return Other.ParentEdge == Road.ParentEdge; });
		if (!InRoom(Road.Points[0]) && !InRoom(Road.Points.Last()))
		{
			++AsDrawn;
			bAsDrawn &= Same && Same->Points == Road.Points;
			continue;
		}
		if (!Same)
		{
			++LeftOut;
			continue;
		}
		++CarriedOn;
		const FVector2D Way = (Road.Points.Last() - Road.Points[0]).GetSafeNormal();
		for (int32 End = 0; End < 2; ++End)
		{
			const FVector2D& Was = End == 0 ? Road.Points[0] : Road.Points.Last();
			const FVector2D& Now = End == 0 ? Same->Points[0] : Same->Points.Last();
			bOnItsLine &= FMath::Abs(FVector2D::CrossProduct(Way, Now - Road.Points[0])) < 1.0 && (InRoom(Was) ? OnRoad(Now) : Now == Was);
		}
	}
	AddInfo(FString::Printf(TEXT("%d borders laid as drawn, %d carried on to the road, %d left out"), AsDrawn, CarriedOn, LeftOut));
	TestTrue(TEXT("a border to no corner by the road is laid as drawn, to the bit"), AsDrawn > 0 && bAsDrawn);
	TestTrue(TEXT("one to such a corner runs on along its own line to the road"), CarriedOn > 0 && bOnItsLine);
	TestEqual(TEXT("and no border is laid but those drawn"), Laid.Roads.Num(), AsDrawn + CarriedOn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPatchworkNoRoomTest, "DreamCity.Fills.APatchworkThatKeepsNoRoomIsDrawnAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPatchworkNoRoomTest::RunTest(const FString& Parameters)
{
	// The same block and the same room, the patchwork told not to keep it: its borders and patches to the bit as the fill
	// drew them before it could -- the digest of what it drew then -- and as with no room at all.
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(60000, 0), FVector2D(60000, 60000), FVector2D(0, 60000) };
	FDreamCityPatchworkSettings Settings;
	Settings.Spacing = 21000;
	Settings.Jitter = 0.5;
	Settings.bRoom = false;
	FDreamCityFillFrame WithRoom = Frame(Square);
	WithRoom.Room = 2200.0;
	const auto Digest = [](const FDreamCityFillResult& Result)
	{
		FXxHash64Builder Hash;
		const auto Points = [&Hash](const TArray<FVector2D>& Ring)
		{
			const int32 Count = Ring.Num();
			Hash.Update(&Count, sizeof(Count));
			Hash.Update(Ring.GetData(), Ring.Num() * sizeof(FVector2D));
		};
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			Hash.Update(&Road.ParentEdge.Value, sizeof(Road.ParentEdge.Value));
			const FString Class = Road.Class.ToString();
			Hash.Update(*Class, Class.Len() * sizeof(TCHAR));
			Hash.Update(&Road.bClosed, sizeof(Road.bClosed));
			Points(Road.Points);
		}
		for (const FDreamCityPatch& Patch : Result.Patches)
		{
			Hash.Update(&Patch.Id.Value, sizeof(Patch.Id.Value));
			Hash.Update(&Patch.Lattice, sizeof(Patch.Lattice));
			Hash.Update(&Patch.Site, sizeof(Patch.Site));
			Hash.Update(&Patch.Seed, sizeof(Patch.Seed));
			Points(Patch.Polygon);
		}
		return Hash.Finalize().Hash;
	};
	const FDreamCityFillResult Kept = FillPatchwork(WithRoom, Settings);
	const uint64 Drawn = Digest(Kept);
	AddInfo(FString::Printf(TEXT("%d borders, %d patches, digest %016llx"), Kept.Roads.Num(), Kept.Patches.Num(), Drawn));
	TestEqual(TEXT("drawn as before"), FString::Printf(TEXT("%016llx"), Drawn), FString(TEXT("4937fcd9236a0d49")));
	TestEqual(TEXT("and as with no room"), FString::Printf(TEXT("%016llx"), Drawn), FString::Printf(TEXT("%016llx"), Digest(FillPatchwork(Frame(Square), Settings))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOrganicRoomTest, "DreamCity.Fills.OrganicLanesKeepTheRoomTheyNeedBesideTheBlocksRoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOrganicRoomTest::RunTest(const FString& Parameters)
{
	// An old town's cells, jittered hard, in a block whose roads need 12 m beside them: no lane ends at a corner of its cells
	// within that room -- a lane to one is carried on to the road, at 30 degrees or more to it, or left out -- and none lies
	// wholly within it; a lane that comes to no such corner is laid as drawn, to the bit.
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(30000, 0), FVector2D(30000, 30000), FVector2D(0, 30000) };
	FDreamCityOrganicSettings Settings;
	Settings.Spacing = 4000;
	Settings.Jitter = 0.9;
	Settings.Drop = 0.15;
	Settings.Class = TEXT("Lane");
	constexpr double Room = 1200.0;
	FDreamCityFillFrame WithRoom = Frame(Square);
	WithRoom.Room = Room;
	const FDreamCityFillResult Drawn = FillOrganic(Frame(Square), Settings);
	const FDreamCityFillResult Laid = FillOrganic(WithRoom, Settings);
	const auto ToRoad = [](const FVector2D& Point)
	{
		return FMath::Min(FMath::Min(Point.X, 30000.0 - Point.X), FMath::Min(Point.Y, 30000.0 - Point.Y));
	};
	const auto OnRoad = [&ToRoad](const FVector2D& Point) { return ToRoad(Point) <= 1.0; };
	const auto InRoom = [&ToRoad, &OnRoad](const FVector2D& Point) { return !OnRoad(Point) && ToRoad(Point) < Room; };

	int32 ByTheRoad = 0;
	for (const FDreamCityFillRoad& Road : Drawn.Roads)
	{
		ByTheRoad += InRoom(Road.Points[0]) || InRoom(Road.Points.Last()) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("drawn, %d lanes end at a corner within 12 m of the road"), ByTheRoad), ByTheRoad > 0);
	int32 EndsInRoom = 0;
	int32 WhollyInRoom = 0;
	for (const FDreamCityFillRoad& Road : Laid.Roads)
	{
		EndsInRoom += InRoom(Road.Points[0]) || InRoom(Road.Points.Last()) ? 1 : 0;
		WhollyInRoom += ToRoad((Road.Points[0] + Road.Points.Last()) * 0.5) < Room && ToRoad(Road.Points[0]) < Room && ToRoad(Road.Points.Last()) < Room ? 1 : 0;
	}
	TestEqual(TEXT("laid, no lane ends within 12 m of the road but on it"), EndsInRoom, 0);
	TestEqual(TEXT("and none lies wholly within it"), WhollyInRoom, 0);
	int32 AsDrawn = 0;
	int32 Chords = 0;
	bool bAsDrawn = true;
	bool bChordsGone = true;
	bool bOnTheRoad = true;
	bool bSquareEnough = true;
	bool bOffTheCorners = true;
	for (const FDreamCityFillRoad& Road : Drawn.Roads)
	{
		const FDreamCityFillRoad* Same = Laid.Roads.FindByPredicate([&Road](const FDreamCityFillRoad& Other) { return Other.ParentEdge == Road.ParentEdge; });
		const bool bChord = OnRoad(Road.Points[0]) && OnRoad(Road.Points.Last()) && ToRoad((Road.Points[0] + Road.Points.Last()) * 0.5) < Room;
		if (bChord)
		{
			++Chords;
			bChordsGone &= !Same;
		}
		else if (!InRoom(Road.Points[0]) && !InRoom(Road.Points.Last()))
		{
			++AsDrawn;
			bAsDrawn &= Same && Same->Points == Road.Points;
		}
		else if (Same)
		{
			bOnTheRoad &= (InRoom(Road.Points[0]) ? OnRoad(Same->Points[0]) : Same->Points[0] == Road.Points[0])
				&& (InRoom(Road.Points.Last()) ? OnRoad(Same->Points.Last()) : Same->Points.Last() == Road.Points.Last());
			// Brought to the road, it meets it at 30 degrees or more: on a road along y, an edge where x is 0 or 300 m, the
			// lane's x-part is how square it meets it, the sine of the angle; on one along x, its y-part.
			const FVector2D Way = (Same->Points.Last() - Same->Points[0]).GetSafeNormal();
			for (int32 End = 0; End < 2; ++End)
			{
				const FVector2D& Now = End == 0 ? Same->Points[0] : Same->Points.Last();
				if (!InRoom(End == 0 ? Road.Points[0] : Road.Points.Last()) || !OnRoad(Now))
				{
					continue;
				}
				const bool bAlongY = FMath::Min(Now.X, 30000.0 - Now.X) <= 1.0;
				const bool bAlongX = FMath::Min(Now.Y, 30000.0 - Now.Y) <= 1.0;
				const double Sine = FMath::Max(bAlongY ? FMath::Abs(Way.X) : 0.0, bAlongX ? FMath::Abs(Way.Y) : 0.0);
				bSquareEnough &= Sine >= 0.5 - 1e-6;
				// Nor within the room of a corner of the block, where its roads meet.
				for (const FVector2D& Corner : Square)
				{
					bOffTheCorners &= FVector2D::Distance(Now, Corner) >= Room - 1.0;
				}
			}
		}
	}
	TestTrue(TEXT("a lane to no corner by the road is laid as drawn, to the bit"), AsDrawn > 0 && bAsDrawn);
	TestTrue(TEXT("one to such a corner, where it is laid, ends on the road there"), bOnTheRoad);
	TestTrue(TEXT("and meets it no more nearly along it than 30 degrees"), bSquareEnough);
	TestTrue(TEXT("nor within 12 m of a corner of the block"), bOffTheCorners);
	TestTrue(FString::Printf(TEXT("and a chord across a corner of the block, from road to road within the room, is left out (%d)"), Chords), bChordsGone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOrganicTest, "DreamCity.Fills.OrganicStreetsMeetThreeAtATimeAndDropSome",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOrganicTest::RunTest(const FString& Parameters)
{
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(30000, 0), FVector2D(30000, 30000), FVector2D(0, 30000) };
	FDreamCityOrganicSettings Settings;
	Settings.Drop = 0;
	const FDreamCityFillResult All = FillOrganic(Frame(Square), Settings);

	// Inside the block, every place streets meet is where three meet.
	TArray<FVector2D> Ends;
	for (const FDreamCityFillRoad& Road : All.Roads)
	{
		Ends.Add(Road.Points[0]);
		Ends.Add(Road.Points.Last());
	}
	int32 Corners = 0;
	int32 Threes = 0;
	for (const FVector2D& End : Ends)
	{
		if (End.X < 1 || End.Y < 1 || End.X > 29999 || End.Y > 29999)
		{
			continue; // on the block's own roads
		}
		++Corners;
		int32 Meeting = 0;
		for (const FVector2D& Other : Ends)
		{
			Meeting += FVector2D::Distance(End, Other) < 1e-3 ? 1 : 0;
		}
		Threes += Meeting == 3 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d of %d street ends meet two others"), Threes, Corners), Corners > 100 && Threes == Corners);

	Settings.Drop = 0.3;
	const FDreamCityFillResult Dropped = FillOrganic(Frame(Square), Settings);
	const double Kept = static_cast<double>(Dropped.Roads.Num()) / All.Roads.Num();
	TestTrue(FString::Printf(TEXT("dropping 30%% keeps %.2f"), Kept), Kept > 0.6 && Kept < 0.8);

	// Moving the far corner keeps the streets away from it.
	const FDreamCityFillResult Moved = FillOrganic(Frame({ FVector2D(0, 0), FVector2D(30000, 0), FVector2D(31000, 29000), FVector2D(0, 30000) }), Settings);
	bool bKept = true;
	for (const FDreamCityFillRoad& Road : Dropped.Roads)
	{
		if (Road.Points[0].X < 20000 && Road.Points[0].Y < 20000 && Road.Points.Last().X < 20000 && Road.Points.Last().Y < 20000)
		{
			const FDreamCityFillRoad* Same = Moved.Roads.FindByPredicate([&Road](const FDreamCityFillRoad& Other) { return Other.ParentEdge == Road.ParentEdge; });
			bKept &= Same && Same->Points == Road.Points;
		}
	}
	TestTrue(TEXT("streets away from the moved corner keep their identities and places"), bKept);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillNetworkTest, "DreamCity.Fills.AFillsRoadsJoinTheNetworkUnderTheirOwnIdentities",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillNetworkTest::RunTest(const FString& Parameters)
{
	// A grid in the town's first block, laid into the network with the town's roads.
	const FDreamCityId District(EDreamCityIdKind::District, 0xD157);
	const auto GridIn = [&District](const TArray<FDreamCityRoad>& Roads, FDreamCityNetwork& OutNetwork)
	{
		OutNetwork = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings()).Network;
		const FDreamCityBlocksResult Blocks = DreamCity::FindBlocks(OutNetwork);
		const FDreamCityBlock* Block = Blocks.Blocks.FindByPredicate([](const FDreamCityBlock& Each) { return Each.Id == DreamCityTests::TownBlock(0, 0); });
		FDreamCityGridSettings Grid;
		Grid.Cell = FVector2D(3000, 3000);
		return Block ? FillGrid(DreamCity::FillFrameOf(OutNetwork, *Block, District, 99), Grid) : FDreamCityFillResult();
	};
	TArray<FDreamCityRoad> Roads = DreamCityTests::TownRoads();
	FDreamCityNetwork Network;
	const FDreamCityFillResult Fill = GridIn(Roads, Network);
	if (!TestTrue(FString::Printf(TEXT("the grid lays streets (%d)"), Fill.Roads.Num()), Fill.Roads.Num() >= 4))
	{
		return false;
	}
	for (const FDreamCityFillRoad& Laid : Fill.Roads)
	{
		FDreamCityRoad& Road = Roads.AddDefaulted_GetRef();
		Road.ParentEdge = Laid.ParentEdge;
		Road.Width = 600;
		Road.Sidewalk = 150;
		for (const FVector2D& Point : Laid.Points)
		{
			Road.Points.Add(FVector(Point, 0.0));
		}
	}
	const FDreamCityNetwork Filled = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings()).Network;
	bool bAll = true;
	for (const FDreamCityFillRoad& Laid : Fill.Roads)
	{
		bAll &= Filled.FindParentEdge(Laid.ParentEdge) != INDEX_NONE && Filled.SubEdges.ContainsByPredicate([&Laid](const FDreamCitySubEdge& Edge) { return Edge.Parent == Laid.ParentEdge; });
	}
	TestTrue(TEXT("every street the grid laid is a parent edge of the network, cut into sub-edges"), bAll);

	// The block's corner dragged 3 m: the same anchor, so the same streets.
	TArray<FDreamCityRoad> Dragged = DreamCityTests::TownRoads();
	Dragged[0].Points[0].Y += 300.0;
	FDreamCityNetwork Unused;
	TArray<FDreamCityId> Before;
	TArray<FDreamCityId> After;
	for (const FDreamCityFillRoad& Road : Fill.Roads)
	{
		Before.Add(Road.ParentEdge);
	}
	for (const FDreamCityFillRoad& Road : GridIn(Dragged, Unused).Roads)
	{
		After.Add(Road.ParentEdge);
	}
	TestEqual(TEXT("dragging the block keeps the grid's streets"), After, Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillDrawingsTest, "DreamCity.Fills.DrawingsShowGridsPatchworkAndAnIslandTown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillDrawingsTest::RunTest(const FString& Parameters)
{
	// Not a check: drawings under Saved/DreamCity/Drawings, for a person to look at.
	const auto Draw = [this](const TCHAR* Name, const TArray<FVector2D>& Outline, const FDreamCityFillResult& Patchwork, const TArray<FDreamCityFillResult>& Grids)
	{
		TArray<FSvgLayer> Layers;
		FSvgLayer& Ground = Layers.AddDefaulted_GetRef();
		Ground.Fill = TEXT("#ece6d8");
		Ground.Stroke = TEXT("#1d2026");
		Ground.StrokeWidth = 2.0;
		Ground.Polygons.Add(Outline);
		for (const FDreamCityPatch& Patch : Patchwork.Patches)
		{
			FSvgLayer& Layer = Layers.AddDefaulted_GetRef();
			Layer.Fill = PatchColour(Patch.Seed);
			Layer.Stroke = TEXT("none");
			Layer.Polygons.Add(Patch.Polygon);
		}
		FSvgLayer& Locals = Layers.AddDefaulted_GetRef();
		Locals.Stroke = TEXT("#6b6f76");
		Locals.StrokeWidth = 1.0;
		for (const FDreamCityFillResult& Grid : Grids)
		{
			for (const FDreamCityFillRoad& Road : Grid.Roads)
			{
				Locals.Lines.Add(Road.Points);
			}
		}
		FSvgLayer& Borders = Layers.AddDefaulted_GetRef();
		Borders.Stroke = TEXT("#3b4048");
		Borders.StrokeWidth = 2.5;
		for (const FDreamCityFillRoad& Road : Patchwork.Roads)
		{
			Borders.Lines.Add(Road.Points);
		}
		TestTrue(FString::Printf(TEXT("%s drawn"), Name), WriteSvg(DrawingPath(Name), Layers, 900.0, 1500.0));
	};

	// A grid on a skewed block, turned, jittered and merged.
	{
		const TArray<FVector2D> Block = { FVector2D(0, 0), FVector2D(24000, 2000), FVector2D(22000, 16000), FVector2D(1000, 14000) };
		FDreamCityFillFrame Fill = Frame(Block);
		Fill.Axis = (Block[1] - Block[0]).GetSafeNormal();
		FDreamCityGridSettings Grid;
		Grid.Cell = FVector2D(4000, 3000);
		Grid.Turn = FMath::DegreesToRadians(8.0);
		Grid.Jitter = 0.3;
		Grid.Merge = 0.15;
		Draw(TEXT("Fill_Grid"), Block, FDreamCityFillResult(), { FillGrid(Fill, Grid) });
	}

	// An island: an irregular coast, a patchwork of districts, each laid out with a grid of its own.
	{
		TArray<FVector2D> Coast;
		for (int32 Step = 0; Step < 72; ++Step)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Step / 72;
			const double Radius = 50000.0 * (1.0 + 0.12 * FMath::Sin(3 * Angle + 0.7) + 0.07 * FMath::Sin(7 * Angle + 2.1) + 0.04 * FMath::Sin(13 * Angle));
			Coast.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FDreamCityFillFrame Island = Frame(Coast);
		Island.Anchor = Coast[0];
		Island.Axis = (Coast[1] - Coast[0]).GetSafeNormal();
		FDreamCityPatchworkSettings Patches;
		Patches.Spacing = 21000;
		Patches.Jitter = 0.6;
		const FDreamCityFillResult Patchwork = FillPatchwork(Island, Patches);
		TArray<FDreamCityFillResult> Grids;
		for (const FDreamCityPatch& Patch : Patchwork.Patches)
		{
			FDreamCityRandom Random(Patch.Seed);
			FDreamCityFillFrame Inner;
			Inner.District = Patch.Id;
			Inner.Face = Patch.Id;
			Inner.Polygon = Patch.Polygon;
			Inner.Anchor = Patch.Site;
			Inner.Axis = FVector2D(1, 0).GetRotated(Random.Range(0, 90));
			Inner.Seed = Patch.Seed;
			FDreamCityGridSettings Grid;
			Grid.Cell = FVector2D(Random.Range(5000, 11000), Random.Range(3500, 7000));
			Grid.Jitter = Random.Range(0, 0.4);
			Grid.Merge = Random.Range(0, 0.25);
			Grids.Add(FillGrid(Inner, Grid));
		}
		Draw(TEXT("Fill_Island"), Coast, Patchwork, Grids);
	}

	// An old town: lanes that wander, inside a rough ring.
	{
		TArray<FVector2D> Ring;
		for (int32 Step = 0; Step < 48; ++Step)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Step / 48;
			const double Radius = 16000.0 * (1.0 + 0.08 * FMath::Sin(2 * Angle + 0.3) + 0.05 * FMath::Sin(5 * Angle + 1.3));
			Ring.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		FDreamCityFillFrame Town = Frame(Ring);
		Town.Axis = (Ring[1] - Ring[0]).GetSafeNormal();
		FDreamCityOrganicSettings Lanes;
		Lanes.Spacing = 3100;
		Lanes.Jitter = 0.9;
		Lanes.Drop = 0.2;
		Draw(TEXT("Fill_OldTown"), Ring, FDreamCityFillResult(), { FillOrganic(Town, Lanes) });
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillJoinEndsTest, "DreamCity.Fills.JoinEndsMeetsTheRoadsAnEndStoppedShortOf",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillJoinEndsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityFillTests;

	// A square block, 200 m across, and the roads a fill left in it: one stopping 0.6 m short of the outline, one 3 m short of another
	// road, one that touches another, and one that stops short of everything by 20 m.
	const FDreamCityFillFrame Block = Frame({ FVector2D(0, 0), FVector2D(20000, 0), FVector2D(20000, 20000), FVector2D(0, 20000) });
	const auto Road = [](const TCHAR* Name, const TArray<FVector2D>& Points)
	{
		FDreamCityFillRoad Out;
		Out.ParentEdge = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(Name).Build();
		Out.Points = Points;
		return Out;
	};
	FDreamCityFillResult Fill;
	Fill.Roads = {
		Road(TEXT("Short"), { FVector2D(2000, 5000), FVector2D(19940, 6000) }),
		Road(TEXT("Under"), { FVector2D(10000, 2000), FVector2D(10000, 12700) }),
		Road(TEXT("Across"), { FVector2D(0, 13000), FVector2D(20000, 13000) }),
		Road(TEXT("Touching"), { FVector2D(5000, 13000), FVector2D(5000, 19000) }),
		Road(TEXT("Loose"), { FVector2D(3000, 16000), FVector2D(6000, 16000) }),
	};
	const FDreamCityFillResult Before = Fill;

	DreamCity::JoinFillEnds(Block, Fill, 800.0);
	TestEqual(TEXT("the same roads, under the same identities"), Ids(Fill), Ids(Before));
	const auto Find = [&Fill](const TCHAR* Name) -> const FDreamCityFillRoad&
	{
		const FDreamCityId Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(Name).Build();
		return *Fill.Roads.FindByPredicate([&Id](const FDreamCityFillRoad& Each) { return Each.ParentEdge == Id; });
	};
	TestTrue(TEXT("the road 0.6 m short of the outline ends on it"), Find(TEXT("Short")).Points.Last().Equals(FVector2D(20000, 6000), 1e-6));
	TestTrue(TEXT("the road 3 m short of another ends on it"), Find(TEXT("Under")).Points.Last().Equals(FVector2D(10000, 13000), 1e-6));
	TestTrue(TEXT("a road that touches another stays"), Find(TEXT("Touching")).Points == Before.Roads[3].Points);
	TestTrue(TEXT("and one far from everything"), Find(TEXT("Loose")).Points == Before.Roads[4].Points);
	TestTrue(TEXT("a road's other end stays"), Find(TEXT("Short")).Points[0] == Before.Roads[0].Points[0] && Find(TEXT("Under")).Points[0] == Before.Roads[1].Points[0]);

	FDreamCityFillResult Near = Before;
	DreamCity::JoinFillEnds(Block, Near, 200.0);
	TestTrue(TEXT("with a reach of 2 m the gap of 0.6 m is closed and that of 3 m is not"),
		Near.Roads[0].Points.Last().Equals(FVector2D(20000, 6000), 1e-6) && Near.Roads[1].Points == Before.Roads[1].Points);

	FDreamCityFillResult Again = Before;
	DreamCity::JoinFillEnds(Block, Again, 800.0);
	bool bSame = true;
	for (int32 Index = 0; Index < Again.Roads.Num(); ++Index)
	{
		bSame &= Again.Roads[Index].Points == Fill.Roads[Index].Points;
	}
	TestTrue(TEXT("the same to the bit"), bSame);

	// A fill's own roads end on the outline or on one another: nothing a grid lays moves.
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(4000, 3000);
	FDreamCityFillResult Streets = FillGrid(Block, Grid);
	const FDreamCityFillResult Laid = Streets;
	DreamCity::JoinFillEnds(Block, Streets, 800.0);
	bool bUntouched = Streets.Roads.Num() == Laid.Roads.Num();
	for (int32 Index = 0; bUntouched && Index < Laid.Roads.Num(); ++Index)
	{
		bUntouched &= Streets.Roads[Index].Points == Laid.Roads[Index].Points;
	}
	TestTrue(TEXT("a grid is left as it is"), bUntouched && !Laid.Roads.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridRoomTest, "DreamCity.Fills.AGridLeavesOutAStreetRunningAlongTheBlocksRoadWithinTheRoomItNeeds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridRoomTest::RunTest(const FString& Parameters)
{
	// 200 m along, its north road falling 37 m from west to east -- 10 degrees off the grid's streets along -- and 15 m of room
	// by the block's roads. The street along at 80 m runs 21 m short of the north road by its middle, and 5 m short at its east
	// end: where it runs within the room it would lie on that road, and its stretches there are left out; to the west it is laid.
	// The streets across at 60 m and 120 m meet the north road, crossing the room to it (the one at 180 m runs too near the east
	// road for the grid's MinGap, as ever).
	FDreamCityFillFrame Block = Frame({ FVector2D(0, 0), FVector2D(20000, 0), FVector2D(20000, 8300), FVector2D(0, 12000) });
	Block.Room = 1500.0;
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(6000, 4000);
	const FDreamCityFillResult Result = FillGrid(Block, Grid);
	const FVector2D NorthWest(0, 12000);
	const FVector2D NorthEast(20000, 8300);
	const FVector2D North = (NorthWest - NorthEast).GetSafeNormal();
	const auto ToNorth = [&NorthEast, &North](const FVector2D& Point)
	{
		return FMath::Abs(FVector2D::CrossProduct(North, Point - NorthEast));
	};
	int32 Beside = 0;
	bool bWest = false;
	int32 Meeting = 0;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
		{
			const FVector2D Middle = (Road.Points[Index - 1] + Road.Points[Index]) * 0.5;
			const FVector2D Way = (Road.Points[Index] - Road.Points[Index - 1]).GetSafeNormal();
			Beside += ToNorth(Middle) < 1500.0 && FMath::Abs(FVector2D::DotProduct(Way, North)) > UE_DOUBLE_HALF_SQRT_3 ? 1 : 0;
			bWest |= FMath::IsNearlyEqual(Middle.Y, 8000.0, 1.0) && Middle.X < 6000.0;
		}
		Meeting += ToNorth(Road.Points[0]) < 1.0 || ToNorth(Road.Points.Last()) < 1.0 ? 1 : 0;
	}
	TestEqual(TEXT("no stretch runs along the north road within the room"), Beside, 0);
	TestTrue(TEXT("the street along at 80 m laid to the west, clear of it"), bWest);
	TestEqual(TEXT("the streets across meet it"), Meeting, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridSlantIntoRoomTest, "DreamCity.Fills.AGridLeavesOutAStreetRunningIntoTheRoomAlongTheBlocksRoadThoughItsMiddleIsClear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridSlantIntoRoomTest::RunTest(const FString& Parameters)
{
	// 200 m by 100 m, its roads reaching 8 m from their middles and the fill's 1.5 m -- 9.5 m of room -- and a grid turned 10
	// degrees off them, its streets 35 m apart. The street through the anchor leaves the south-west corner along the south
	// road, and the one 70 m across runs in to the north road at that slant: each lies within the room beside the road for
	// 54 m, though its middle is 17 m and 14 m off, clear of the room and of the grid's MinGap -- on the road, or on a junction
	// of the block's own. Both are left out. The one 35 m across meets the west and east roads nearly square and is laid whole.
	FDreamCityFillFrame Block = Frame({ FVector2D(0, 0), FVector2D(20000, 0), FVector2D(20000, 10000), FVector2D(0, 10000) });
	for (int32 Side = 0; Side < 4; ++Side)
	{
		FDreamCityFillStreet& Street = Block.Streets.AddDefaulted_GetRef();
		Street.Line = { Block.Polygon[Side], Block.Polygon[(Side + 1) % 4] };
		Street.Reach = 800.0;
	}
	Block.Reach = 150.0;
	Block.Room = 950.0;
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(40000, 3500);
	Grid.Turn = FMath::DegreesToRadians(10.0);
	const FDreamCityFillResult Result = FillGrid(Block, Grid);
	int32 Beside = 0;
	bool bAcross = false;
	for (const FDreamCityFillRoad& Road : Result.Roads)
	{
		for (int32 Index = 1; Index < Road.Points.Num(); ++Index)
		{
			const FVector2D& A = Road.Points[Index - 1];
			const FVector2D& B = Road.Points[Index];
			const bool bGlancing = FMath::Abs((B - A).GetSafeNormal().X) > UE_DOUBLE_HALF_SQRT_3;
			for (double At = 0.0; bGlancing && At <= 1.0; At += 0.01)
			{
				const double Y = FMath::Lerp(A.Y, B.Y, At);
				Beside += Y < 950.0 || Y > 10000.0 - 950.0 ? 1 : 0;
			}
		}
		bAcross |= Road.Points.Num() >= 2 && FVector2D::Distance(Road.Points[0], FVector2D(0, 3554)) < 100.0
			&& FVector2D::Distance(Road.Points.Last(), FVector2D(20000, 7080)) < 100.0;
	}
	TestEqual(TEXT("nothing runs along the south or north road within the room"), Beside, 0);
	TestTrue(TEXT("the street 35 m across laid from the west road to the east"), bAcross);
	TestEqual(TEXT("and it alone"), Result.Roads.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillHeldAxisTest, "DreamCity.Fills.AFramesAxisRunsAlongARoadAHandBentTowardItsNextJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillHeldAxisTest::RunTest(const FString& Parameters)
{
	// A block 100 by 80 m of four roads a fill laid, each bent 8 m in at its middle by a hand: whichever corner is the
	// anchor, the road its axis runs along is one bent, and the axis runs toward that road's other junction, as the road
	// ran before the hand -- not along the first stretch of the bend, 9 degrees off it.
	const FVector2D Corners[4] = { FVector2D(0, 0), FVector2D(10000, 0), FVector2D(10000, 8000), FVector2D(0, 8000) };
	TArray<FDreamCityRoad> Roads;
	for (int32 Side = 0; Side < 4; ++Side)
	{
		const FVector2D From = Corners[Side];
		const FVector2D To = Corners[(Side + 1) % 4];
		const FVector2D Way = (To - From).GetSafeNormal();
		const FVector2D Bent = (From + To) * 0.5 + FVector2D(-Way.Y, Way.X) * 800.0;
		FDreamCityRoad& Road = Roads.AddDefaulted_GetRef();
		Road.ParentEdge = FDreamCityId(EDreamCityIdKind::Edge, 0xB0 + Side);
		Road.bHeld = true;
		Road.Points = { FVector(From, 0.0), FVector(Bent, 0.0), FVector(To, 0.0) };
		Road.Class = TEXT("Local");
		Road.Width = 800.0;
		Road.Sidewalk = 200.0;
	}
	const FDreamCityNetwork Network = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings()).Network;
	const FDreamCityBlocksResult Blocks = DreamCity::FindBlocks(Network);
	if (!TestEqual(TEXT("one block"), Blocks.Blocks.Num(), 1))
	{
		return false;
	}
	const FDreamCityFillFrame Frame = DreamCity::FillFrameOf(Network, Blocks.Blocks[0], FDreamCityId(EDreamCityIdKind::District, 0xD157), 1);
	// The road at the anchor with the smallest parent edge, and its other junction.
	const FDreamCitySubEdge* Axis = nullptr;
	for (const FDreamCitySubEdge& Edge : Network.SubEdges)
	{
		const bool bAt = FVector2D(Edge.Points[0]).Equals(Frame.Anchor, 1.0) || FVector2D(Edge.Points.Last()).Equals(Frame.Anchor, 1.0);
		if (bAt && (!Axis || Edge.Parent < Axis->Parent))
		{
			Axis = &Edge;
		}
	}
	if (!TestNotNull(TEXT("a road at the anchor"), Axis))
	{
		return false;
	}
	TestTrue(TEXT("held"), Network.ParentEdges[Axis->ParentIndex].bHeld);
	const FVector2D Next = FVector2D(Axis->Points[0]).Equals(Frame.Anchor, 1.0) ? FVector2D(Axis->Points.Last()) : FVector2D(Axis->Points[0]);
	const FVector2D Chord = (Next - Frame.Anchor).GetSafeNormal();
	TestTrue(*FString::Printf(TEXT("the axis (%.4f, %.4f) toward its next junction (%.4f, %.4f)"), Frame.Axis.X, Frame.Axis.Y, Chord.X, Chord.Y),
		FVector2D::DotProduct(Frame.Axis, Chord) > FMath::Cos(FMath::DegreesToRadians(0.5)));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
