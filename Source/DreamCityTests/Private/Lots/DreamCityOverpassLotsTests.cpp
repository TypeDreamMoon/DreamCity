// Copyright DreamMoon. All Rights Reserved.

// The ground under a raised road is kept open for its piers: its deck, sidewalks included, and three metres either side of
// it. Lots are cut as they would be and the open ground carved out of them, so they keep their identities.

#include "DreamCityLayout.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverpassCorridorTest, "DreamCity.Lots.Overpass.NoLotLiesUnderADeckAndTheOpenGroundIsAsWideAsItAndItsMargin",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverpassCorridorTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);

	// Ten metres of carriageway and a sidewalk of three on each side, 9 m up, across two blocks of the town.
	FDreamCityLayoutInput Raised = Input;
	Raised.Roads.Add(MakeRoad3D(TEXT("Viaduct"), { FVector(150, -20, 9), FVector(160, 220, 9) }, 10.0, 3.0, 1));
	const FDreamCityLayout After = RunLayout(*this, Raised);
	const FSurvival Survival = CompareLayouts(Before, After);

	TestTrue(FString::Printf(TEXT("the blocks are as they were (%s)"), *Survival.Blocks.Describe()), Survival.Blocks.Unchanged());
	TestTrue(FString::Printf(TEXT("and every lot has an identity it had (%s)"), *Survival.Lots.Describe()), Survival.Lots.Added.IsEmpty());

	// Deck 10 m wide and 3 m of sidewalk either side is 8 m from the centreline, and the margin makes it 11.
	double Nearest = TNumericLimits<double>::Max();
	int32 West = 0;
	int32 East = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		Nearest = FMath::Min(Nearest, ClosestApproachToDecks(After, Lot));
		FVector2D Centre = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Centre += Point / Lot.Polygon.Num();
		}
		(Centre.X < 155.0 * 100.0 ? West : East) += Centre.Y > 0 && Centre.Y < 200.0 * 100.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("no lot comes nearer the deck than the margin (%.1f cm)"), Nearest), Nearest > 295.0);
	TestTrue(FString::Printf(TEXT("and some come to it (%.1f cm)"), Nearest), Nearest < 310.0);
	TestTrue(FString::Printf(TEXT("lots stand on both sides (%d, %d)"), West, East), West > 5 && East > 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOverpassStreetTest, "DreamCity.Lots.Overpass.ARaisedRoadOverAStreetOrALowerOneTakesNothingFromTheLots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOverpassStreetTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const FDreamCityLayoutInput Input = TownInput();
	const FDreamCityLayout Before = RunLayout(*this, Input);

	// Along H1, over its carriageway and sidewalks, which are wider than its deck and the margin.
	FDreamCityLayoutInput Along = Input;
	Along.Roads.Add(MakeRoad3D(TEXT("Along"), { FVector(-20, 100, 12), FVector(320, 100, 12) }, 8.0, 0.0, 1));
	const FDreamCityLayout OverStreet = RunLayout(*this, Along);
	TestTrue(FString::Printf(TEXT("a raised road over a street changes no lot (%s)"), *CompareLayouts(Before, OverStreet).Lots.Describe()), CompareLayouts(Before, OverStreet).Lots.Unchanged());
	for (const FDreamCityLot& Lot : OverStreet.Lots)
	{
		const FDreamCityLot& Old = Before.Lots[Before.FindLot(Lot.Id)];
		TestTrue(TEXT("nor any footprint"), Lot.Polygon == Old.Polygon);
	}

	// A sunken road across a block, deep enough to be covered over: the land above it is the block's.
	FDreamCityLayoutInput Under = Input;
	Under.Roads.Add(MakeRoad3D(TEXT("Under"), { FVector(150, -20, -8), FVector(160, 220, -8) }, 10.0, 0.0, -1));
	const FDreamCityLayout Tunnelled = RunLayout(*this, Under);
	TestTrue(FString::Printf(TEXT("a tunnel takes nothing from the lots (%s)"), *CompareLayouts(Before, Tunnelled).Lots.Describe()), CompareLayouts(Before, Tunnelled).Lots.Unchanged());
	for (const FDreamCityLot& Lot : Tunnelled.Lots)
	{
		TestTrue(TEXT("and no footprint"), Lot.Polygon == Before.Lots[Before.FindLot(Lot.Id)].Polygon);
	}

	// Shallower, it is open to the sky between its walls, and takes the land it runs through as a raised road's piers do.
	FDreamCityLayoutInput Cutting = Input;
	Cutting.Roads.Add(MakeRoad3D(TEXT("Under"), { FVector(150, -20, -4), FVector(160, 220, -4) }, 10.0, 0.0, -1));
	const FDreamCityLayout Cut = RunLayout(*this, Cutting);
	int32 Over = 0;
	for (const FDreamCityLot& Lot : Cut.Lots)
	{
		for (const FVector2D& Point : Lot.Polygon)
		{
			// Within its half width and its walls of its middle, between the H roads it crosses.
			const double Middle = 15000.0 + (Point.Y + 2000.0) * (1000.0 / 24000.0);
			Over += FMath::Abs(Point.X - Middle) < 500.0 + DreamCity::TunnelWall - 1.0 && Point.Y > 1000.0 && Point.Y < 19000.0 ? 1 : 0;
		}
	}
	TestFalse(FString::Printf(TEXT("a cutting changes the lots it runs through (%s)"), *CompareLayouts(Before, Cut).Lots.Describe()), CompareLayouts(Before, Cut).Lots.Unchanged());
	TestEqual(TEXT("and no lot reaches into it"), Over, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
