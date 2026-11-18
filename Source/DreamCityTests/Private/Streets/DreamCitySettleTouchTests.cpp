// Copyright DreamMoon. All Rights Reserved.

// What only touches the ground a zone keeps clear, or a walk, takes none of it: a piece flush with a zone's edge stands outside
// it, however its edge lies along the zone's and whichever way round either is written; one reaching a centimetre in or less
// does too, and one reaching farther stands in it. A walk's cross-section lying along a piece's edge -- a way ending where a
// bench begins -- is taken by none of it.

#include "Algo/Reverse.h"
#include "DreamCitySettle.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleTouchTests
{
	/** A box from Min to Max, counter-clockwise, or clockwise where Reverse. */
	TArray<FVector2D> Box(const FVector2D& Min, const FVector2D& Max, const bool bReverse = false)
	{
		TArray<FVector2D> Out = { Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y) };
		if (bReverse)
		{
			Algo::Reverse(Out);
		}
		return Out;
	}
}

using namespace DreamCitySettleTouchTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleTouchTest, "DreamCity.Settle.WhatOnlyTouchesAZoneOrAWalkTakesNoneOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleTouchTest::RunTest(const FString& Parameters)
{
	using DreamCity::SettleStandsIn;
	using DreamCity::SettleWalkTaken;
	// A zone a metre square, and pieces 70 by 60 cm along its right edge.
	for (const bool bReverseZone : { false, true })
	{
		const TArray<FVector2D> Zone = Box(FVector2D(0.0, 0.0), FVector2D(100.0, 100.0), bReverseZone);
		for (const bool bReverse : { false, true })
		{
			const FString Way = FString::Printf(TEXT("(zone %s, piece %s)"), bReverseZone ? TEXT("clockwise") : TEXT("counter-clockwise"), bReverse ? TEXT("clockwise") : TEXT("counter-clockwise"));
			TestFalse(TEXT("flush with its edge, outside it ") + Way, SettleStandsIn(Zone, Box(FVector2D(100.0, 20.0), FVector2D(170.0, 80.0), bReverse)));
			TestFalse(TEXT("a corner on its corner, outside it ") + Way, SettleStandsIn(Zone, Box(FVector2D(100.0, 100.0), FVector2D(170.0, 160.0), bReverse)));
			TestFalse(TEXT("half a centimetre in, only touching it ") + Way, SettleStandsIn(Zone, Box(FVector2D(99.5, 20.0), FVector2D(169.5, 80.0), bReverse)));
			TestTrue(TEXT("two centimetres in, in it ") + Way, SettleStandsIn(Zone, Box(FVector2D(98.0, 20.0), FVector2D(168.0, 80.0), bReverse)));
			TestTrue(TEXT("wholly inside it ") + Way, SettleStandsIn(Zone, Box(FVector2D(10.0, 10.0), FVector2D(80.0, 70.0), bReverse)));
			TestTrue(TEXT("over it all ") + Way, SettleStandsIn(Zone, Box(FVector2D(-10.0, -10.0), FVector2D(110.0, 110.0), bReverse)));
		}
	}
	// Flush to within what a sum of lengths leaves, either side of the edge: the same each time, not as the rounding falls.
	const TArray<FVector2D> Zone = Box(FVector2D(0.0, 0.0), FVector2D(0.1 + 0.2 + 99.7, 100.0));
	TestFalse(TEXT("flush to within rounding, outside it"), SettleStandsIn(Zone, Box(FVector2D(100.0 - 1e-9, 20.0), FVector2D(170.0, 80.0))));
	TestFalse(TEXT("and the other way"), SettleStandsIn(Zone, Box(FVector2D(100.0 + 1e-9, 20.0), FVector2D(170.0, 80.0))));
	// A point stands in it where it stands inside.
	const FVector2D Inside[] = { FVector2D(50.0, 50.0) };
	const FVector2D Outside[] = { FVector2D(150.0, 50.0) };
	TestTrue(TEXT("a point inside, in it"), SettleStandsIn(Zone, Inside));
	TestFalse(TEXT("a point outside, not"), SettleStandsIn(Zone, Outside));

	// A walk's cross-section 2 m across, at Y = 0; a bench 70 cm deep at its far end, 1.8 m long.
	const FVector2D A(0.0, 0.0);
	const FVector2D B(200.0, 0.0);
	TestEqual(TEXT("a bench beginning where the way stops: none of it taken"), SettleWalkTaken(A, B, Box(FVector2D(130.0, 0.0), FVector2D(200.0, 180.0))), 0.0);
	TestEqual(TEXT("and the other way round"), SettleWalkTaken(A, B, Box(FVector2D(130.0, 0.0), FVector2D(200.0, 180.0), true)), 0.0);
	TestEqual(TEXT("ending where the way begins"), SettleWalkTaken(A, B, Box(FVector2D(130.0, -180.0), FVector2D(200.0, 0.0))), 0.0);
	TestEqual(TEXT("half a centimetre over it"), SettleWalkTaken(A, B, Box(FVector2D(130.0, -0.5), FVector2D(200.0, 180.0))), 0.0);
	TestEqual(TEXT("two centimetres over it: what it stands on of it, less what only touches"), SettleWalkTaken(A, B, Box(FVector2D(130.0, -2.0), FVector2D(200.0, 180.0))), 68.0, 0.01);
	TestEqual(TEXT("across it, flush with its end: what it stands on of it"), SettleWalkTaken(A, B, Box(FVector2D(130.0, -90.0), FVector2D(200.0, 90.0))), 68.0, 0.01);
	TestEqual(TEXT("reaching a centimetre into its side: none"), SettleWalkTaken(A, B, Box(FVector2D(199.0, -90.0), FVector2D(260.0, 90.0))), 0.0);
	return true;
}

#endif
