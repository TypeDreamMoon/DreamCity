// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarNear.h"

#include "DreamCityFarComponent.h"
#include "DreamCityLog.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace DreamCityFarNearPrivate
{
	TAutoConsoleVariable<float> CVarNearRange(TEXT("DreamCity.Far.NearRange"), -1.0f,
		TEXT("How far about each player a world's cells are drawn in full, m (Far.md, Its settings): 0 as far as the map loads them; under 0 as the project says (Dream City Far View). More costs memory, and loading as the player moves."),
		ECVF_Default);
}

namespace DreamCity::Far
{
	float NearRangeOf(const float Game, const float Project)
	{
		return FMath::Max(Game >= 0.0f ? Game : Project, 0.0f);
	}

	float NearRangeNow()
	{
		return NearRangeOf(DreamCityFarNearPrivate::CVarNearRange.GetValueOnGameThread(), GetDefault<UDreamCityFarSettings>()->NearRange);
	}

	FWorldPartitionStreamingSource NearSourceOf(const FVector& View, const FRotator& Facing, const float Range, const int32 Player)
	{
		FWorldPartitionStreamingSource Source(FName(*FString::Printf(TEXT("DreamCityNear%d"), Player)), View, Facing, EStreamingSourceTargetState::Activated,
			/*bBlockOnSlowLoading*/ false, EStreamingSourcePriority::Default, /*bRemote*/ false);
		FStreamingSourceShape& Shape = Source.Shapes.AddDefaulted_GetRef();
		Shape.bUseGridLoadingRange = false;
		Shape.Radius = Range * 100.0f;
		return Source;
	}
}

bool UDreamCityFarNearSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityFarNearSubsystem::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (UWorldPartitionSubsystem* Partition = World.GetSubsystem<UWorldPartitionSubsystem>())
	{
		Partition->RegisterStreamingSourceProvider(this);
		bRegistered = true;
	}
}

void UDreamCityFarNearSubsystem::Deinitialize()
{
	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (UWorldPartitionSubsystem* Partition = World->GetSubsystem<UWorldPartitionSubsystem>())
			{
				Partition->UnregisterStreamingSourceProvider(this);
			}
		}
		bRegistered = false;
	}
	Super::Deinitialize();
}

bool UDreamCityFarNearSubsystem::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& Sources) const
{
	const float Range = DreamCity::Far::NearRangeNow();
	const UWorld* World = GetWorld();
	if (Range <= 0.0f || !World)
	{
		return false;
	}
	if (!World->IsPartitionedWorld())
	{
		if (!bToldNoPartition)
		{
			bToldNoPartition = true;
			UE_LOG(LogDreamCity, Warning, TEXT("DCF1012: %s has no world partition: its near range (DreamCity.Far.NearRange %.0f m) loads nothing more"), *World->GetName(), Range);
		}
		return false;
	}
	bool bAny = false;
	int32 Player = 0;
	for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		if (!Controller || !Controller->IsLocalController())
		{
			continue;
		}
		FVector Location;
		FRotator Rotation;
		Controller->GetPlayerViewPoint(Location, Rotation);
		Sources.Add(DreamCity::Far::NearSourceOf(Location, Rotation, Range, Player++));
		bAny = true;
	}
	return bAny;
}
