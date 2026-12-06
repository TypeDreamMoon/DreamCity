// Copyright DreamMoon. All Rights Reserved.

// What a vehicle is told comes from two: its behaviour, how it drives; and the traffic itself, what it runs it for -- a line's
// bus that stays and stops at its stops. A behaviour telling it again how to drive leaves the traffic's own as they were.

#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeOrdersTests
{
	FDreamCityTrafficSettings Settings()
	{
		FDreamCityTrafficSettings Out;
		Out.Density = 0.0;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 18000.0;
		Out.ViewDistance = 20000.0;
		return Out;
	}
}

namespace DreamCityLifeOrdersTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeOrdersKeptTest, "DreamCity.Life.Orders.ARuleChangeKeepsTheTrafficsOwnOrders",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeOrdersKeptTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 3);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	int32 Lane = INDEX_NONE;
	for (int32 Track = 0; Track < Graph.NumLanes() && Lane == INDEX_NONE; ++Track)
	{
		Lane = Graph.GetTrack(Track).Length > 6000.0 && !Graph.GetTrack(Track).bLeaves ? Track : INDEX_NONE;
	}
	if (!TestTrue(TEXT("the grid has a lane 60 m long"), Lane != INDEX_NONE))
	{
		return true;
	}
	// A line's bus, as the traffic runs one; and another vehicle told nothing by the traffic.
	const FDreamCityAgentHandle Bus = Sim.Add(Lane, 1000.0, 0.0);
	const FDreamCityAgentHandle Car = Sim.Add(Lane, 4000.0, 0.0);
	FDreamCityTrafficOrders Line;
	Line.bStay = true;
	Line.bStopAtGoal = true;
	Line.bKeepLane = true;
	Sim.SetTrafficOrders(Bus, Line);
	Sim.SetGoal(Bus, Lane, 5000.0);

	// Its behaviour's rules change: slower, and moving over whether the traffic does or not.
	FDreamCityVehicleOrders Rules;
	Rules.SpeedFactor = 0.5;
	Rules.ChangeLanes = 1;
	TestTrue(TEXT("the bus is told how to drive"), Sim.SetOrders(Bus, Rules));
	TestTrue(TEXT("and so is the car"), Sim.SetOrders(Car, Rules));
	const FDreamCityVehicle* Told = Sim.GetVehicles().Find(Bus);
	if (!TestNotNull(TEXT("the bus is there"), Told))
	{
		return true;
	}
	TestEqual(TEXT("it takes its behaviour's orders"), Told->Orders.SpeedFactor, 0.5);
	TestTrue(TEXT("the traffic's own orders stay as the traffic gave them"), Told->TrafficOrders == Line);
	TestEqual(TEXT("it keeps to its lane for the traffic, whatever its rules say"), int32(Told->ChangesLanes()), -1);

	// No player anywhere near: the bus stays, as its traffic told it; the car goes.
	FDreamCityViewer Far;
	Far.Location = FVector(100000.0, 100000.0, 1000.0);
	Far.Forward = FVector::ForwardVector;
	Far.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	const TArray<FDreamCityViewer> Viewers = { Far };
	for (int32 Round = 0; Round < 10; ++Round)
	{
		Sim.Step(0.1, Viewers);
	}
	TestTrue(TEXT("unseen and far from every player, the bus stays"), Sim.GetVehicles().IsAlive(Bus));
	TestFalse(TEXT("and the car told nothing by the traffic goes"), Sim.GetVehicles().IsAlive(Car));
	return true;
}
}

#endif
