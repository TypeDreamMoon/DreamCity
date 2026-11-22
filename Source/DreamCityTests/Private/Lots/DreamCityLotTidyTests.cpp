// Copyright DreamMoon. All Rights Reserved.

// Tidying lots that tile a block, on hand-made rings: a lot too thin to build on joins the lot beside it, a step or a
// hook between two lots is folded away for both, a boundary that ends a street's edge stays, and the tip of a sharp
// corner is cut off. The lots go on tiling the land they tiled.

#include "Algo/Reverse.h"
#include "DreamCityFootprint.h"
#include "DreamCityLotTidy.h"
#include "Fixtures/DreamCityLotQuality.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotTidyTests
{
	using namespace DreamCityTests;

	using DreamCityLotTidy::FLot;
	using DreamCityLotTidy::FRules;

	FLot MakeLot(const TCHAR* Name, TArray<FVector2D> Ring, const int32 Street = INDEX_NONE)
	{
		FLot Lot;
		Lot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(Name).Build();
		Lot.Ring = MoveTemp(Ring);
		Lot.Street = Street;
		return Lot;
	}

	/** A rectangle from its corners, metres. */
	TArray<FVector2D> Rectangle(const double X0, const double Y0, const double X1, const double Y1)
	{
		return { FVector2D(X0, Y0) * 100.0, FVector2D(X1, Y0) * 100.0, FVector2D(X1, Y1) * 100.0, FVector2D(X0, Y1) * 100.0 };
	}

	TArray<FDreamCityLot> Standing(const TArray<FLot>& Lots)
	{
		TArray<FDreamCityLot> Out;
		for (const FLot& Lot : Lots)
		{
			if (!Lot.bGone)
			{
				FDreamCityLot& Item = Out.AddDefaulted_GetRef();
				Item.Id = Lot.Id;
				Item.Polygon = Lot.Ring;
			}
		}
		return Out;
	}

	bool HasCorner(const FLot& Lot, const FVector2D& Corner)
	{
		return Lot.Ring.ContainsByPredicate([&Corner](const FVector2D& Point) { return FVector2D::Distance(Point, Corner) < 0.5; });
	}

	FRules OnlyNotch(const double Notch)
	{
		FRules Rules;
		Rules.Notch = Notch;
		return Rules;
	}

	const auto NoStreet = [](const FVector2D&, const FVector2D&) { return false; };
	const auto EveryEdgeIsStreet = [](const FVector2D&, const FVector2D&) { return true; };
}

namespace DreamCityLotTidyTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyStepTest, "DreamCity.Lots.Tidy.AStepBetweenTwoLotsIsFoldedAwayForBoth",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyStepTest::RunTest(const FString& Parameters)
{
	// Two lots side by side whose boundary jogs 1.5 m half way up, from the street along the bottom to the open ground at
	// the top.
	const auto Make = [](const double Jog)
	{
		TArray<FLot> Lots;
		Lots.Add(MakeLot(TEXT("A"), { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 1000), FVector2D(1000 + Jog, 1000), FVector2D(1000 + Jog, 2000), FVector2D(0, 2000) }));
		Lots.Add(MakeLot(TEXT("B"), { FVector2D(1000, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(1000 + Jog, 2000), FVector2D(1000 + Jog, 1000), FVector2D(1000, 1000) }));
		return Lots;
	};

	TArray<FLot> Lots = Make(150.0);
	const double Area = RingArea(Lots[0].Ring) + RingArea(Lots[1].Ring);
	TestTrue(TEXT("a step under the notch size is folded"), DreamCityLotTidy::Regularise(Lots, OnlyNotch(200.0), NoStreet));
	TestEqual(TEXT("the first lot is a plain quadrilateral again"), Lots[0].Ring.Num(), 4);
	TestEqual(TEXT("and so is the second"), Lots[1].Ring.Num(), 4);
	TestTrue(TEXT("they meet along one straight edge, the same for both"), HasCorner(Lots[0], FVector2D(1150, 2000)) && HasCorner(Lots[1], FVector2D(1150, 2000))
		&& HasCorner(Lots[0], FVector2D(1000, 0)) && HasCorner(Lots[1], FVector2D(1000, 0)));
	TestEqual(TEXT("no land is lost between them"), RingArea(Lots[0].Ring) + RingArea(Lots[1].Ring), Area, 1.0);
	const FCoverage Coverage = CoverageOf(Standing(Lots), 50.0);
	TestEqual(TEXT("they do not overlap"), Coverage.Overlapped, 0);
	TestEqual(TEXT("and leave no gap"), Coverage.Bare, 0);

	// A step as deep as 5 m is a real boundary.
	TArray<FLot> Deep = Make(500.0);
	TestFalse(TEXT("a step bigger than the notch size stays"), DreamCityLotTidy::Regularise(Deep, OnlyNotch(200.0), NoStreet));
	TestEqual(TEXT("with all its corners"), Deep[0].Ring.Num() + Deep[1].Ring.Num(), 12);

	// With the notch size 0, nothing is folded.
	TArray<FLot> Off = Make(150.0);
	TestFalse(TEXT("with the notch size 0 nothing is folded"), DreamCityLotTidy::Regularise(Off, OnlyNotch(0.0), NoStreet));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyWideEnoughTest, "DreamCity.Lots.Tidy.ALotGivesUpABulgeWhenWhatIsLeftIsWideEnough",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyWideEnoughTest::RunTest(const FString& Parameters)
{
	// A lot 5 m wide and 20 m deep with a bulge 0.8 m out on to the open ground beside it, 1.5 m long, 8 m up: its walls are
	// notches, and only the lot can give the land up -- open ground takes it, never gives. 5 m is less than 4.5 m and the
	// bulge's 0.8 m, yet the lot without the bulge is the plain strip it is, 5 m wide: it gives the bulge up.
	const auto Make = []()
	{
		TArray<FLot> Lots;
		Lots.Add(MakeLot(TEXT("Strip"), { FVector2D(0, 0), FVector2D(500, 0), FVector2D(500, 800), FVector2D(580, 800), FVector2D(580, 950), FVector2D(500, 950),
			FVector2D(500, 2000), FVector2D(0, 2000) }));
		return Lots;
	};
	FRules Rules = OnlyNotch(200.0);
	Rules.MinWidth = 450.0;
	TArray<FLot> Lots = Make();
	TestTrue(TEXT("the lot has notches as cut"), HasNotch(Standing(Lots)[0], 200.0));
	TestTrue(TEXT("the bulge is folded"), DreamCityLotTidy::Regularise(Lots, Rules, NoStreet));
	TestEqual(TEXT("the strip is a plain rectangle"), Lots[0].Ring.Num(), 4);
	TestEqual(TEXT("as wide as it was"), DreamCity::FootprintWidth(Lots[0].Ring), 500.0, 1.0);
	TestEqual(TEXT("its land the strip's"), RingArea(Lots[0].Ring), 500.0 * 2000.0, 1.0);

	// Asked to keep 5.2 m, the strip is too thin to give anything up, and keeps its bulge.
	TArray<FLot> Narrow = Make();
	Rules.MinWidth = 520.0;
	TestFalse(TEXT("a lot under MinWidth gives no land"), DreamCityLotTidy::Regularise(Narrow, Rules, NoStreet));
	TestEqual(TEXT("and keeps every corner"), Narrow[0].Ring.Num(), 8);

	// A lot 10 m by 4.9 m, the lot beside it hooked over its top 1.9 m: cut from corner to corner, the lot's square corner
	// would go 1.77 m deep and leave it 4.9 m wide -- but it is no notch of the lot's, only of the hook's, and a square corner
	// the lot keeps.
	TArray<FLot> Corner;
	Corner.Add(MakeLot(TEXT("Square"), { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 490), FVector2D(810, 490), FVector2D(0, 490) }));
	Corner.Add(MakeLot(TEXT("Hooked"), { FVector2D(1000, 0), FVector2D(2000, 0), FVector2D(2000, 560), FVector2D(810, 560), FVector2D(810, 490), FVector2D(1000, 490) }));
	Rules.MinWidth = 400.0;
	DreamCityLotTidy::Regularise(Corner, Rules, NoStreet);
	TestTrue(TEXT("the lot keeps its square corner"), HasCorner(Corner[0], FVector2D(1000, 490)) && HasCorner(Corner[0], FVector2D(1000, 0)));
	TestEqual(TEXT("and its land"), RingArea(Corner[0].Ring), 1000.0 * 490.0, 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyHookTest, "DreamCity.Lots.Tidy.AHookWhereTwoLotsMeetTheStreetIsFoldedForBoth",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyHookTest::RunTest(const FString& Parameters)
{
	// Two lots cut from a city as laid out: where they meet at the street the boundary hooks 1.1 m before it runs on, and
	// folding it away must change both lots, not one.
	TArray<FLot> Lots;
	Lots.Add(MakeLot(TEXT("A"), { FVector2D(-97047.8, -13625.8), FVector2D(-96992.4, -13607.0), FVector2D(-96781.5, -13202.5), FVector2D(-97779.8, -12715.6),
		FVector2D(-97928.7, -13042.2), FVector2D(-97986.1, -13168.2), FVector2D(-97727.0, -13294.6) }));
	Lots.Add(MakeLot(TEXT("B"), { FVector2D(-98404.4, -14087.2), FVector2D(-97551.6, -13797.1), FVector2D(-97727.0, -13294.6), FVector2D(-97986.1, -13168.2),
		FVector2D(-97928.7, -13042.2), FVector2D(-98586.4, -13265.8) }));
	const double Area = RingArea(Lots[0].Ring) + RingArea(Lots[1].Ring);
	TestTrue(TEXT("the hook is folded"), DreamCityLotTidy::Regularise(Lots, OnlyNotch(200.0), EveryEdgeIsStreet));
	const FVector2D Hook(-97986.1, -13168.2);
	TestFalse(TEXT("the first lot lost its corner at the hook"), HasCorner(Lots[0], Hook));
	TestFalse(TEXT("so did the second"), HasCorner(Lots[1], Hook));
	TestEqual(TEXT("no land is lost between them"), RingArea(Lots[0].Ring) + RingArea(Lots[1].Ring), Area, 1.0);
	TestEqual(TEXT("they do not overlap"), CoverageOf(Standing(Lots), 40.0).Overlapped, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyStreetTest, "DreamCity.Lots.Tidy.WhatLiesAlongAStreetOrAgainstOpenGroundIsOnlyEverCut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyStreetTest::RunTest(const FString& Parameters)
{
	// One lot with a 1 m step in its top edge, a bump up.
	const auto Stepped = []()
	{
		TArray<FLot> Lots;
		Lots.Add(MakeLot(TEXT("A"), { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(1400, 2000), FVector2D(1400, 2100), FVector2D(600, 2100),
			FVector2D(600, 2000), FVector2D(0, 2000) }));
		return Lots;
	};
	TArray<FLot> Bump = Stepped();
	TestTrue(TEXT("a bump on an edge against open ground is cut"), DreamCityLotTidy::Regularise(Bump, OnlyNotch(200.0), NoStreet));
	// The two corners left on the straight edge are no corners, and cleaned away.
	TestEqual(TEXT("it is a rectangle again"), Bump[0].Ring.Num(), 4);
	TestEqual(TEXT("with the bump's land gone"), RingArea(Bump[0].Ring), 2000.0 * 2000.0, 1.0);

	TArray<FLot> Street = Stepped();
	TestFalse(TEXT("an edge along a street is left as it is"), DreamCityLotTidy::Regularise(Street, OnlyNotch(200.0), EveryEdgeIsStreet));
	TestEqual(TEXT("with all its corners"), Street[0].Ring.Num(), 8);

	// A bay of the same size in the same edge: the land there is not the lot's to take, however small.
	TArray<FLot> Bay;
	Bay.Add(MakeLot(TEXT("A"), { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(1400, 2000), FVector2D(1400, 1900), FVector2D(600, 1900),
		FVector2D(600, 2000), FVector2D(0, 2000) }));
	const double BayArea = RingArea(Bay[0].Ring);
	DreamCityLotTidy::Regularise(Bay, OnlyNotch(200.0), NoStreet);
	TestTrue(TEXT("a bay against open ground is never filled"), RingArea(Bay[0].Ring) <= BayArea + 0.5);
	TestTrue(TEXT("and its bottom stays where it was"), HasCorner(Bay[0], FVector2D(1400, 1900)) && HasCorner(Bay[0], FVector2D(600, 1900)));

	// A lot that is left as it is, and the boundary it shares, never move.
	TArray<FLot> Frozen;
	Frozen.Add(MakeLot(TEXT("A"), { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 1000), FVector2D(1150, 1000), FVector2D(1150, 2000), FVector2D(0, 2000) }));
	Frozen.Add(MakeLot(TEXT("B"), { FVector2D(1000, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(1150, 2000), FVector2D(1150, 1000), FVector2D(1000, 1000) }));
	Frozen[1].bFrozen = true;
	TestFalse(TEXT("a frozen lot keeps the boundary it has"), DreamCityLotTidy::Regularise(Frozen, OnlyNotch(200.0), NoStreet));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidySliverTest, "DreamCity.Lots.Tidy.ASliverJoinsTheLotItSharesTheMostWith",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidySliverTest::RunTest(const FString& Parameters)
{
	FRules Rules;
	Rules.MinWidth = 400.0;

	// A strip 2 m wide between a lot that shares all 20 m of its side and a lot that shares 12.
	const auto Make = [](const int32 SliverStreet, const int32 FirstStreet, const int32 SecondStreet)
	{
		TArray<FLot> Lots;
		Lots.Add(MakeLot(TEXT("First"), Rectangle(0, 0, 10, 20), FirstStreet));
		Lots.Add(MakeLot(TEXT("Sliver"), Rectangle(10, 0, 12, 20), SliverStreet));
		Lots.Add(MakeLot(TEXT("Second"), Rectangle(12, 0, 22, 12), SecondStreet));
		return Lots;
	};

	TArray<FLot> Lots = Make(INDEX_NONE, INDEX_NONE, INDEX_NONE);
	const double Area = RingArea(Lots[0].Ring) + RingArea(Lots[1].Ring);
	TestTrue(TEXT("the sliver is joined"), DreamCityLotTidy::JoinSlivers(Lots, Rules));
	TestTrue(TEXT("it is gone"), Lots[1].bGone);
	TestFalse(TEXT("the lot it shares most with stays"), Lots[0].bGone);
	TestEqual(TEXT("and has its land"), RingArea(Lots[0].Ring), Area, 1.0);
	// Its far side has a corner where the other lot along it ends: the neighbour across changes there.
	TestEqual(TEXT("as a rectangle 12 m wide"), Lots[0].Ring.Num(), 5);
	TestEqual(TEXT("the other lot is as it was"), RingArea(Lots[2].Ring), 1000.0 * 1200.0, 1.0);
	TestEqual(TEXT("they do not overlap"), CoverageOf(Standing(Lots), 50.0).Overlapped, 0);

	// Of lots it is wide enough with, one on its own street comes first.
	TArray<FLot> Street = Make(7, 3, 7);
	TestTrue(TEXT("the sliver is joined again"), DreamCityLotTidy::JoinSlivers(Street, Rules));
	TestTrue(TEXT("the lot on its own street takes it"), Street[1].bGone && !Street[2].bGone && FMath::IsNearlyEqual(RingArea(Street[2].Ring), 1000.0 * 1200.0 + 200.0 * 2000.0, 1.0));
	TestEqual(TEXT("the other is as it was"), RingArea(Street[0].Ring), 1000.0 * 2000.0, 1.0);

	// Strips that stay thin together are given up to open ground.
	TArray<FLot> Strips;
	Strips.Add(MakeLot(TEXT("One"), Rectangle(0, 0, 1.5, 20)));
	Strips.Add(MakeLot(TEXT("Two"), Rectangle(1.5, 0, 3, 20)));
	TestTrue(TEXT("thin strips are tidied"), DreamCityLotTidy::JoinSlivers(Strips, Rules));
	TestTrue(TEXT("all of them given up when no two are wide enough"), Strips[0].bGone && Strips[1].bGone);

	// A lot that is wide enough is left alone, and so is one that is left as it is.
	TArray<FLot> Wide;
	Wide.Add(MakeLot(TEXT("Wide"), Rectangle(0, 0, 4.5, 20)));
	Wide.Add(MakeLot(TEXT("Pole"), Rectangle(4.5, 0, 6, 20)));
	Wide[1].bFrozen = true;
	TestFalse(TEXT("a lot that is wide enough, and one that is frozen, stay"), DreamCityLotTidy::JoinSlivers(Wide, Rules));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidySpikeTest, "DreamCity.Lots.Tidy.TheTipOfASharpCornerIsCutOff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidySpikeTest::RunTest(const FString& Parameters)
{
	FRules Rules;
	Rules.MinCorner = 30.0;

	// A wedge with a 20 degree tip, 30 m long.
	const double Reach = 3000.0;
	const double Half = FMath::DegreesToRadians(10.0);
	TArray<FLot> Lots;
	Lots.Add(MakeLot(TEXT("Wedge"), { FVector2D(0, 0), FVector2D(Reach * FMath::Cos(Half), -Reach * FMath::Sin(Half)), FVector2D(Reach * FMath::Cos(Half), Reach * FMath::Sin(Half)) }));
	const double Before = RingArea(Lots[0].Ring);
	TestEqual(TEXT("the wedge's tip is sharp"), DreamCity::SharpestCorner(Lots[0].Ring), 20.0, 0.01);
	TestTrue(TEXT("its tip is trimmed"), DreamCityLotTidy::TrimSpikes(Lots, Rules));
	TestEqual(TEXT("to a quadrilateral"), Lots[0].Ring.Num(), 4);
	TestTrue(FString::Printf(TEXT("no corner is under 30 degrees (%.1f)"), DreamCity::SharpestCorner(Lots[0].Ring)), DreamCity::SharpestCorner(Lots[0].Ring) >= 30.0);
	const double After = RingArea(Lots[0].Ring);
	TestTrue(FString::Printf(TEXT("a little land goes (%.1f of %.1f m2)"), After / 1.0e4, Before / 1.0e4), After < Before && After > Before * 0.95);

	// A corner that is not sharp is left alone, and with MinCorner 0 so is a wedge.
	TArray<FLot> Square;
	Square.Add(MakeLot(TEXT("Square"), Rectangle(0, 0, 10, 10)));
	TestFalse(TEXT("a square has no spike"), DreamCityLotTidy::TrimSpikes(Square, Rules));
	TArray<FLot> Off;
	Off.Add(MakeLot(TEXT("Wedge"), { FVector2D(0, 0), FVector2D(Reach * FMath::Cos(Half), -Reach * FMath::Sin(Half)), FVector2D(Reach * FMath::Cos(Half), Reach * FMath::Sin(Half)) }));
	TestFalse(TEXT("with the corner size 0 nothing is trimmed"), DreamCityLotTidy::TrimSpikes(Off, FRules()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyTrimStepTest, "DreamCity.Lots.Tidy.TheStepACutAcrossATipLeavesIsFoldedAway",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyTrimStepTest::RunTest(const FString& Parameters)
{
	FRules Rules;
	Rules.MinWidth = 400.0;
	Rules.Notch = 200.0;
	Rules.MinCorner = 30.0;

	// A lot with a 20 degree tip at the origin: along the x axis on one side, and on the other 6.2 m up a boundary it shares
	// with the lot beside it, which turns there and runs straight up. Nothing in either is under the notch size; the boundary's
	// bend at the turn is 3.5 m off the line from the tip to the top -- no step to fold. The cut across the tip, 2 m wide, meets
	// the shared boundary 5.76 m up: what is left of it is a wall 0.44 m long that turns at once, a notch the cut made, and is
	// folded away for both lots.
	const FVector2D Turn = FVector2D(FMath::Cos(FMath::DegreesToRadians(20.0)), FMath::Sin(FMath::DegreesToRadians(20.0))) * 620.0;
	const FVector2D Top(Turn.X, 800.0);
	TArray<FLot> Lots;
	Lots.Add(MakeLot(TEXT("Tip"), { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1200, 800), Top, Turn }));
	Lots.Add(MakeLot(TEXT("Beside"), { FVector2D(0, 0), Turn, Top, FVector2D(0, 800) }));
	TestFalse(TEXT("neither lot has a notch as cut"), HasNotch(Standing(Lots)[0], 200.0) || HasNotch(Standing(Lots)[1], 200.0));

	TestTrue(TEXT("the lots are tidied"), DreamCityLotTidy::Tidy(Lots, Rules, NoStreet));
	const TArray<FDreamCityLot> Tidied = Standing(Lots);
	TestEqual(TEXT("both stand"), Tidied.Num(), 2);
	TestTrue(FString::Printf(TEXT("the tip is cut off (%.1f degrees)"), DreamCity::SharpestCorner(Lots[0].Ring)), DreamCity::SharpestCorner(Lots[0].Ring) >= 30.0);
	TestFalse(TEXT("the wall the cut left is folded away"), Tidied.Num() == 2 && (HasNotch(Tidied[0], 200.0) || HasNotch(Tidied[1], 200.0)));
	TestFalse(TEXT("for both: the boundary no longer turns where it did"), HasCorner(Lots[0], Turn) || HasCorner(Lots[1], Turn));
	TestTrue(TEXT("they still meet from the cut up to the top"), HasCorner(Lots[0], Top) && HasCorner(Lots[1], Top));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyTipBetweenLotsTest, "DreamCity.Lots.Tidy.ATipCutOffBetweenTwoLotsGoesToTheOneSharingTheMostOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyTipBetweenLotsTest::RunTest(const FString& Parameters)
{
	FRules Rules;
	Rules.MinCorner = 20.0;

	// An old town's three lots as a block was cut into them: the one behind, fronting the street to the south, runs a
	// spike 9 m up between the other two to the street to the north (y = -1100), where it ends in a point -- a tip of 6
	// degrees, whose edges the two lots either side share, the west one the longer.
	const auto Ccw = [](TArray<FVector2D> Ring)
	{
		double Twice = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		if (Twice < 0)
		{
			Algo::Reverse(Ring);
		}
		return Ring;
	};
	const FVector2D Tip(-2494, -1100);
	const FVector2D WestFoot(-2505, -2011);
	const FVector2D EastFoot(-2428, -1779);
	TArray<FLot> Lots;
	Lots.Add(MakeLot(TEXT("West"), Ccw({ FVector2D(-3273, -2399), FVector2D(-2697, -2591), WestFoot, Tip, FVector2D(-3446, -1100) })));
	Lots.Add(MakeLot(TEXT("Behind"), Ccw({ FVector2D(-2697, -2591), FVector2D(-1906, -2855), FVector2D(-1787, -2499), FVector2D(-1635, -2043), EastFoot, Tip, WestFoot })));
	Lots.Add(MakeLot(TEXT("East"), Ccw({ FVector2D(-1514, -1100), Tip, EastFoot, FVector2D(-1635, -2043), FVector2D(-1787, -2499), FVector2D(-1554, -2499), FVector2D(-1538, -1969) })));
	TArray<double> Before;
	for (const FLot& Lot : Lots)
	{
		Before.Add(RingArea(Lot.Ring));
	}
	const double Wedge = FMath::Abs(FVector2D::CrossProduct(WestFoot - Tip, EastFoot - Tip)) * 0.5;
	TestTrue(FString::Printf(TEXT("the spike's tip is sharp (%.1f degrees)"), DreamCity::SharpestCorner(Lots[1].Ring)), DreamCity::SharpestCorner(Lots[1].Ring) < Rules.MinCorner);

	TestTrue(TEXT("its tip is trimmed"), DreamCityLotTidy::TrimSpikes(Lots, Rules));
	TArray<double> After;
	for (const FLot& Lot : Lots)
	{
		After.Add(Lot.bGone ? 0.0 : RingArea(Lot.Ring));
	}
	TestFalse(TEXT("the lot behind no longer reaches the street"), HasCorner(Lots[1], Tip));
	TestEqual(TEXT("the lot behind gives up the spike"), After[1], Before[1] - Wedge, 1.0);
	TestEqual(TEXT("which the west lot, sharing the most of it, takes"), After[0], Before[0] + Wedge, 1.0);
	TestTrue(TEXT("up to where the three meet"), HasCorner(Lots[0], EastFoot));
	TestEqual(TEXT("the east lot is as it was"), After[2], Before[2], 1.0);
	TestEqual(TEXT("so the three still tile the land they tiled: none goes to open ground between them"), After[0] + After[1] + After[2], Before[0] + Before[1] + Before[2], 1.0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
