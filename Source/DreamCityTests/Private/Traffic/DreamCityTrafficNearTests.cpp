// Copyright DreamMoon. All Rights Reserved.

// The traffic near the players, in a world whose physics scene steps: within reach vehicles are actors, nearer still bodies,
// each within its budget, drawn no more as instances; actors stand where the traffic says and bodies drive their way; a body
// knocked off its way is let go of, the traffic stopping behind it, and takes up its lane again once it stands in it; one
// driven up against what the traffic does not know of, or held to a crawl, is let go of before it turns on it, and stands there; a
// vehicle a player takes leaves the traffic for good until given back, told so each time; and ticked by its world, as in a
// game, the traffic makes its vehicles bodies and puts them away only outside the physics step.

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTestStepCar.h"
#include "DreamCityTestTakenCar.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicle.h"
#include "DreamCityVehicleSim.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrafficNearTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the south street, halfway between the two north-south ones, 5 m up. */
	const FVector Standing(0.0, -6000.0, 500.0);

	/** Traffic on the grid, kept round a viewer standing by its south street, looking east. */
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
		FDreamCityViewer Viewer;
		Viewer.Location = Standing;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		return Traffic;
	}

	/** A frame: the traffic, and the physics scene, which drives the bodies each step. */
	void Tick(DreamCityTests::FPhysicsWorld& World, UDreamCityTrafficComponent& Traffic, const int32 Frames)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Traffic.TickComponent(Frame, LEVELTICK_All, nullptr);
			World.Tick(Frame);
		}
	}

	/** The first slot with an actor of the mode, or INDEX_NONE. */
	int32 SlotOf(const UDreamCityTrafficComponent& Traffic, const EDreamCityVehicleMode Mode)
	{
		for (int32 Slot = 0; Slot < Traffic.GetSim()->GetVehicles().Slots(); ++Slot)
		{
			if (Traffic.GetSim()->GetVehicles().IsAlive(Slot) && Traffic.GetVehicleMode(Slot) == Mode)
			{
				return Slot;
			}
		}
		return INDEX_NONE;
	}
}

namespace DreamCityTrafficNearTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficNearTiersTest, "DreamCity.Traffic.Near.NearThePlayersVehiclesAreActorsAndNearerStillBodies",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficNearTiersTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	int32 MostActors = 0;
	int32 MostBodies = 0;
	int32 Far = 0;
	int32 Astray = 0;
	int32 Misplaced = 0;
	for (int32 Second = 0; Second < 20; ++Second)
	{
		Tick(World, *Traffic, 60);
		const FDreamCityVehicleSim& Sim = *Traffic->GetSim();
		MostActors = FMath::Max(MostActors, Traffic->NumActors(EDreamCityVehicleMode::Kinematic) + Traffic->NumActors(EDreamCityVehicleMode::Physics));
		MostBodies = FMath::Max(MostBodies, Traffic->NumActors(EDreamCityVehicleMode::Physics));
		Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
		{
			const AActor* Actor = Traffic->GetVehicleActor(Slot);
			if (!Actor)
			{
				return;
			}
			const FVector Ground = Actor->GetActorLocation() - FVector(0.0, 0.0, 75.0);
			Far += FVector::Dist(Ground, Standing) > Traffic->ActorRadius * 1.15 + 500.0 ? 1 : 0;
			if (Traffic->GetVehicleMode(Slot) == EDreamCityVehicleMode::Kinematic)
			{
				// Where the traffic says, but for how far into the next step it is drawn.
				Misplaced += FVector::Dist(Ground, Sim.TransformOf(Slot, 1.0).GetLocation()) > Vehicle.Speed / 30.0 + 50.0 ? 1 : 0;
			}
			else
			{
				double Along = 0.0;
				double Off = 0.0;
				Sim.Measure(Sim.GetVehicles().HandleOf(Slot), Ground, 1000.0, 1000.0, Along, Off);
				Astray += Off > 150.0 ? 1 : 0;
			}
		});
	}
	TestTrue(FString::Printf(TEXT("vehicles near the viewer are actors: at most %d of 12"), MostActors), MostActors > 0 && MostActors <= 12);
	TestTrue(FString::Printf(TEXT("the nearest of them bodies: at most %d of 4"), MostBodies), MostBodies > 0 && MostBodies <= 4);
	TestEqual(TEXT("no actor far from the viewer"), Far, 0);
	TestEqual(TEXT("actors stand where the traffic says"), Misplaced, 0);
	TestEqual(TEXT("bodies drive along their way"), Astray, 0);

	// Drawn as instances only what is no actor.
	int32 Showing = 0;
	for (int32 Index = 0; Index < Traffic->GetMeshes()[0]->GetInstanceCount(); ++Index)
	{
		FTransform Instance;
		Traffic->GetMeshes()[0]->GetInstanceTransform(Index, Instance, true);
		Showing += Instance.GetScale3D().X > 0.01 ? 1 : 0;
	}
	TestEqual(TEXT("a vehicle is drawn as an instance or is an actor, not both"),
		Showing + Traffic->NumActors(EDreamCityVehicleMode::Kinematic) + Traffic->NumActors(EDreamCityVehicleMode::Physics), Traffic->NumVehicles());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficNearLostTest, "DreamCity.Traffic.Near.ABodyKnockedOffItsWayIsLetGoAndTakesUpItsLaneAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficNearLostTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	int32 Slot = INDEX_NONE;
	for (int32 Second = 0; Second < 20 && Slot == INDEX_NONE; ++Second)
	{
		Tick(World, *Traffic, 60);
		Slot = SlotOf(*Traffic, EDreamCityVehicleMode::Physics);
	}
	if (!TestTrue(TEXT("a vehicle near the viewer is a body"), Slot != INDEX_NONE))
	{
		return true;
	}
	ADreamCityVehicle* Car = Cast<ADreamCityVehicle>(Traffic->GetVehicleActor(Slot));
	const uint32 Number = Traffic->GetSim()->GetVehicles()[Slot].Number;
	const int32 Before = Traffic->NumVehicles();

	// Knocked sideways, hard.
	Car->Body->AddImpulse(Car->GetActorRightVector() * 2000.0, NAME_None, /*bVelChange*/ true);
	Tick(World, *Traffic, 60);
	const bool bStillThere = Traffic->GetSim()->GetVehicles().IsAlive(Slot) && Traffic->GetSim()->GetVehicles()[Slot].Number == Number;
	TestFalse(TEXT("knocked off its way, the traffic lets go of it"), bStillThere);
	TestTrue(TEXT("and the body is still there, no longer driven"), IsValid(Car) && !Car->IsHidden() && Car->GetMode() == EDreamCityVehicleMode::Physics);

	// Put back standing in a lane, facing along it: once it has stood still a while it takes the lane up again.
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
	const int32 Lost = Traffic->NumVehicles();
	Tick(World, *Traffic, 60 * 5);
	bool bRejoined = false;
	for (int32 Index = 0; Index < Traffic->GetSim()->GetVehicles().Slots(); ++Index)
	{
		bRejoined |= Traffic->GetVehicleActor(Index) == Car;
	}
	TestTrue(TEXT("standing in its lane, it takes it up again"), bRejoined);
	TestTrue(FString::Printf(TEXT("one vehicle let go of and one taken up: %d, %d, %d"), Before, Lost, Traffic->NumVehicles()), Lost < Before + 3);

	// Taken by a player: out of the traffic, a body, not to be found again until given back.
	const int32 Kept = Traffic->NumVehicles();
	TestTrue(TEXT("a player takes it"), Traffic->TakeVehicle(Car));
	TestTrue(TEXT("it leaves the traffic"), Traffic->NumVehicles() < Kept + 2 && Traffic->FindVehicleNear(Car->GetActorLocation(), 10.0) != Car);
	Tick(World, *Traffic, 60);
	TestTrue(TEXT("and stays where the player left it, a body"), IsValid(Car) && Car->GetMode() == EDreamCityVehicleMode::Physics && !Car->IsHidden());
	Traffic->ReleaseVehicle(Car);
	TestTrue(TEXT("given back, it is the traffic's to find again"), Traffic->FindVehicleNear(Car->GetActorLocation(), 10.0) == Car);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficNearTakenTest, "DreamCity.Traffic.Near.AVehicleTakenOrGivenBackIsToldSo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficNearTakenTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	// Cars that mind what they are told.
	FDreamCityVehicleType Minding;
	Minding.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Minding.Actor = ADreamCityTestTakenCar::StaticClass();
	Traffic->Vehicles = { Minding };
	Traffic->Restart();
	int32 Slot = INDEX_NONE;
	for (int32 Second = 0; Second < 20 && Slot == INDEX_NONE; ++Second)
	{
		Tick(World, *Traffic, 60);
		Slot = SlotOf(*Traffic, EDreamCityVehicleMode::Physics);
	}
	ADreamCityTestTakenCar* Car = Slot == INDEX_NONE ? nullptr : Cast<ADreamCityTestTakenCar>(Traffic->GetVehicleActor(Slot));
	if (!TestNotNull(TEXT("a car near the viewer is a body, of its kind's class"), Car))
	{
		return true;
	}
	TestEqual(TEXT("driven by the traffic, it is told nothing"), Car->Told, 0);
	TestTrue(TEXT("a player takes it"), Traffic->TakeVehicle(Car));
	TestTrue(FString::Printf(TEXT("and it is told so: %s, told %d times"), Car->bTaken ? TEXT("taken") : TEXT("not taken"), Car->Told), Car->bTaken && Car->Told == 1);
	Tick(World, *Traffic, 30);
	Traffic->ReleaseVehicle(Car);
	TestTrue(FString::Printf(TEXT("given back, it is told so: %s, told %d times"), Car->bTaken ? TEXT("taken") : TEXT("not taken"), Car->Told), !Car->bTaken && Car->Told == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficNearStepTest, "DreamCity.Traffic.Near.ItMakesItsVehiclesBodiesAndPutsThemAwayOutsideThePhysicsStep",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficNearStepTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	// Played, the world ticks the traffic itself, in the traffic's tick group, as a game does.
	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	// Cars that mind when they are told what to be.
	FDreamCityVehicleType Minding;
	Minding.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	Minding.Actor = ADreamCityTestStepCar::StaticClass();
	Traffic->Vehicles = { Minding };
	Traffic->Restart();
	// The viewer goes along the south street and back: vehicles come near it and are left behind.
	for (int32 Index = 0; Index < 60 * 20; ++Index)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Standing + FVector(FMath::Sin(Index * Frame * 0.5) * 4000.0, 0.0, 0.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		World.Tick(Frame);
	}
	int32 Told = 0;
	int32 Bodies = 0;
	int32 Away = 0;
	int32 InStep = 0;
	ETickingGroup Group = TG_MAX;
	for (TActorIterator<ADreamCityTestStepCar> It(&World.Get()); It; ++It)
	{
		Told += It->Told;
		Bodies += It->ToldBodies;
		Away += It->ToldAway;
		InStep += It->ToldInStep;
		Group = It->ToldInStep > 0 ? It->StepGroup.GetValue() : Group;
	}
	AddInfo(FString::Printf(TEXT("told %d times, %d to be bodies, %d put away; %d of them while the physics step may run"), Told, Bodies, Away, InStep));
	TestTrue(FString::Printf(TEXT("its vehicles are made bodies and put away: told %d times, %d to be bodies, %d put away"), Told, Bodies, Away), Bodies > 0 && Away > 0);
	// A Chaos vehicle's physics made again as the physics thread drives it is the engine's vehicle code reading what is gone.
	TestEqual(FString::Printf(TEXT("none of them while the physics step may be running (the last in %s)"), *UEnum::GetValueAsString(Group)), InStep, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficNearStuckTest, "DreamCity.Traffic.Near.ABodyUpAgainstWhatTheTrafficDoesNotKnowOfIsLetGoAndStandsThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficNearStuckTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	// A body going along its way at 5 m/s or more.
	int32 Slot = INDEX_NONE;
	for (int32 Index = 0; Index < 60 * 30 && Slot == INDEX_NONE; ++Index)
	{
		Tick(World, *Traffic, 1);
		const int32 Found = SlotOf(*Traffic, EDreamCityVehicleMode::Physics);
		Slot = Found != INDEX_NONE && Traffic->GetSim()->GetVehicles()[Found].Speed > 500.0 ? Found : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a vehicle near the viewer is a body, going"), Slot != INDEX_NONE))
	{
		return true;
	}
	ADreamCityVehicle* Car = Cast<ADreamCityVehicle>(Traffic->GetVehicleActor(Slot));
	const uint32 Number = Traffic->GetSim()->GetVehicles()[Slot].Number;
	// A wall across its lane 8 m ahead, which the traffic knows nothing of: not a blocker, not a vehicle, not someone.
	const FVector Forward = Car->GetActorForwardVector().GetSafeNormal2D();
	AStaticMeshActor* Wall = World.Get().SpawnActor<AStaticMeshActor>(Car->GetActorLocation() + Forward * 800.0 + FVector(0.0, 0.0, 100.0), Forward.Rotation());
	Wall->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Wall->SetActorScale3D(FVector(0.5, 4.0, 3.0));
	const double Facing = Forward.Rotation().Yaw;
	double LetGoAt = -1.0;
	double MostTurned = 0.0;
	bool bTakenAgain = false;
	for (int32 Index = 0; Index < 60 * 12; ++Index)
	{
		// The viewer kept by it: a body as long as it is driven.
		FDreamCityViewer Viewer;
		Viewer.Location = Car->GetActorLocation() + FVector(0.0, 0.0, 500.0);
		Viewer.Forward = Forward;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		Tick(World, *Traffic, 1);
		const bool bDriven = Traffic->GetSim()->GetVehicles().IsAlive(Slot) && Traffic->GetSim()->GetVehicles()[Slot].Number == Number;
		if (!bDriven && LetGoAt < 0.0)
		{
			LetGoAt = Index * Frame;
		}
		MostTurned = FMath::Max(MostTurned, FMath::Abs(FMath::FindDeltaAngleDegrees(Facing, Car->GetActorRotation().Yaw)));
		if (LetGoAt >= 0.0)
		{
			for (int32 Each = 0; Each < Traffic->GetSim()->GetVehicles().Slots(); ++Each)
			{
				bTakenAgain |= Traffic->GetVehicleActor(Each) == Car;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("up against the wall, driven on, it is let go of soon: at %.2f s"), LetGoAt), LetGoAt >= 0.0 && LetGoAt < 6.0);
	TestTrue(FString::Printf(TEXT("before it turns on it: %.1f degrees at most"), MostTurned), MostTurned < 20.0);
	TestFalse(TEXT("standing there, it is not taken up again"), bTakenAgain);
	TestTrue(TEXT("and the body is still there, no longer driven"), IsValid(Car) && !Car->IsHidden() && Car->GetMode() == EDreamCityVehicleMode::Physics);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficNearCrawlTest, "DreamCity.Traffic.Near.ABodyHeldToACrawlHoweverItIsDrivenIsLetGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficNearCrawlTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	// A body going along its way at 5 m/s or more.
	int32 Slot = INDEX_NONE;
	for (int32 Index = 0; Index < 60 * 30 && Slot == INDEX_NONE; ++Index)
	{
		Tick(World, *Traffic, 1);
		const int32 Found = SlotOf(*Traffic, EDreamCityVehicleMode::Physics);
		Slot = Found != INDEX_NONE && Traffic->GetSim()->GetVehicles()[Found].Speed > 500.0 ? Found : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a vehicle near the viewer is a body, going"), Slot != INDEX_NONE))
	{
		return true;
	}
	ADreamCityVehicle* Car = Cast<ADreamCityVehicle>(Traffic->GetVehicleActor(Slot));
	UPrimitiveComponent* Body = Car ? Cast<UPrimitiveComponent>(Car->GetRootComponent()) : nullptr;
	if (!TestNotNull(TEXT("its body"), Body))
	{
		return true;
	}
	const uint32 Number = Traffic->GetSim()->GetVehicles()[Slot].Number;
	// Something the traffic knows nothing of holds it to 15 cm/s, however hard it is driven: scraping along a wall, its
	// wheels on what they cannot climb -- a little more than standing, far less than it is told.
	const double Crawl = 15.0;
	const FVector Forward = Car->GetActorForwardVector().GetSafeNormal2D();
	double LetGoAt = -1.0;
	double Moved = 0.0;
	int32 Steps = 0;
	for (int32 Index = 0; Index < 60 * 12 && LetGoAt < 0.0; ++Index)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Car->GetActorLocation() + FVector(0.0, 0.0, 500.0);
		Viewer.Forward = Forward;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		const FVector Velocity = Body->GetPhysicsLinearVelocity();
		Body->SetPhysicsLinearVelocity(Forward * Crawl + FVector(0.0, 0.0, FMath::Min(Velocity.Z, 0.0)));
		Tick(World, *Traffic, 1);
		const bool bDriven = Traffic->GetSim()->GetVehicles().IsAlive(Slot) && Traffic->GetSim()->GetVehicles()[Slot].Number == Number;
		if (!bDriven)
		{
			LetGoAt = Index * Frame;
			break;
		}
		Moved += Body->GetPhysicsLinearVelocity().Size2D();
		++Steps;
	}
	const double Mean = Steps > 0 ? Moved / Steps : 0.0;
	TestTrue(FString::Printf(TEXT("held to a crawl (%.1f cm/s on average), more than standing"), Mean), Mean > 10.0);
	TestTrue(FString::Printf(TEXT("driven on and getting nowhere, it is let go of within seconds: at %.2f s"), LetGoAt), LetGoAt >= 0.0 && LetGoAt < 7.0);
	return true;
}
}

#endif
