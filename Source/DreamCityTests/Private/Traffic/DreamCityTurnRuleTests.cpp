// Copyright DreamMoon. All Rights Reserved.

// The turn rules that take what the traffic knows of its roads (Traffic.md, Duties): Sweep goes onto the lane swept longest ago,
// round every way on before any again; MinRank never onto a road lower than its rank where there is another way; Within, with
// no district of that name, as the traffic would.

#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRandom.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrafficPolicy.h"
#include "DreamCityVehicleBehaviour.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTurnRuleTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnRuleTest, "DreamCity.Life.Traffic.SweepTakesTheWaySweptLongestAgoAndMinRankKeepsToTheMainRoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnRuleTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = City.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 0;
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 0.0, 1000.0);
	Traffic->SetViewers({ Viewer });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Traffic->TickComponent(1.0f / 30.0f, LEVELTICK_All, nullptr);
	const FDreamCityVehicleSim* Sim = Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim))
	{
		return true;
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	const auto Onto = [&Graph](const int32 Movement) { return Graph.NextOf(Movement).IsEmpty() ? INDEX_NONE : Graph.NextOf(Movement)[0]; };
	// A lane with three ways on or more.
	int32 Lane = INDEX_NONE;
	for (int32 Each = 0; Each < Graph.NumLanes() && Lane == INDEX_NONE; ++Each)
	{
		Lane = Graph.NextOf(Each).Num() >= 3 ? Each : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a lane with three ways on"), Lane != INDEX_NONE))
	{
		return true;
	}
	const TArray<int32> Ways(Graph.NextOf(Lane));
	TArray<double> Weights;
	Weights.Init(1.0, Ways.Num());
	FDreamCityTurnChoice Choice;
	Choice.Lane = Lane;
	Choice.Movements = Ways;
	Choice.Weights = Weights;
	FDreamCityRandom Random(7);

	// Sweep: every way on once before any again.
	FDreamCityTurnRule Sweep;
	Sweep.Mode = EDreamCityTurnMode::Sweep;
	Sweep.bAvoidDeadEnds = false;
	TSet<int32> Taken;
	for (int32 Round = 0; Round < Ways.Num(); ++Round)
	{
		const int32 Index = Traffic->ChooseTurnByRule(Choice, Random, Sweep);
		if (TestTrue(TEXT("a way on"), Ways.IsValidIndex(Index)))
		{
			Taken.Add(Onto(Ways[Index]));
		}
	}
	TestEqual(TEXT("sweeping, every way on before any again"), Taken.Num(), Ways.Num());

	// MinRank: where the ways on lead onto roads of different ranks, never onto a lower one than asked.
	int32 Lowest = TNumericLimits<int32>::Max();
	int32 Highest = 0;
	for (const int32 Way : Ways)
	{
		Lowest = FMath::Min(Lowest, Traffic->GetRoadRank(Onto(Way)));
		Highest = FMath::Max(Highest, Traffic->GetRoadRank(Onto(Way)));
	}
	FDreamCityTurnRule Main;
	Main.Mode = EDreamCityTurnMode::MinRank;
	Main.Rank = Highest;
	int32 Below = 0;
	for (int32 Round = 0; Round < 40; ++Round)
	{
		const int32 Index = Traffic->ChooseTurnByRule(Choice, Random, Main);
		Below += Ways.IsValidIndex(Index) && Traffic->GetRoadRank(Onto(Ways[Index])) < Highest ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("ranks on: %d to %d"), Lowest, Highest));
	TestEqual(TEXT("never onto a road lower than its rank"), Below, 0);

	// Within, of no district by that name: as the traffic would -- one of the ways on.
	FDreamCityTurnRule Beat;
	Beat.Mode = EDreamCityTurnMode::Within;
	Beat.District = TEXT("NoSuchDistrict");
	TestTrue(TEXT("within no district there is, a way on all the same"), Ways.IsValidIndex(Traffic->ChooseTurnByRule(Choice, Random, Beat)));
	return true;
}
}

#endif
