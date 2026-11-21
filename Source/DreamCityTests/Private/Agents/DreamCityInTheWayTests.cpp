// Copyright DreamMoon. All Rights Reserved.

// What moves fast among the agents and what stands in their way, as the world's agents gather them from whoever says: a
// source's movers in place of what it said before; a blocker lying across a road is an obstacle in each lane it lies
// across, still, and gone as it is taken away.

#include "DreamCityAgentsSubsystem.h"
#include "Interaction/DreamCityInteractionFixture.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentsMoversTest, "DreamCity.Agents.InTheWay.MoversAreEachSourcesInPlaceOfWhatItSaidBefore",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentsMoversTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's agents"), Agents))
	{
		return false;
	}
	AActor* One = World.Get().SpawnActor<AActor>();
	AActor* Other = World.Get().SpawnActor<AActor>();
	FDreamCityMover Car;
	Car.Actor = One;
	Car.Velocity = FVector(1000.0, 0.0, 0.0);
	Agents->SetMovers(One, { Car, Car });
	Agents->SetMovers(Other, { Car });
	TArray<FDreamCityMover> Movers;
	Agents->GetMovers(Movers);
	TestEqual(TEXT("every source's"), Movers.Num(), 3);
	Agents->SetMovers(One, { Car });
	Agents->GetMovers(Movers);
	TestEqual(TEXT("a source's in place of what it said before"), Movers.Num(), 2);
	Agents->SetMovers(One, {});
	Agents->SetMovers(Other, {});
	Agents->GetMovers(Movers);
	TestEqual(TEXT("none said, none"), Movers.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentsBlockersTest, "DreamCity.Agents.InTheWay.WhatLiesAcrossARoadIsInTheWayOfItsLanes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentsBlockersTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = Data.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 0;
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	if (!TestTrue(TEXT("the traffic made"), Agents && Traffic->GetSim()))
	{
		return false;
	}
	// A lane in the middle of the town, and a box 3 m long lying across it there.
	const FDreamCityLaneGraph& Graph = Traffic->GetSim()->GetGraph();
	const FDreamCityTrackPoint Lane = Graph.FindNearest(FVector(10000.0, 7500.0, 0.0), 1.0e6, /*bLanesOnly*/ true);
	if (!TestTrue(TEXT("a lane"), Lane.IsValid()))
	{
		return false;
	}
	FVector Along = FVector::ForwardVector;
	const FVector At = Graph.PointAt(Lane.Track, Lane.Distance, &Along);
	FDreamCityBlocker Fallen;
	Fallen.Where = FTransform(FRotator(0.0, Along.Rotation().Yaw + 90.0, 0.0), At + FVector(0.0, 0.0, 30.0));
	Fallen.HalfSize = FVector(150.0, 25.0, 25.0);
	const int32 Before = Agents->GetBlockersRevision();
	Agents->SetBlockers(Holder, { Fallen });
	TestTrue(TEXT("its change counted"), Agents->GetBlockersRevision() != Before);
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const auto Covers = [&]()
	{
		for (const FDreamCityObstacle& Each : Traffic->GetSim()->GetObstaclesOn(Lane.Track))
		{
			if (Each.Speed == 0.0 && Each.Distance >= Lane.Distance && Each.Distance - Each.Length <= Lane.Distance)
			{
				return true;
			}
		}
		return false;
	};
	TestTrue(TEXT("in the way of the lane it lies across, still, where it lies"), Covers());
	Agents->SetBlockers(Holder, {});
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("taken away, in the way no more"), Covers());

	// A lamp 8 m tall knocked over, lying along what was its height: its middle 2.5 m beside the lane, its head across it.
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Along).GetSafeNormal();
	FDreamCityBlocker Lamp;
	Lamp.Where = FTransform(FRotator(0.0, Along.Rotation().Yaw, 90.0), At + Side * 250.0 + FVector(0.0, 0.0, 15.0));
	Lamp.HalfSize = FVector(15.0, 60.0, 400.0);
	const FDreamCityBlockerFootprint Footprint = DreamCity::Agents::FootprintOf(Lamp);
	TestTrue(TEXT("a lamp knocked over lies across the ground along what was its height"), FMath::Abs(FVector::DotProduct(Footprint.Along, Side)) > 0.99);
	TestEqual(TEXT("as long on the ground as it was tall"), Footprint.HalfLong, 400.0, 1.0);
	TestEqual(TEXT("as wide on the ground as it was deep"), Footprint.HalfWide, 15.0, 1.0);
	TestEqual(TEXT("its foot as low as its arm reaches down"), Footprint.FootZ, At.Z + 15.0 - 60.0, 1.0);
	Agents->SetBlockers(Holder, { Lamp });
	Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("a lamp lying across the lane, its middle beside it, in its way"), Covers());
	Agents->SetBlockers(Holder, {});
	return true;
}

#endif
