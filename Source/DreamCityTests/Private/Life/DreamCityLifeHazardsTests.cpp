// Copyright DreamMoon. All Rights Reserved.

// A vehicle the traffic lets go of shows its hazard lights -- both turn signals -- until it takes up its lane again: knocked off
// its way, and given back by a player.

#include "Components/BoxComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicle.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeHazardsTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the grid's south street, halfway between the two north-south ones, 5 m up. */
	const FVector Standing(0.0, -6000.0, 500.0);

	/** Traffic on the grid round a viewer by its south street, its nearest vehicles bodies, each carrying the look. */
	UDreamCityTrafficComponent* TrafficIn(UWorld& World, UDreamCityData& City)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->MaxVehicles = 40;
		Traffic->Density = 30.0f;
		Traffic->SpawnRadius = 15000.0f;
		Traffic->MinSpawnDistance = 3000.0f;
		Traffic->DespawnRadius = 18000.0f;
		Traffic->ActorRadius = 6000.0f;
		Traffic->MaxActors = 12;
		Traffic->PhysicsRadius = 2500.0f;
		Traffic->MaxBodies = 4;
		FDreamCityVehicleType& Type = Traffic->Vehicles.AddDefaulted_GetRef();
		Type.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Type.Weight = 1.0f;
		Type.Look = EDreamCityVehicleLookRule::DreamCity;
		FDreamCityViewer Viewer;
		Viewer.Location = Standing;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		return Traffic;
	}

	void Tick(DreamCityTests::FPhysicsWorld& World, UDreamCityTrafficComponent& Traffic, const int32 Frames)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Traffic.TickComponent(Frame, LEVELTICK_All, nullptr);
			World.Tick(Frame);
		}
	}

	/** Whether Actor shows its hazard lights: both its turn signals on. */
	bool ShowsHazards(const AActor& Actor)
	{
		namespace Bit = DreamCity::Traffic::VehicleFlags;
		constexpr uint32 Both = Bit::TurnLeft | Bit::TurnRight;
		return (DreamCity::Traffic::VehicleLookOn(Actor).Flags & Both) == Both;
	}
}

namespace DreamCityLifeHazardsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeHazardsTest, "DreamCity.Life.Lamps.AVehicleLetGoOfShowsItsHazards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeHazardsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	int32 Slot = INDEX_NONE;
	for (int32 Second = 0; Second < 20 && Slot == INDEX_NONE; ++Second)
	{
		Tick(World, *Traffic, 60);
		for (int32 Each = 0; Each < Traffic->GetSim()->GetVehicles().Slots() && Slot == INDEX_NONE; ++Each)
		{
			Slot = Traffic->GetSim()->GetVehicles().IsAlive(Each) && Traffic->GetVehicleMode(Each) == EDreamCityVehicleMode::Physics ? Each : INDEX_NONE;
		}
	}
	if (!TestTrue(TEXT("a vehicle near the viewer is a body"), Slot != INDEX_NONE))
	{
		return true;
	}
	ADreamCityVehicle* Car = Cast<ADreamCityVehicle>(Traffic->GetVehicleActor(Slot));
	if (!TestNotNull(TEXT("it is one of DreamCity's vehicles"), Car))
	{
		return true;
	}
	TestFalse(TEXT("driven by the traffic, no hazard lights"), ShowsHazards(*Car));

	// Knocked sideways, hard: let go of, it shows its hazard lights.
	Car->Body->AddImpulse(Car->GetActorRightVector() * 2000.0, NAME_None, /*bVelChange*/ true);
	Tick(World, *Traffic, 60);
	TestTrue(TEXT("knocked off its way and let go of, it shows its hazard lights"), IsValid(Car) && ShowsHazards(*Car));

	// Put back standing in a lane: once it takes the lane up again, its hazard lights go out.
	const FDreamCityLaneGraph& Graph = Traffic->GetSim()->GetGraph();
	const FDreamCityTrackPoint Lane = Graph.FindNearest(Car->GetActorLocation(), 5000.0);
	if (!TestTrue(TEXT("a lane is near"), Lane.IsValid()))
	{
		return true;
	}
	FVector Along;
	const FVector Where = Graph.PointAt(Lane.Track, Lane.Distance, &Along);
	Car->Body->SetSimulatePhysics(false);
	Car->SetActorTransform(FTransform(FRotationMatrix::MakeFromX(Along).ToQuat(), Where + FVector(0.0, 0.0, 77.0)), false, nullptr, ETeleportType::ResetPhysics);
	Car->Body->SetSimulatePhysics(true);
	Car->Body->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Tick(World, *Traffic, 60 * 5);
	bool bRejoined = false;
	for (int32 Index = 0; Index < Traffic->GetSim()->GetVehicles().Slots(); ++Index)
	{
		bRejoined |= Traffic->GetVehicleActor(Index) == Car;
	}
	if (!TestTrue(TEXT("standing in its lane, it takes it up again"), bRejoined))
	{
		return true;
	}
	TestFalse(TEXT("and its hazard lights go out"), ShowsHazards(*Car));

	// Taken by a player and given back, the traffic's to drive again once it stands: its hazard lights on until then.
	TestTrue(TEXT("a player takes it"), Traffic->TakeVehicle(Car));
	Traffic->ReleaseVehicle(Car);
	TestTrue(TEXT("given back, it shows its hazard lights"), ShowsHazards(*Car));
	return true;
}
}

#endif
