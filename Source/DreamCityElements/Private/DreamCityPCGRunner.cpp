// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPCGRunner.h"

#include "Async/TaskGraphInterfaces.h"
#include "Data/PCGBasePointData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "PCGComponent.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGSettings.h"
#include "UObject/Package.h"

namespace DreamCityPCGRunnerPrivate
{
	UWorld* FindEditorWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Editor && Context.World())
			{
				return Context.World();
			}
		}
		return nullptr;
	}
}

TArray<const UPCGBasePointData*> FDreamCityPCGRun::PointsOn(const FName Pin) const
{
	TArray<const UPCGBasePointData*> Result;
	for (const FPCGTaggedData& Tagged : Output.TaggedData)
	{
		if (Tagged.Pin == Pin)
		{
			if (const UPCGBasePointData* Points = Cast<UPCGBasePointData>(Tagged.Data))
			{
				Result.Add(Points);
			}
		}
	}
	return Result;
}

void FDreamCityPCGRunner::AddInput(FPCGDataCollection& Collection, const FName Pin, const UPCGData* Data)
{
	FPCGTaggedData& Tagged = Collection.TaggedData.Emplace_GetRef();
	Tagged.Data = Data;
	Tagged.Pin = Pin;
}

FDreamCityPCGRunner::FDreamCityPCGRunner(const EWorldSource InSource)
{
	check(IsInGameThread());
	CreateExecutionSource(InSource);
}

FDreamCityPCGRunner::~FDreamCityPCGRunner()
{
	if (AActor* Owner = Actor.Get())
	{
		if (UWorld* World = Owner->GetWorld())
		{
			World->DestroyActor(Owner);
		}
	}
	Component.Reset();
	Actor.Reset();
	if (UWorld* World = OwnedWorld.Get())
	{
		World->DestroyWorld(/*bInformEngineOfWorld=*/false);
		OwnedWorld.Reset();
	}
}

void FDreamCityPCGRunner::CreateExecutionSource(const EWorldSource InSource)
{
	UWorld* World = InSource == EWorldSource::PreferEditor ? DreamCityPCGRunnerPrivate::FindEditorWorld() : nullptr;
	if (!World)
	{
		// The source only has to answer GetWorld(), so the world needs no scene, physics, navigation or audio.
		const FWorldInitializationValues Values = FWorldInitializationValues()
			.InitializeScenes(false)
			.AllowAudioPlayback(false)
			.RequiresHitProxies(false)
			.CreatePhysicsScene(false)
			.CreateNavigation(false)
			.CreateAISystem(false)
			.ShouldSimulatePhysics(false)
			.EnableTraceCollision(false)
			.SetTransactional(false)
			.CreateFXSystem(false)
			.CreateWorldPartition(false);
		const FName Name = MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("DreamCityPCGRunnerWorld"));
		World = UWorld::CreateWorld(EWorldType::Inactive, /*bInformEngineOfWorld=*/false, Name, GetTransientPackage(), /*bAddToRoot=*/false,
			ERHIFeatureLevel::Num, &Values);
		OwnedWorld.Reset(World);
	}
	check(World);

	// Transient and out of the outliner: running elements must never dirty the level it borrows.
	FActorSpawnParameters Parameters;
	Parameters.ObjectFlags = RF_Transient;
#if WITH_EDITOR
	Parameters.bHideFromSceneOutliner = true;
	Parameters.bTemporaryEditorActor = true;
#endif
	AActor* Spawned = World->SpawnActor<AActor>(AActor::StaticClass(), Parameters);
	check(Spawned);
	Actor.Reset(Spawned);

	// Never registered: a registered PCG component announces itself to the world's PCG subsystem, and the
	// context needs nothing from it but a way to its world.
	UPCGComponent* Created = NewObject<UPCGComponent>(Spawned, TEXT("DreamCityPCGRunnerSource"), RF_Transient);
	Created->SetIsPartitioned(false);
	Component.Reset(Created);
}

FDreamCityPCGRun FDreamCityPCGRunner::Run(UPCGSettings* Settings, const FPCGDataCollection& Inputs, const double TimeoutSeconds, const UPCGNode* Node)
{
	check(IsInGameThread());
	check(Settings);

	FDreamCityPCGRun Result;
	FPCGDataCollection InputData = Inputs;
	AddInput(InputData, TEXT("Settings"), Settings);

	const FPCGElementPtr Element = Settings->GetElement();
	FPCGContext* Context = Element->Initialize(FPCGInitializeElementParams(&InputData, Component.Get(), Node));
	check(Context);
	// Contexts that own a handle (every PCGEx context does) must go through Release, not delete.
	ON_SCOPE_EXIT
	{
		FPCGContext::Release(Context);
	};
	Context->InitializeSettings();
	Context->AsyncState.NumAvailableTasks = 1;

	const double Started = FPlatformTime::Seconds();
	while (true)
	{
		if (FPlatformTime::Seconds() - Started > TimeoutSeconds)
		{
			Result.Seconds = FPlatformTime::Seconds() - Started;
			return Result;
		}
		// A paused context is waiting on its own async tasks, which may still be moving their results into the
		// output; they unpause it when they are done. PCG's executor never runs a paused context, and neither
		// may this loop: executing it now would validate an output array a worker is still filling. Some PCGEx
		// work is sent back to the game thread -- this thread -- so run whatever is queued there, or an element
		// waiting on it would never wake.
		if (Context->bIsPaused)
		{
			FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
			FPlatformProcess::Sleep(0.0005f);
			continue;
		}
		++Result.ExecuteCalls;
		if (Element->Execute(Context))
		{
			break;
		}
	}
	Result.Seconds = FPlatformTime::Seconds() - Started;
	Result.bCompleted = true;
	Result.Output = Context->OutputData;
	for (const FPCGTaggedData& Tagged : Result.Output.TaggedData)
	{
		if (Tagged.Data)
		{
			Result.Keep.Emplace(Tagged.Data.Get());
		}
	}
	return Result;
}
