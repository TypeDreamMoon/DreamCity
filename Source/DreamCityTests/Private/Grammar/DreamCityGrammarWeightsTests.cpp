// Copyright DreamMoon. All Rights Reserved.

// A weighted choice in a grammar (Grammar.md, Weighted successors): over many scopes -- the cells of a split, lot after lot --
// each successor as often as its weight says, the first cell of every lot as well as the rest; and the streams of
// neighbouring scopes' paths drawing independently of each other.

#include "DreamCityRandom.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrammarWeightsTests
{
	/** The TokyoDay park's spots (TokyoDayOpen.dcg): 6 m cells of a split, each one thing by weight, or nothing. */
	const TCHAR* const Source = TEXT(R"DCG(
grammar Spots
{
    Lot -> split(X) "[Strip]*"
    Strip(Size = 6m, Scalable) -> split(Y) "[Spot]*"
    Spot(Size = 6m, Scalable) -> { Tree: 5, Hedge: 3, Bench: 3, Column: 1, Boxes: 0.6, nil: 1 }
    Tree   -> poly(Material = "tree")
    Hedge  -> poly(Material = "hedge")
    Bench  -> poly(Material = "bench")
    Column -> poly(Material = "column")
    Boxes  -> poly(Material = "boxes")
}
)DCG");

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrammarWeightsTest, "DreamCity.Grammar.Weights.EachSuccessorAsOftenAsItsWeightSays",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityGrammarWeightsTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCityTests::Grammar;
		FDreamCityGrammarIR Grammar;
		if (!CompileGrammar(*this, Source, TEXT("Spots"), Grammar))
		{
			return false;
		}
		const FDreamCityKit Kit;
		// 300 parks of 36 by 18 m: 6 by 3 spots each, as TokyoDay's are.
		const TPair<const TCHAR*, double> Weights[] = { { TEXT("tree"), 5.0 }, { TEXT("hedge"), 3.0 }, { TEXT("bench"), 3.0 }, { TEXT("column"), 1.0 }, { TEXT("boxes"), 0.6 } };
		constexpr double Total = 5.0 + 3.0 + 3.0 + 1.0 + 0.6 + 1.0;
		TMap<FName, int32> Counts;
		TMap<FName, int32> FirstCounts;
		int32 Spots = 0;
		int32 Lots = 0;
		int32 AllAlike = 0;
		int32 Pairs = 0;
		int32 Alike = 0;
		for (int32 Park = 0; Park < 300; ++Park)
		{
			const FDreamCityLot Lot = MakeRectLot(FString::Printf(TEXT("Park%d"), Park), FVector2D(Park * 100.0 * 100.0, 0.0), 0.0, 3600.0, 1800.0, 0.0);
			const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Grammar, Kit);
			TMap<FName, int32> Here;
			// What each spot of the park is, by its strip and its place along it: nothing where it laid nothing.
			TMap<FIntPoint, FName> Grid;
			for (const FDreamCityGrammarPolygon& Polygon : Out.Polygons)
			{
				int32 Strip = INDEX_NONE;
				int32 Spot = INDEX_NONE;
				const int32 AtStrip = Polygon.Path.Find(TEXT("/Strip["));
				const int32 AtSpot = Polygon.Path.Find(TEXT("/Spot["));
				if (AtStrip != INDEX_NONE && AtSpot != INDEX_NONE)
				{
					Strip = FCString::Atoi(*Polygon.Path.Mid(AtStrip + 7));
					Spot = FCString::Atoi(*Polygon.Path.Mid(AtSpot + 6));
					Grid.Add(FIntPoint(Strip, Spot), Polygon.Material);
				}
				++Counts.FindOrAdd(Polygon.Material);
				++Here.FindOrAdd(Polygon.Material);
				// The first cell of the lot, its first strip's first spot.
				if (Polygon.Path.Contains(TEXT("/Strip[0]/Spot[0]/")))
				{
					++FirstCounts.FindOrAdd(Polygon.Material);
				}
			}
			// Each spot against the next along its strip, and against the one beside it in the next strip.
			for (int32 Strip = 0; Strip < 6; ++Strip)
			{
				for (int32 Spot = 0; Spot < 3; ++Spot)
				{
					const FName Here0 = Grid.FindRef(FIntPoint(Strip, Spot));
					for (const FIntPoint Next : { FIntPoint(Strip, Spot + 1), FIntPoint(Strip + 1, Spot) })
					{
						if (Next.X < 6 && Next.Y < 3)
						{
							++Pairs;
							Alike += Grid.FindRef(Next) == Here0 ? 1 : 0;
						}
					}
				}
			}
			Spots += 18;
			++Lots;
			// Every spot of a park the same thing: so alike as the stream of a park's spots would make them were they one.
			AllAlike += Here.Num() == 1 && Here.begin()->Value == 18 ? 1 : 0;
		}
		int32 Wrong = 0;
		for (const TPair<const TCHAR*, double>& Each : Weights)
		{
			const double Expected = Each.Value / Total;
			const double Share = static_cast<double>(Counts.FindRef(Each.Key)) / Spots;
			const double FirstShare = static_cast<double>(FirstCounts.FindRef(Each.Key)) / Lots;
			// Five standard errors of a share of so many draws.
			const double Allowed = 5.0 * FMath::Sqrt(Expected * (1.0 - Expected) / Spots);
			const double FirstAllowed = 5.0 * FMath::Sqrt(Expected * (1.0 - Expected) / Lots);
			if (FMath::Abs(Share - Expected) > Allowed || FMath::Abs(FirstShare - Expected) > FirstAllowed)
			{
				++Wrong;
				AddError(FString::Printf(TEXT("%s: %.3f of the spots and %.3f of the first spots, not %.3f"), Each.Key, Share, FirstShare, Expected));
			}
			else
			{
				AddInfo(FString::Printf(TEXT("%s: %.3f of %d spots, %.3f of the first spots (%.3f by weight)"), Each.Key, Share, Spots, FirstShare, Expected));
			}
		}
		TestEqual(TEXT("each as often as its weight says, the first spot of each park too"), Wrong, 0);
		// Two neighbours alike as often as any two draws are: the sum of each share's square.
		double Chance = 0.0;
		for (const TPair<const TCHAR*, double>& Each : Weights)
		{
			Chance += FMath::Square(Each.Value / Total);
		}
		Chance += FMath::Square(1.0 / Total);
		const double AlikeShare = static_cast<double>(Alike) / Pairs;
		TestTrue(FString::Printf(TEXT("neighbouring spots alike %.3f of %d pairs, as chance has it %.3f"), AlikeShare, Pairs, Chance),
			FMath::Abs(AlikeShare - Chance) <= 5.0 * FMath::Sqrt(Chance * (1.0 - Chance) / Pairs));
		TestEqual(TEXT("no park all one thing"), AllAlike, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScopeStreamsTest, "DreamCity.Grammar.Weights.NeighbouringScopesDrawApart",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityScopeStreamsTest::RunTest(const FString& Parameters)
	{
		// The first draw of the streams of a split's cells, path after path: as evenly spread as draws are, and each next to
		// its neighbour's no more alike than chance.
		constexpr int32 Buckets = 10;
		int32 Counts[Buckets] = {};
		double Before = -1.0;
		double Product = 0.0;
		double Sum = 0.0;
		double Squares = 0.0;
		int32 Pairs = 0;
		constexpr int32 Paths = 20000;
		const uint64 Building = DreamCity::SeedFor(DreamCity::SeedRoot(FDreamCityId(EDreamCityIdKind::City, 7), 1337), FDreamCityId(EDreamCityIdKind::Lot, 42));
		for (int32 Index = 0; Index < Paths; ++Index)
		{
			FDreamCityRandom Stream(DreamCity::SeedFor(Building, FString::Printf(TEXT("Lot/Field/Strip[%d]/Spot[%d]"), Index / 50, Index % 50)));
			const double Draw = Stream.Fraction();
			++Counts[FMath::Clamp(FMath::FloorToInt32(Draw * Buckets), 0, Buckets - 1)];
			Sum += Draw;
			Squares += Draw * Draw;
			if (Before >= 0.0)
			{
				Product += Draw * Before;
				++Pairs;
			}
			Before = Draw;
		}
		int32 Uneven = 0;
		for (const int32 Count : Counts)
		{
			// Five standard errors of a tenth of so many draws.
			Uneven += FMath::Abs(Count - Paths / Buckets) > 5.0 * FMath::Sqrt(Paths * 0.1 * 0.9) ? 1 : 0;
		}
		TestEqual(TEXT("first draws spread evenly"), Uneven, 0);
		const double Mean = Sum / Paths;
		const double Variance = Squares / Paths - Mean * Mean;
		const double Correlation = (Product / Pairs - Mean * Mean) / Variance;
		TestTrue(FString::Printf(TEXT("a neighbour's first draw no more alike than chance (%.4f)"), Correlation), FMath::Abs(Correlation) < 5.0 / FMath::Sqrt(static_cast<double>(Pairs)));
		return true;
	}
}

#endif
