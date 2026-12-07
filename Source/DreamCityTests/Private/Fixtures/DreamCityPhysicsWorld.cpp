// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityPhysicsWorld.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"

namespace DreamCityTests
{
	FPhysicsWorld::FPhysicsWorld(const bool bPlayed)
	{
		FrameCounter = GFrameCounter;
		const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true).EnableTraceCollision(true);
		// The city's own parts: no bridge to another plugin's time, weather, wind or leaves where the project has one
		// (DreamCityDynamicWorld), whose tests are its own.
		IConsoleVariable* Bridge = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.DynamicWorld"));
		const int32 BridgeWas = Bridge ? Bridge->GetInt() : 0;
		if (Bridge)
		{
			Bridge->Set(0, ECVF_SetByCode);
		}
		World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
		if (Bridge)
		{
			Bridge->Set(BridgeWas, ECVF_SetByCode);
		}
		GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.0, 0.0, -50.0), FRotator::ZeroRotator);
		Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Floor->SetActorScale3D(FVector(400.0, 400.0, 1.0));
		if (bPlayed)
		{
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			// With no game mode, nothing tells the actors play has begun: what a game state does, done here.
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}
	}

	FPhysicsWorld::~FPhysicsWorld()
	{
		if (World->HasBegunPlay())
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
		}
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
