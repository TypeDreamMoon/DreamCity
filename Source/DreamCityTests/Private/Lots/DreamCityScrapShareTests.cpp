// Copyright DreamMoon. All Rights Reserved.

// A scrap of land left among a block's lots that no lot can take whole and keep a shape a building fits is shared among the lots
// round it: each its own column of it, cut off along the two edges of the lot that leave its boundary with the scrap. Two streets
// a little more than two lots deep apart leave a strip between the backs of the two rows of lots facing them: no lot can take a
// strip as long as the block, but each can take the stretch of it behind itself.

#include "DreamCityLayout.h"
#include "DreamCityLots.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityScrapShareTests
{
	using namespace DreamCityTests;
}

namespace DreamCityScrapShareTests
{
	using namespace DreamCityTests;

	/** Each piece of open land with a lot across every edge: where it lies and how big. */
	TArray<FString> AmongLots(const FDreamCityLayout& Layout)
	{
		TArray<FString> Scraps;
		for (const FDreamCityOpenLand& Open : Layout.OpenLand)
		{
			if (Open.Edges.IsEmpty() || Open.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge)
			{
				return Edge.Category == EDreamCityEdgeCategory::Front || !Edge.Neighbor.IsValid();
			}))
			{
				continue;
			}
			double Twice = 0;
			FVector2D Middle = FVector2D::ZeroVector;
			for (int32 Index = 0; Index < Open.Ring.Num(); ++Index)
			{
				Twice += FVector2D::CrossProduct(Open.Ring[Index], Open.Ring[(Index + 1) % Open.Ring.Num()]);
				Middle += Open.Ring[Index] / Open.Ring.Num();
			}
			Scraps.Add(FString::Printf(TEXT("%.2f m2 about (%.0f, %.0f)"), FMath::Abs(Twice) * 0.5 / 1.0e4, Middle.X, Middle.Y));
		}
		return Scraps;
	}

	double AreaOf(const TArray<FVector2D>& Ring)
	{
		double Twice = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return FMath::Abs(Twice) * 0.5;
	}
}

namespace DreamCityScrapShareTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScrapShareStripTest, "DreamCity.Lots.AStripLeftBetweenTwoRowsOfLotsGoesToTheLotsBehindWhichItLies",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityScrapShareStripTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityScrapShareTests;
	// Four streets round a block 46 m long; the two long ones 45.5 m apart, so 31.5 m of land lies between them, 1.5 m more than
	// two lots 15 m deep. The short streets claim their land first -- their names make their parent edges the smaller -- so the
	// lots along them close the ends, and the rows along the long ones leave a strip between their backs with a lot across every
	// edge, 16 m long, too small to be a lot and too long for any one lot to take.
	TestTrue(TEXT("the short streets claim first"), ParentOf(TEXT("Short A")) < ParentOf(TEXT("Long A")) && ParentOf(TEXT("Short B")) < ParentOf(TEXT("Long A")));
	FDreamCityLayoutInput Input = TownInput();
	Input.City = TEXT("Strip");
	Input.Lots.MaxDepth = 1500.0;
	Input.Lots.MinArea = 50.0 * 1.0e4;
	Input.Roads.Reset();
	Input.Roads.Add(MakeRoad(TEXT("Long A"), { FVector2D(-30.0, 0.0), FVector2D(90.0, 0.0) }, 10.0, 2.0, false, 0, TEXT("Local")));
	Input.Roads.Add(MakeRoad(TEXT("Long B"), { FVector2D(-30.0, 45.5), FVector2D(90.0, 45.5) }, 10.0, 2.0, false, 0, TEXT("Local")));
	Input.Roads.Add(MakeRoad(TEXT("Short A"), { FVector2D(0.0, -30.0), FVector2D(0.0, 75.5) }, 10.0, 2.0, false, 0, TEXT("Local")));
	Input.Roads.Add(MakeRoad(TEXT("Short B"), { FVector2D(60.0, -30.0), FVector2D(60.0, 75.5) }, 10.0, 2.0, false, 0, TEXT("Local")));
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	if (!TestFalse(TEXT("the block is laid out"), Layout.HasErrors()) || !TestTrue(TEXT("and cut into lots"), Layout.Lots.Num() >= 6))
	{
		return false;
	}
	const TArray<FString> Scraps = AmongLots(Layout);
	TestTrue(FString::Printf(TEXT("no land is left among the lots (%s)"), Scraps.IsEmpty() ? TEXT("none") : *FString::Join(Scraps, TEXT("; "))), Scraps.IsEmpty());

	// What each lot took is the stretch behind it: every lot a rectangle still, near enough -- none reaching behind another.
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Lot.Polygon)
		{
			Box += Point;
		}
		const double Fill = AreaOf(Lot.Polygon) / FMath::Max(1.0, Box.GetArea());
		TestTrue(FString::Printf(TEXT("%s is still a rectangle, near enough (%.3f of its bounds)"), *Lot.Id.ToString(), Fill), Fill > 0.9);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
