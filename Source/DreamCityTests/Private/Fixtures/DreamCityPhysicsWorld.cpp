// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityPhysicsWorld.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

namespace DreamCityTests
{
	FPhysicsWorld::FPhysicsWorld()
	{
		FrameCounter = GFrameCounter;
		const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true).EnableTraceCollision(true);
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, -50.0), FRotator::ZeroRotator);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->SetActorScale3D(FVector(400.0, 400.0, 1.0));
	}

	FPhysicsWorld::~FPhysicsWorld()
	{
		GEngine->DestroyWorldContext(World);
		World->DestroyWorld(false);
		GFrameCounter = FrameCounter;
	}

	void FPhysicsWorld::Tick(const float DeltaSeconds)
	{
		World->Tick(LEVELTICK_All, DeltaSeconds);
		++GFrameCounter;
	}
}
