// Copyright DreamMoon. All Rights Reserved.

// What stands in the way on a walkway, still -- a piece knocked over onto it -- is walked round as someone standing is: out of
// the line they keep and back, never into it.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdBlocksTest, "DreamCity.Crowd.Sim.SomeoneWalksRoundWhatLiesInTheirWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdBlocksTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
	const TSharedRef<const FDreamCityLaneGraph> Lanes = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	const TSharedPtr<const FDreamCityCrossings> Crossings = MakeShared<const FDreamCityCrossings>(Layout.Traffic, *Lanes, *Walks);
	FDreamCityCrowdSettings Settings;
	Settings.MaxPeople = 1;
	Settings.Density = 0.0;
	Settings.SpawnRadius = 15000.0;
	Settings.DespawnRadius = 1.0e6;
	Settings.ViewDistance = 20000.0;
	FDreamCityCrowdSim Crowd(Walks, Crossings, {}, Settings, 7);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	int32 Sidewalk = INDEX_NONE;
	for (int32 Edge = 0; Edge < Edges.Num() && Sidewalk == INDEX_NONE; ++Edge)
	{
		Sidewalk = Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Length > 6000.0 ? Edge : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
	{
		return false;
	}
	FDreamCityPersonPlace Start;
	Start.Edge = Sidewalk;
	Start.Distance = 1000.0;
	Start.bForward = true;
	const FDreamCityAgentHandle Person = Crowd.Add(Start);
	if (!TestTrue(TEXT("someone on it"), Crowd.GetPeople().IsAlive(Person)))
	{
		return false;
	}
	TestTrue(TEXT("going along it"), Crowd.SetGoal(Person, Sidewalk, Edges[Sidewalk].Length - 200.0));
	FDreamCityViewer Viewer;
	Viewer.Location = Crowd.LocationOf(Start) + FVector(0.0, 0.0, 1000.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	const TArray<FDreamCityViewer> Viewers = { Viewer };
	// A step or two to find their line; then something lying in it 25 m on, half a metre across.
	for (int32 Round = 0; Round < 10; ++Round)
	{
		Crowd.Step(1.0 / 30.0, Viewers, nullptr);
	}
	FDreamCityPersonPlace Ahead = Crowd.GetPeople().Find(Person)->Place;
	Ahead.Distance = 3500.0;
	const FVector Where = Crowd.LocationOf(Ahead);
	Crowd.SetBlocks({ { Where, 25.0 } });
	double Closest = TNumericLimits<double>::Max();
	bool bPast = false;
	for (int32 Round = 0; Round < 30 * 40 && !bPast; ++Round)
	{
		Crowd.Step(1.0 / 30.0, Viewers, nullptr);
		const FDreamCityPerson* Now = Crowd.GetPeople().Find(Person);
		if (!Now)
		{
			break;
		}
		Closest = FMath::Min(Closest, FVector::Dist2D(Crowd.LocationOf(Now->Place), Where));
		bPast = Now->Place.Edge != Sidewalk || Now->Place.Distance > 4500.0;
	}
	TestTrue(TEXT("walked past it"), bPast);
	TestTrue(FString::Printf(TEXT("round it, never into it (%.0f cm at the closest)"), Closest), Closest > 25.0 + 20.0);
	return true;
}

#endif
