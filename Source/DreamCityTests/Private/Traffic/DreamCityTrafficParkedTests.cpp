// Copyright DreamMoon. All Rights Reserved.

// Cars parked by the kerbs: the seed says which spots a car stands in, and what car, the same for the same seed; near the
// players they are actors standing in their spots, within their budget, the rest drawn; something moving that touches one
// makes it a body, and one a player takes is the player's, its spot empty from then on.

#include "Components/StaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicle.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrafficParkedTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the avenue, west of its junction, 5 m up. */
	const FVector Standing(-8000.0, -1500.0, 500.0);

	UDreamCityTrafficComponent* TrafficIn(UWorld& World, UDreamCityData& City, const int32 Seed = 0)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->Seed = Seed;
		Traffic->MaxVehicles = 20;
		Traffic->Density = 10.0f;
		Traffic->SpawnRadius = 15000.0f;
		Traffic->MinSpawnDistance = 3000.0f;
		Traffic->DespawnRadius = 18000.0f;
		Traffic->ActorRadius = 4000.0f;
		Traffic->MaxActors = 8;
		Traffic->PhysicsRadius = 1500.0f;
		Traffic->MaxBodies = 3;
		Traffic->MaxParkedActors = 6;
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
			for (TActorIterator<ADreamCityVehicle> It(&World.Get()); It; ++It)
			{
				It->Drive(Frame);
			}
			World.Tick(Frame);
		}
	}

	/** The spots a parked car is an actor in. */
	TArray<int32> SpotsWithActors(const UDreamCityTrafficComponent& Traffic, const UDreamCityData& City)
	{
		TArray<int32> Out;
		for (int32 Spot = 0; Spot < City.Traffic.Parking.Num(); ++Spot)
		{
			if (Traffic.GetParkedActor(Spot))
			{
				Out.Add(Spot);
			}
		}
		return Out;
	}
}

using namespace DreamCityTrafficParkedTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficParkedTest, "DreamCity.Traffic.Parked.CarsStandInTheirSpotsAndNearThePlayersAreActors",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficParkedTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	const TArray<FDreamCityParkingSpot>& Spots = City->Traffic.Parking;
	if (!TestTrue(FString::Printf(TEXT("the avenue has parking spots: %d"), Spots.Num()), Spots.Num() > 20))
	{
		return true;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	Tick(World, *Traffic, 60);

	int32 Within = 0;
	int32 Taken = 0;
	for (int32 Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		if (FVector::Dist2D(Spots[Spot].Location, Standing) <= Traffic->SpawnRadius)
		{
			++Within;
			Taken += Traffic->IsParked(Spot) ? 1 : 0;
		}
	}
	TestEqual(TEXT("every car parked near the viewer is counted"), Traffic->NumParked(), Taken);
	TestTrue(FString::Printf(TEXT("about the share asked for stand parked: %d of %d"), Taken, Within), Taken > Within * 35 / 100 && Taken < Within * 85 / 100);

	// Near the viewer, actors standing in their spots, facing the way they do, still.
	const TArray<int32> Actors = SpotsWithActors(*Traffic, *City);
	TestTrue(FString::Printf(TEXT("the nearest are actors, at most 6: %d"), Actors.Num()), Actors.Num() > 0 && Actors.Num() <= 6 && Traffic->NumParkedActors() == Actors.Num());
	int32 Misplaced = 0;
	int32 Moving = 0;
	for (const int32 Spot : Actors)
	{
		AActor* Car = Traffic->GetParkedActor(Spot);
		const IDreamCityTrafficVehicle* AsTraffic = Cast<IDreamCityTrafficVehicle>(Car);
		const FTransform Ground = AsTraffic->GetTrafficOffset().Inverse() * Car->GetActorTransform();
		Misplaced += FVector::Dist2D(Ground.GetLocation(), Spots[Spot].Location) > 5.0 || FVector::DotProduct(Ground.GetUnitAxis(EAxis::X), Spots[Spot].Direction) < 0.99 ? 1 : 0;
		const ADreamCityVehicle* Vehicle = Cast<ADreamCityVehicle>(Car);
		Moving += Vehicle && Vehicle->GetMode() != EDreamCityVehicleMode::Kinematic ? 1 : 0;
	}
	TestEqual(TEXT("each stands in its spot, facing its way"), Misplaced, 0);
	TestEqual(TEXT("standing, not a body"), Moving, 0);

	// The same seed parks the same cars; another, others.
	UDreamCityTrafficComponent* Again = TrafficIn(World.Get(), *City);
	UDreamCityTrafficComponent* Other = TrafficIn(World.Get(), *City, 1);
	Again->bActors = false;
	Other->bActors = false;
	Again->TickComponent(Frame, LEVELTICK_All, nullptr);
	Other->TickComponent(Frame, LEVELTICK_All, nullptr);
	int32 Differs = 0;
	int32 DiffersOther = 0;
	for (int32 Spot = 0; Spot < Spots.Num(); ++Spot)
	{
		Differs += Again->IsParked(Spot) != Traffic->IsParked(Spot) ? 1 : 0;
		DiffersOther += Other->IsParked(Spot) != Traffic->IsParked(Spot) ? 1 : 0;
	}
	TestEqual(TEXT("the same seed parks the same cars"), Differs, 0);
	TestTrue(TEXT("another seed, others"), DiffersOther > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficParkedTouchTest, "DreamCity.Traffic.Parked.ACarTouchedIsABodyAndOneTakenIsThePlayers",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficParkedTouchTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	Tick(World, *Traffic, 60);
	const TArray<int32> Actors = SpotsWithActors(*Traffic, *City);
	if (!TestTrue(TEXT("parked cars near the viewer are actors"), Actors.Num() >= 2))
	{
		return true;
	}

	// A crate thrown at the first, from its side.
	const int32 Hit = Actors[0];
	ADreamCityVehicle* Car = Cast<ADreamCityVehicle>(Traffic->GetParkedActor(Hit));
	const FVector Side = City->Traffic.Parking[Hit].Direction.Cross(FVector::UpVector);
	AStaticMeshActor* Crate = World.Get().SpawnActor<AStaticMeshActor>(Car->GetActorLocation() + Side * 400.0 + FVector(0.0, 0.0, 80.0), FRotator::ZeroRotator);
	Crate->SetMobility(EComponentMobility::Movable);
	Crate->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Crate->GetStaticMeshComponent()->SetSimulatePhysics(true);
	Crate->GetStaticMeshComponent()->SetEnableGravity(false);
	Crate->GetStaticMeshComponent()->SetPhysicsLinearVelocity(-Side * 800.0);
	Tick(World, *Traffic, 60);
	TestTrue(TEXT("touched by something moving, it is a body"), IsValid(Car) && Car->GetMode() == EDreamCityVehicleMode::Physics);
	TestFalse(TEXT("its spot empty from then on"), Traffic->IsParked(Hit) || Traffic->GetParkedActor(Hit) != nullptr);

	// The second taken by a player: a body, theirs.
	const int32 Kept = Actors[1];
	ADreamCityVehicle* Mine = Cast<ADreamCityVehicle>(Traffic->GetParkedActor(Kept));
	if (!TestNotNull(TEXT("the second still stands there"), Mine))
	{
		return true;
	}
	TestTrue(TEXT("found near where it stands"), Traffic->FindVehicleNear(Mine->GetActorLocation(), 100.0) == Mine);
	TestTrue(TEXT("a player takes it"), Traffic->TakeVehicle(Mine));
	Tick(World, *Traffic, 30);
	TestTrue(TEXT("a body, the player's"), Mine->GetMode() == EDreamCityVehicleMode::Physics && Traffic->FindVehicleNear(Mine->GetActorLocation(), 100.0) != Mine);
	TestFalse(TEXT("its spot empty"), Traffic->IsParked(Kept));
	return true;
}

#endif
