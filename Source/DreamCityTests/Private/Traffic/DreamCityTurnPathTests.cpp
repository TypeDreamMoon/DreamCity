// Copyright DreamMoon. All Rights Reserved.

// The way a turn takes through a junction: on along the lane it leaves, round the widest arc that meets both ways, and on
// along the lane it joins -- leaving and joining each along its own way, and bending no tighter than the junction makes it.

#include "DreamCityTraffic.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnPathTest, "DreamCity.Traffic.Movements.ATurnRunsRoundTheWidestArcTheJunctionLeaves",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnPathTest::RunTest(const FString& Parameters)
{
	// A lane ending 6 m before a corner heading east, and one starting 6 m past it heading north.
	FDreamCityTraffic Traffic;
	FDreamCityLane& In = Traffic.Lanes.AddDefaulted_GetRef();
	In.Points = { FVector(-1000.0, 0.0, 0.0), FVector(0.0, 0.0, 0.0) };
	FDreamCityLane& Out = Traffic.Lanes.AddDefaulted_GetRef();
	Out.Points = { FVector(600.0, 600.0, 100.0), FVector(600.0, 1600.0, 100.0) };
	FDreamCityMovement Movement;
	Movement.From = 0;
	Movement.To = 1;
	Movement.Turn = EDreamCityTurn::Left;
	const TArray<FVector> Path = Traffic.PathOf(Movement, 33);
	if (!TestEqual(TEXT("as many points as asked"), Path.Num(), 33))
	{
		return false;
	}
	TestTrue(TEXT("from the lane's end"), Path[0].Equals(FVector(0.0, 0.0, 0.0), 0.01));
	TestTrue(TEXT("to the next lane's start"), Path.Last().Equals(FVector(600.0, 600.0, 100.0), 0.01));
	// Its first and last chords are each half a step of the arc off its way: 3 degrees at most.
	const double Within = FMath::Cos(FMath::DegreesToRadians(3.0));
	TestTrue(TEXT("leaving along its way"), FVector2D::DotProduct(FVector2D(Path[1] - Path[0]).GetSafeNormal(), FVector2D(1.0, 0.0)) >= Within);
	TestTrue(TEXT("joining along the next one's"), FVector2D::DotProduct(FVector2D(Path.Last() - Path.Last(1)).GetSafeNormal(), FVector2D(0.0, 1.0)) >= Within);
	// Round the arc of 6 m about (0, 6 m): every point that far from it.
	double Worst = 0;
	for (const FVector& Point : Path)
	{
		Worst = FMath::Max(Worst, FMath::Abs(FVector2D::Distance(FVector2D(Point), FVector2D(0.0, 600.0)) - 600.0));
	}
	TestTrue(FString::Printf(TEXT("round the widest arc meeting both ways (%.1f cm off it at most)"), Worst), Worst < 1.0);
	return true;
}

#endif
