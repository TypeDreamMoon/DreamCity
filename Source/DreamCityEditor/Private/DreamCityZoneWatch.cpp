// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityReevaluation.h"
#include "DreamCityZoneActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ObjectKey.h"

namespace DreamCityZoneWatchPrivate
{
	/** The cities each zone was for when it last changed, so that a zone given another city still remakes the one it left. */
	TMap<FObjectKey, TArray<TWeakObjectPtr<ADreamCityActor>>> LastServed;
}

namespace DreamCityEditor
{
	using namespace DreamCityZoneWatchPrivate;

	int32 ZoneChanged(const ADreamCityZoneActor& Zone, const bool bInteractive)
	{
		for (auto It = LastServed.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		const UWorld* World = Zone.GetWorld();
		if (!World || World->WorldType != EWorldType::Editor)
		{
			return 0;
		}
		TArray<TWeakObjectPtr<ADreamCityActor>>& Served = LastServed.FindOrAdd(&Zone);
		TArray<ADreamCityActor*> ToMake;
		for (const TWeakObjectPtr<ADreamCityActor>& Before : Served)
		{
			if (ADreamCityActor* City = Before.Get())
			{
				ToMake.AddUnique(City);
			}
		}
		Served.Reset();
		for (TActorIterator<ADreamCityActor> It(const_cast<UWorld*>(World)); It; ++It)
		{
			if (Zone.Serves(*It))
			{
				Served.Add(*It);
				ToMake.AddUnique(*It);
			}
		}
		// A zone is read the way a spline is: by cities that follow their level, compiled once, and while it is dragged only
		// those drawn as previews; a city never compiled has no asset to follow.
		int32 Marked = 0;
		for (ADreamCityActor* City : ToMake)
		{
			if (City->City && !City->bRemakeWhenLevelChanges && !bInteractive)
			{
				DreamCity::Reevaluation::TellUnfollowed(*City);
			}
			if (!City->bRemakeWhenLevelChanges || !City->City || (bInteractive && !City->bPreview))
			{
				continue;
			}
			DreamCity::Reevaluation::MarkDirty(*City);
			++Marked;
		}
		return Marked;
	}
}
