// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityReserves.h"

#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLog.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "LevelInstance/LevelInstanceActor.h"
#include "Misc/PackageName.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#include "WorldPartition/WorldPartitionHelpers.h"

namespace DreamCityReservesPrivate
{
	const TCHAR* const TagPrefix = TEXT("DreamCityReserve:");

	FString TagPrefixOf(const UDreamCityData& Data)
	{
		return TagPrefix + Data.GetOutermost()->GetName() + TEXT(":");
	}
}

namespace DreamCityEditor
{
	FName ReserveTag(const UDreamCityData& Data, const FName Reserve)
	{
		return FName(DreamCityReservesPrivate::TagPrefixOf(Data) + Reserve.ToString());
	}

	FDreamCityReservesPlaced PlaceReserves(UWorld& World, const UDreamCityData& Data)
	{
		using namespace DreamCityReservesPrivate;
		FDreamCityReservesPlaced Result;
		const FString Prefix = TagPrefixOf(Data);
		const auto IsOurs = [&Prefix](const TArray<FName>& Tags)
		{
			return Tags.ContainsByPredicate([&Prefix](const FName Tag) { return Tag.ToString().StartsWith(Prefix); });
		};

		// In a partitioned map, the city's level instances are loaded first, wherever they stand, so they are found.
		if (UWorldPartition* Partition = World.GetWorldPartition())
		{
			FWorldPartitionHelpers::ForEachActorDescInstance<ALevelInstance>(Partition, [Partition, &Result, &IsOurs](const FWorldPartitionActorDescInstance* Desc)
			{
				if (IsOurs(Desc->GetTags()))
				{
					Result.Loaded.Emplace(Partition, Desc->GetGuid());
				}
				return true;
			});
		}
		TMap<FName, ALevelInstance*> Standing;
		for (TActorIterator<ALevelInstance> It(&World); It; ++It)
		{
			for (const FName Tag : It->Tags)
			{
				if (Tag.ToString().StartsWith(Prefix))
				{
					Standing.Add(Tag, *It);
				}
			}
		}

		TSet<FName> Reserved;
		for (const FDreamCityReserve& Reserve : Data.Reserves)
		{
			const FName Tag = ReserveTag(Data, Reserve.Id);
			Reserved.Add(Tag);
			if (ALevelInstance* const* Found = Standing.Find(Tag))
			{
				// Only moved: what it is an instance of, and what is in that, stay as they are.
				if (!(*Found)->GetActorTransform().Equals(Reserve.Transform, 0.01))
				{
					(*Found)->Modify();
					(*Found)->SetActorTransform(Reserve.Transform);
					++Result.Moved;
				}
				continue;
			}
			if (Reserve.Level.IsNull() || !FPackageName::DoesPackageExist(Reserve.Level.GetLongPackageName()))
			{
				Result.Missing.Add(Reserve.Id);
				UE_LOG(LogDreamCity, Warning, TEXT("%s: reserve %s names level %s, which is not there: no level instance stands on its lot"),
					DreamCity::DctCodes::ReserveLevelMissing, *Reserve.Id.ToString(), *Reserve.Level.ToString());
				continue;
			}
			FActorSpawnParameters Parameters;
			Parameters.bDeferConstruction = true;
			ALevelInstance* Instance = World.SpawnActor<ALevelInstance>(ALevelInstance::StaticClass(), Reserve.Transform, Parameters);
			if (!Instance)
			{
				continue;
			}
			Instance->SetWorldAsset(TSoftObjectPtr<UWorld>(Reserve.Level));
			Instance->Tags.Add(Tag);
#if WITH_EDITOR
			Instance->SetActorLabel(FString::Printf(TEXT("%s_%s"), *Data.City, *Reserve.Id.ToString()));
#endif
			Instance->FinishSpawning(Reserve.Transform);
			++Result.Placed;
		}
		for (const TPair<FName, ALevelInstance*>& Each : Standing)
		{
			if (!Reserved.Contains(Each.Key))
			{
				const FName Id(Each.Key.ToString().RightChop(Prefix.Len()));
				Result.Gone.Add(Id);
				UE_LOG(LogDreamCity, Warning, TEXT("%s: the city no longer reserves %s; its level instance %s is left where it stands: delete it by hand if it is not wanted"),
					DreamCity::DctCodes::ReserveGone, *Id.ToString(), *Each.Value->GetActorNameOrLabel());
			}
		}
		return Result;
	}
}
