// Copyright DreamMoon. All Rights Reserved.

// Ground dressed as a lot of its own keeps a polygon by a point surely inside it: a lawn over a yard bent round a way's
// landing -- a U -- or round a corner -- an L -- stands on its ground and is kept, the mean of its points lying off it or not;
// one over a hole in the ground is left out. The same polygon is judged at the same point every time.

#include "DreamCityGroundDressing.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityTerrain.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityConcaveGroundTests
{
	using namespace DreamCityTests::Grammar;

	/** A lot on Ring, its edges all sides. */
	FDreamCityLot LotOn(const TArray<FVector2D>& Ring)
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("concave")).Build();
		Lot.Seed = 7;
		Lot.Polygon = Ring;
		Lot.Edges.SetNum(Ring.Num());
		return Lot;
	}

	/** How many polygons a lawn over the whole lot keeps on Ground. */
	int32 LawnsKept(FAutomationTestBase& Test, const TArray<FVector2D>& Ring, const FDreamCityDressingGround& Ground)
	{
		FDreamCityGrammarIR Grammar;
		if (!CompileGrammar(Test, TEXT("grammar Lawns\n{\n    Lot -> poly(Material = \"/Game/M_Grass\")\n}\n"), TEXT("Lawns"), Grammar))
		{
			return INDEX_NONE;
		}
		const FDreamCityKit Kit;
		const FDreamCityLayout Layout;
		const FDreamCityFittedGround Fitted(Layout);
		const FDreamCityDressedStreet Dressed = DreamCity::DressGround(Layout, Fitted, LotOn(Ring), Ground, INDEX_NONE, false, EDreamCityDressingSource::Yard, Grammar, Kit);
		return Dressed.Output.Polygons.Num();
	}

	FVector2D MeanOf(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point / Ring.Num();
		}
		return Sum;
	}

	bool InRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityConcaveGroundTest, "DreamCity.City.Parks.AConcavePolygonIsKeptOnItsGroundByAPointInsideIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityConcaveGroundTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityConcaveGroundTests;

	// A back yard 8 m wide and 2 m deep behind a house, a door's landing 1.5 m wide and 1.5 m deep taken out of its middle: a U,
	// the mean of its points on the landing.
	const TArray<FVector2D> U = { FVector2D(0, 0), FVector2D(800, 0), FVector2D(800, 200), FVector2D(475, 200), FVector2D(475, 50), FVector2D(325, 50),
		FVector2D(325, 200), FVector2D(0, 200) };
	TestFalse(TEXT("the mean of the U's points lies off it"), InRing(MeanOf(U), U));
	FDreamCityDressingGround UGround;
	UGround.Rings.Add(U);
	TestEqual(TEXT("a lawn over the U is kept"), LawnsKept(*this, U, UGround), 1);

	// A corner yard, an L: 10 m one way and 1 m wide, then 1 m wide and 10 m the other way, its corner's points many on the
	// short leg's end.
	const TArray<FVector2D> L = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 100), FVector2D(100, 100), FVector2D(100, 1000), FVector2D(0, 1000) };
	TestFalse(TEXT("the mean of the L's points lies off it"), InRing(MeanOf(L), L));
	FDreamCityDressingGround LGround;
	LGround.Rings.Add(L);
	TestEqual(TEXT("a lawn over the L is kept"), LawnsKept(*this, L, LGround), 1);

	// A lawn over a lot whose ground has a hole in it where its pole is: off its ground there, left out.
	const TArray<FVector2D> Square = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 1000), FVector2D(0, 1000) };
	FDreamCityDressingGround Holed;
	Holed.Rings.Add(Square);
	Holed.Holes.Add({ FVector2D(200, 200), FVector2D(800, 200), FVector2D(800, 800), FVector2D(200, 800) });
	TestEqual(TEXT("a lawn over a hole in its ground is left out"), LawnsKept(*this, Square, Holed), 0);

	// A ground of the U's ring, the lawn the U's: the same every time.
	int32 Again = 0;
	for (int32 Time = 0; Time < 3; ++Time)
	{
		Again += LawnsKept(*this, U, UGround);
	}
	TestEqual(TEXT("and so every time"), Again, 3);
	return true;
}

#endif
