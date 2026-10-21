// Copyright DreamMoon. All Rights Reserved.

// Terraces on a block's ground, walled where they part from each other and from the land round them: nothing is left open
// between them -- no shelf of land in a narrow gap between two, no coping by a corner hanging over the terrace below.

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCitySeams.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTerraceTests
{
	/** A lot: its ring, and how high it lies. */
	struct FTerrace
	{
		TArray<FVector2D> Ring;
		double BaseZ = 0;
	};

	/** Ground as high as Height gives over 60 m square round the middle, one block over 50 m of it, and its lots: each ring
	 *  at its height. */
	FDreamCityLayout Terraces(const TFunctionRef<double(const FVector2D&)> Height, const TArray<FTerrace>& Lots)
	{
		FDreamCityLayout Layout;
		Layout.Ground.Origin = FVector2D(-3000.0, -3000.0);
		Layout.Ground.Cell = 200.0;
		Layout.Ground.Columns = 31;
		Layout.Ground.Rows = 31;
		for (int32 Row = 0; Row < Layout.Ground.Rows; ++Row)
		{
			for (int32 Column = 0; Column < Layout.Ground.Columns; ++Column)
			{
				Layout.Ground.Heights.Add(float(Height(Layout.Ground.Origin + FVector2D(Column, Row) * Layout.Ground.Cell)));
			}
		}
		FDreamCityBlock& Block = Layout.Blocks.AddDefaulted_GetRef();
		Block.Id = DreamCity::CityId(TEXT("Terraces"));
		Block.Shape.AddDefaulted_GetRef().Outer.Points = { FVector2D(-2500.0, -2500.0), FVector2D(2500.0, -2500.0), FVector2D(2500.0, 2500.0), FVector2D(-2500.0, 2500.0) };
		for (const FTerrace& Each : Lots)
		{
			FDreamCityLot& Lot = Layout.Lots.AddDefaulted_GetRef();
			Lot.Face = Block.Id;
			Lot.Polygon = Each.Ring;
			Lot.BaseZ = Each.BaseZ;
		}
		return Layout;
	}

	/** Where, within the block, something is left open. */
	FDreamCitySeams SeamsOf(const FDreamCityLayout& Layout)
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		DreamCity::BakeStreets(Layout, Surfaces);
		return DreamCity::FindSeams(Surfaces, { FVector2D(-2400.0, -2400.0), FVector2D(2400.0, -2400.0), FVector2D(2400.0, 2400.0), FVector2D(-2400.0, 2400.0) }, 10.0);
	}
}

using namespace DreamCityTerraceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTerraceGapsTest, "DreamCity.City.Ground.TerracesLeaveNothingOpenBetweenThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTerraceGapsTest::RunTest(const FString& Parameters)
{
	const auto Report = [this](const TCHAR* What, const FDreamCitySeams& Seams)
	{
		TestEqual(FString::Printf(TEXT("%s: no hole"), What), Seams.Holes.Num(), 0);
		TestEqual(FString::Printf(TEXT("%s: no step open"), What), Seams.Steps.Num(), 0);
		for (int32 Index = 0; Index < Seams.Steps.Num() && Index < 5; ++Index)
		{
			AddInfo(FString::Printf(TEXT("%s: open step at (%.0f, %.0f, %.0f)"), What, Seams.Steps[Index].X, Seams.Steps[Index].Y, Seams.Steps[Index].Z));
		}
	};
	// On a slope, a high terrace and a low one 15 cm apart: the land in the gap lies at the slope's height, between theirs.
	{
		const FDreamCityLayout Layout = Terraces([](const FVector2D& Point) { return 0.15 * (Point.X + 3000.0); }, {
			{ { FVector2D(0.0, -1000.0), FVector2D(1000.0, -1000.0), FVector2D(1000.0, 0.0), FVector2D(0.0, 0.0) }, 800.0 },
			{ { FVector2D(-1000.0, -1000.0), FVector2D(-15.0, -1000.0), FVector2D(-15.0, 0.0), FVector2D(-1000.0, 0.0) }, 300.0 } });
		Report(TEXT("a narrow gap between two"), SeamsOf(Layout));
	}
	// A gap of 3 cm between two terraces cut into a hill above them both: the land in it stands up between them like a fin.
	{
		const FDreamCityLayout Layout = Terraces([](const FVector2D&) { return 1000.0; }, {
			{ { FVector2D(0.0, -1000.0), FVector2D(1000.0, -1000.0), FVector2D(1000.0, 0.0), FVector2D(0.0, 0.0) }, 300.0 },
			{ { FVector2D(-1000.0, -1000.0), FVector2D(-3.0, -1000.0), FVector2D(-3.0, 0.0), FVector2D(-1000.0, 0.0) }, 200.0 } });
		Report(TEXT("a gap of a few centimetres"), SeamsOf(Layout));
	}
	// On level ground above both, a low terrace and a higher one meeting at a corner, the higher one's edge turning away from
	// the low one's: the wall along that edge faces the land in the wedge between them, its coping on that side.
	{
		const FDreamCityLayout Layout = Terraces([](const FVector2D&) { return 500.0; }, {
			{ { FVector2D(0.0, -1000.0), FVector2D(1000.0, -1000.0), FVector2D(1000.0, 0.0), FVector2D(0.0, 0.0) }, 200.0 },
			{ { FVector2D(-1000.0, 0.0), FVector2D(0.0, 0.0), FVector2D(1000.0, 300.0), FVector2D(1000.0, 1000.0), FVector2D(-1000.0, 1000.0) }, 300.0 } });
		Report(TEXT("a corner turning away"), SeamsOf(Layout));
	}
	// A high terrace with a sharp corner, over a low one along one side and the land along the other: neither wall's coping
	// hangs past the corner, over the low terrace or the land.
	{
		const FDreamCityLayout Layout = Terraces([](const FVector2D&) { return 500.0; }, {
			{ { FVector2D(0.0, 0.0), FVector2D(1000.0, 0.0), FVector2D(1000.0, 200.0) }, 800.0 },
			{ { FVector2D(0.0, -1000.0), FVector2D(1000.0, -1000.0), FVector2D(1000.0, 0.0), FVector2D(0.0, 0.0) }, 200.0 } });
		Report(TEXT("a sharp corner"), SeamsOf(Layout));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTerraceCopingSidesTest, "DreamCity.City.Ground.ACopingStopsWhereItsWallChangesSides",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTerraceCopingSidesTest::RunTest(const FString& Parameters)
{
	// A terrace on a slope rising steeply north, the land passing its height 6.25 m up its east side, half way along a piece of
	// its wall: the wall holds the terrace up south of there and the land back north of it, its coping on the terrace's side
	// and then on the land's. Each stops short of where the land passes, where the wall is low -- they do not meet there
	// 30 cm apart across it.
	const FDreamCityLayout Layout = Terraces([](const FVector2D& Point) { return 0.6 * (Point.Y + 3000.0); }, {
		{ { FVector2D(0.0, -1000.0), FVector2D(1000.0, -1000.0), FVector2D(1000.0, 0.0), FVector2D(0.0, 0.0) }, 1428.0 } });
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(Layout, Surfaces);
	const FDreamCitySurfaceMesh* Walls = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Retaining; });
	if (!TestNotNull(TEXT("walls"), Walls))
	{
		return false;
	}
	int32 Inside = 0;
	int32 Outside = 0;
	int32 Near = 0;
	for (int32 Index = 0; Index + 2 < Walls->Indices.Num(); Index += 3)
	{
		const FVector3f A = Walls->Positions[Walls->Indices[Index]];
		const FVector3f B = Walls->Positions[Walls->Indices[Index + 1]];
		const FVector3f C = Walls->Positions[Walls->Indices[Index + 2]];
		const FVector3f Middle = (A + B + C) / 3.0f;
		if (FVector3f::CrossProduct(B - A, C - A).GetSafeNormal().Z < 0.7f || FMath::Abs(Middle.X - 1000.0f) > 40.0f || Middle.Y < -990.0f || Middle.Y > -10.0f)
		{
			continue;
		}
		// A coping's top along the east side, level or sloping with the land: on the terrace's side, or the land's.
		(Middle.X < 1000.0f ? Inside : Outside) += 1;
		for (const FVector3f& Corner : { A, B, C })
		{
			Near += FMath::Abs(Corner.Y + 625.0f) < 40.0f ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("a coping on the terrace's side (%d) and on the land's (%d)"), Inside, Outside), Inside > 0 && Outside > 0);
	TestEqual(TEXT("none where the wall changes sides"), Near, 0);
	return true;
}

#endif
