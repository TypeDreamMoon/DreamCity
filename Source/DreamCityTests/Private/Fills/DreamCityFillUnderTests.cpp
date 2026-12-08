// Copyright DreamMoon. All Rights Reserved.

// A grid's streets under a raised road high enough to pass under: they cross under it, but none runs along under it or
// beside it nearer than its streets keep apart. And a grid the city gives no turn runs square to its block's main road.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFillUnderTests
{
	/** A block 300 m by 240 m, its axis along X from its corner at the origin. */
	FDreamCityFillFrame Block()
	{
		FDreamCityFillFrame Frame;
		Frame.District = FDreamCityId(EDreamCityIdKind::District, 0xD158);
		Frame.Face = FDreamCityId(EDreamCityIdKind::Face, 0xFACF);
		Frame.Polygon = { FVector2D(0, 0), FVector2D(30000, 0), FVector2D(30000, 24000), FVector2D(0, 24000) };
		Frame.Anchor = FVector2D(0, 0);
		Frame.Axis = FVector2D(1, 0);
		Frame.Seed = 4242;
		return Frame;
	}

	/** Streets along X, by the middle of each of their stretches: how far from y = 120 m the nearest one runs, cm. */
	double NearestAlong(const FDreamCityFillResult& Result)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			for (int32 Index = 0; Index + 1 < Road.Points.Num(); ++Index)
			{
				const FVector2D Way = (Road.Points[Index + 1] - Road.Points[Index]).GetSafeNormal();
				if (FMath::Abs(Way.X) > UE_DOUBLE_HALF_SQRT_2)
				{
					Nearest = FMath::Min(Nearest, FMath::Abs((Road.Points[Index].Y + Road.Points[Index + 1].Y) * 0.5 - 12000.0));
				}
			}
		}
		return Nearest;
	}

	/** Streets that run from south of y = 120 m to north of it. */
	int32 CrossingUnder(const FDreamCityFillResult& Result)
	{
		int32 Count = 0;
		for (const FDreamCityFillRoad& Road : Result.Roads)
		{
			const bool bSouth = Road.Points.ContainsByPredicate([](const FVector2D& Point) { return Point.Y < 12000.0 - 100.0; });
			const bool bNorth = Road.Points.ContainsByPredicate([](const FVector2D& Point) { return Point.Y > 12000.0 + 100.0; });
			Count += bSouth && bNorth ? 1 : 0;
		}
		return Count;
	}
}

namespace DreamCityFillUnderTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillUnderTest, "DreamCity.Fills.Overheads.AGridsStreetsCrossUnderARaisedRoadButNoneRunsAlongIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillUnderTest::RunTest(const FString& Parameters)
{
	// Streets 40 m apart across the block, one of them at y = 120 m; a raised road along X there, the ground under it open
	// 15 m either side of its middle, a street's own half width and sidewalk with it.
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(6000, 4000);
	Grid.Class = TEXT("Street");
	const FDreamCityFillFrame Plain = Block();
	const FDreamCityFillResult Before = FillGrid(Plain, Grid);
	TestTrue(FString::Printf(TEXT("without it a street runs along y = 120 m (%.0f cm off)"), NearestAlong(Before)), NearestAlong(Before) < 100.0);

	FDreamCityFillFrame Under = Block();
	FDreamCityFillOverhead& Over = Under.Overheads.AddDefaulted_GetRef();
	Over.Line = { FVector2D(-5000, 12000), FVector2D(35000, 12000) };
	Over.HalfWidth = 1500.0;
	const FDreamCityFillResult After = FillGrid(Under, Grid);
	TestTrue(FString::Printf(TEXT("with it none runs along it nearer than half the spacing past the open ground (%.0f cm off)"), NearestAlong(After)),
		NearestAlong(After) >= 1500.0 + 2000.0 - 1.0);
	TestTrue(TEXT("streets still run along the block beyond that"), NearestAlong(After) < 5000.0);
	TestTrue(FString::Printf(TEXT("and streets cross under it (%d)"), CrossingUnder(After)), CrossingUnder(After) >= 3);
	TestEqual(TEXT("as many as crossed where it was not"), CrossingUnder(After), CrossingUnder(Before));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCityUnderTest, "DreamCity.Fills.Overheads.ACitysGridLaysNoStreetAlongUnderItsRaisedRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCityUnderTest::RunTest(const FString& Parameters)
{
	// A raised road along X at y = 40 m, rising from the ground at its west end as a freeway off a coast does; a grid of
	// streets 40 m apart under it. Its deck 6 m either side of its middle, 3 m clear past that, a street's 6 m more: no
	// street of the grid runs along it within 35 m of its middle, past where it rises above the street's headroom.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Under(Seed = 21)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main = line((-210m, -140m), (210m, -140m), Class = Street);
        Side = line((0m, -160m), (0m, 160m), Class = Street);
        Deck = line((-210m, 40m, 0m), (-150m, 40m, 12m), (210m, 40m, 12m), Class = Freeway, Level = 1);
        class Street  { Width = 8m; Sidewalk = 2m; }
        class Freeway { Width = 12m; Sidewalk = 0m; Piers = 30m; }
    }

    district Town {
        Fill = grid(Cell = (50m, 40m), Class = Street);
    }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	int32 Laid = 0;
	int32 Along = 0;
	for (const FDreamCitySubEdge& SubEdge : City.Network.SubEdges)
	{
		if (City.Network.ParentEdges[SubEdge.ParentIndex].Source.IsValid())
		{
			continue;
		}
		++Laid;
		const FVector2D From(SubEdge.Points[0]);
		const FVector2D To(SubEdge.Points.Last());
		const FVector2D Middle = (From + To) * 0.5;
		const bool bAlong = FMath::Abs((To - From).GetSafeNormal().X) > UE_DOUBLE_HALF_SQRT_2;
		if (bAlong && Middle.X > -13000.0 && FMath::Abs(Middle.Y - 4000.0) < 3500.0)
		{
			++Along;
			AddInfo(FString::Printf(TEXT("along it: %s to %s"), *From.ToString(), *To.ToString()));
		}
	}
	TestTrue(FString::Printf(TEXT("the grid lays streets (%d)"), Laid), Laid > 10);
	TestEqual(TEXT("none along under the raised road"), Along, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGridSquareTest, "DreamCity.Fills.Grid.AGridRunsSquareToItsBlocksMainRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGridSquareTest::RunTest(const FString& Parameters)
{
	// A block on a wide avenue along X, its other sides a narrow street along X and two slanting at 45 degrees: whichever its
	// axis runs along, its grid's streets run along the avenue or square to it. The city ends a strip too narrow for a street
	// beyond its roads: a grid round it would count from the city's edge, and meeting the block's roads between this one's
	// streets would drag their ends.
	const FString Source = TEXT(R"DCT(city Square(Seed = 9)
{
    Boundary = polygon((-325m, -110m), (325m, -110m), (160m, 60m), (-160m, 60m));

    network {
        Front  = line((-300m, -100m), (300m, -100m), Class = Avenue);
        East   = line((300m, -100m), (150m, 50m), Class = Street);
        North  = line((150m, 50m), (-150m, 50m), Class = Street);
        West   = line((-150m, 50m), (-300m, -100m), Class = Street);
        class Avenue { Width = 24m; Sidewalk = 5m; }
        class Street { Width = 8m; Sidewalk = 2m; }
    }

    district Town {
        Fill = grid(Cell = (45m, 35m)%TURN%, Class = Street);
    }
}
)DCT");
	const auto Slanting = [this, &Source](const TCHAR* Turn, int32& OutLaid)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source.Replace(TEXT("%TURN%"), Turn));
		OutLaid = 0;
		if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
		{
			for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
			{
				AddInfo(Diagnostic.ToString());
			}
			return -1.0;
		}
		const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
		// Of the length of the streets laid in the block, its street lines aside, the share that runs slantwise.
		double Slant = 0;
		double Length = 0;
		for (const FDreamCitySubEdge& SubEdge : City.Network.SubEdges)
		{
			const FVector2D Middle = FVector2D(SubEdge.Points[0] + SubEdge.Points.Last()) * 0.5;
			const bool bInside = Middle.Y > -8500.0 && Middle.Y < 4000.0 && FMath::Abs(Middle.X) < 15000.0 + (5000.0 - Middle.Y) - 1500.0;
			if (City.Network.ParentEdges[SubEdge.ParentIndex].Source.IsValid() || !bInside)
			{
				continue;
			}
			++OutLaid;
			const FVector2D Way = FVector2D(SubEdge.Points.Last() - SubEdge.Points[0]);
			const FVector2D Direction = Way.GetSafeNormal();
			Length += Way.Size();
			Slant += FMath::Abs(Direction.X) > 0.02 && FMath::Abs(Direction.Y) > 0.02 ? Way.Size() : 0.0;
		}
		return Length > 0 ? Slant / Length : -1.0;
	};
	int32 Laid = 0;
	const double Slant = Slanting(TEXT(""), Laid);
	TestTrue(FString::Printf(TEXT("the grid lays streets in the block (%d)"), Laid), Laid > 4);
	// The ends a fill joins where they meet near a slanting side may slant a little; its streets run square.
	TestTrue(FString::Printf(TEXT("they run along the avenue or square to it (%.0f%% slanting)"), Slant * 100.0), Slant >= 0.0 && Slant < 0.1);
	int32 Turned = 0;
	TestTrue(TEXT("a turn the city gives is the grid's own"), Slanting(TEXT(", Turn = 30deg"), Turned) > 0.5);
	return true;
}
}

#endif
