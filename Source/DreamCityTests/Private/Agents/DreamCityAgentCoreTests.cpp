// Copyright DreamMoon. All Rights Reserved.

// What agents share: a pool hands out slots the same way for the same adds and removes, and a handle to an agent gone finds
// nothing; time is taken a whole step at a time, and a frame too long for its steps drops the rest; an agent rises to a tier
// near the players and falls from it only further off, the nearest first within a tier's budget, one forced there before the
// rest; and a viewer sees what is in front of it, near enough, a large thing sooner than a small one.

#include "DreamCityAgentPool.h"
#include "DreamCityAgents.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentPoolTest, "DreamCity.Agents.Core.APoolHandsOutSlotsTheSameWayEveryTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentPoolTest::RunTest(const FString& Parameters)
{
	TDreamCityAgentPool<int32> Pool;
	const FDreamCityAgentHandle A = Pool.Add(10);
	const FDreamCityAgentHandle B = Pool.Add(20);
	const FDreamCityAgentHandle C = Pool.Add(30);
	TestTrue(TEXT("each agent gets a slot of its own"), A.Index == 0 && B.Index == 1 && C.Index == 2 && Pool.Num() == 3);
	TestTrue(TEXT("and is found by its handle"), Pool.Find(B) && *Pool.Find(B) == 20);

	TestTrue(TEXT("an agent is taken out"), Pool.Remove(B));
	TestFalse(TEXT("once"), Pool.Remove(B));
	TestNull(TEXT("its handle finds nothing after"), Pool.Find(B));
	const FDreamCityAgentHandle D = Pool.Add(40);
	TestEqual(TEXT("the slot freed is the next taken"), D.Index, B.Index);
	TestNull(TEXT("and the old handle still finds nothing in it"), Pool.Find(B));
	TestTrue(TEXT("while the new one finds the new agent"), Pool.Find(D) && *Pool.Find(D) == 40);

	TArray<int32> Seen;
	Pool.ForEach([&Seen](const int32 Index, const int32 Value) { Seen.Add(Value); });
	TestEqual(TEXT("agents are walked in slot order"), Seen, TArray<int32>{ 10, 40, 30 });
	TestEqual(TEXT("three agents in three slots"), Pool.Num() * 10 + Pool.Slots(), 33);
	TestEqual(TEXT("a slot's handle is its agent's"), Pool.HandleOf(1), D);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentStepTest, "DreamCity.Agents.Core.TimeIsTakenAWholeStepAtATime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentStepTest::RunTest(const FString& Parameters)
{
	FDreamCityFixedStep Clock;
	Clock.Step = 0.25;
	Clock.MaxSteps = 4;
	TestEqual(TEXT("a frame of 0.6 s takes two steps of 0.25"), Clock.Advance(0.6), 2);
	TestTrue(TEXT("and keeps the rest, 0.1 s, two fifths into the next"), FMath::IsNearlyEqual(Clock.Pending, 0.1, 1e-9) && FMath::IsNearlyEqual(Clock.Alpha(), 0.4, 1e-9));
	TestEqual(TEXT("the rest and the next frame's 0.15 s make one more"), Clock.Advance(0.15), 1);
	TestTrue(TEXT("with nothing left over"), FMath::IsNearlyZero(Clock.Pending, 1e-9));
	TestEqual(TEXT("a frame of 5 s takes no more than four"), Clock.Advance(5.0), 4);
	TestTrue(TEXT("and drops the rest"), Clock.Pending < Clock.Step);
	TestEqual(TEXT("seven steps taken in all"), int32(Clock.Taken), 7);
	TestEqual(TEXT("no time, no step"), Clock.Advance(0.0), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentTierTest, "DreamCity.Agents.Core.AnAgentRisesNearThePlayersAndFallsOnlyFurtherOff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentTierTest::RunTest(const FString& Parameters)
{
	using DreamCity::Agents::AssignTiers;
	// Tier 1 within 10 m, kept to 12, at most three agents; tier 2 within 3 m, kept to 4, one agent.
	const TArray<FDreamCityTierRule> Rules = { { 1000.0, 1200.0, 3 }, { 300.0, 400.0, 1 } };
	const double Gone = TNumericLimits<double>::Max();
	TArray<double> Distances = { 100.0, 350.0, 500.0, 1100.0, 900.0, Gone };
	TArray<uint8> Tiers;
	AssignTiers(Distances, Rules, {}, Tiers);
	TestEqual(TEXT("the nearest rises to the top, the next three to the tier below, the rest stay low"), Tiers, TArray<uint8>{ 2, 1, 1, 0, 1, 0 });

	Distances[0] = 380.0;
	AssignTiers(Distances, Rules, {}, Tiers);
	TestEqual(TEXT("moved out past where it rose but not where it falls, it stays"), Tiers[0], uint8(2));

	Distances[0] = 450.0;
	AssignTiers(Distances, Rules, {}, Tiers);
	TestEqual(TEXT("further, it falls a tier, and the furthest of that tier makes room"), Tiers, TArray<uint8>{ 1, 1, 1, 0, 0, 0 });

	Distances[3] = 1100.0;
	TArray<uint8> Forced = { 0, 0, 0, 2, 0, 2 };
	AssignTiers(Distances, Rules, Forced, Tiers);
	TestEqual(TEXT("one forced to the top is there whatever its distance, before the rest, and one not there is not"), Tiers, TArray<uint8>{ 1, 1, 1, 2, 0, 0 });

	TArray<uint8> Again = Tiers;
	AssignTiers(Distances, Rules, Forced, Again);
	TestEqual(TEXT("asked again, the same"), Again, Tiers);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentSeenTest, "DreamCity.Agents.Core.AViewerSeesWhatIsInFrontOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentSeenTest::RunTest(const FString& Parameters)
{
	using DreamCity::Agents::IsSeen;
	FDreamCityViewer Viewer;
	Viewer.Location = FVector::ZeroVector;
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	const TArray<FDreamCityViewer> Viewers = { Viewer };

	TestTrue(TEXT("ahead is seen"), IsSeen(FVector(1000.0, 0.0, 0.0), 0.0, Viewers, 5000.0));
	TestFalse(TEXT("to the side is not"), IsSeen(FVector(0.0, 1000.0, 0.0), 0.0, Viewers, 5000.0));
	TestFalse(TEXT("nor behind"), IsSeen(FVector(-1000.0, 0.0, 0.0), 0.0, Viewers, 5000.0));
	TestFalse(TEXT("nor ahead but too far"), IsSeen(FVector(1000.0, 0.0, 0.0), 0.0, Viewers, 500.0));
	TestFalse(TEXT("a point just outside the view is not seen"), IsSeen(FVector(500.0, 600.0, 0.0), 0.0, Viewers, 5000.0));
	TestTrue(TEXT("a car there reaches into it"), IsSeen(FVector(500.0, 600.0, 0.0), 200.0, Viewers, 5000.0));
	TestTrue(TEXT("and one the viewer stands in is seen whichever way it looks"), IsSeen(FVector(-50.0, 0.0, 0.0), 100.0, Viewers, 5000.0));
	TestFalse(TEXT("with no viewer nothing is seen"), IsSeen(FVector(1000.0, 0.0, 0.0), 0.0, {}, 5000.0));

	FDreamCityViewer Other = Viewer;
	Other.Location = FVector(0.0, 3000.0, 0.0);
	TestEqual(TEXT("the nearest viewer is the nearer of two"), DreamCity::Agents::NearestViewer(FVector(0.0, 2000.0, 0.0), { Viewer, Other }), 1000.0);
	TestEqual(TEXT("and with none, nothing is near"), DreamCity::Agents::NearestViewer(FVector::ZeroVector, {}), TNumericLimits<double>::Max());
	return true;
}

#endif
