// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityPlotClaims.h"
#include "DreamCityPlotActor.h"
#include "DreamCityReevaluation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ObjectKey.h"

namespace DreamCityPlotWatchPrivate
{
	/** The cities each plot was for when it last changed, so that a plot given another city still remakes the one it left. */
	TMap<FObjectKey, TArray<TWeakObjectPtr<ADreamCityActor>>> LastServed;
}

namespace DreamCityEditor
{
	int32 PlotChanged(const ADreamCityPlotActor& Plot, const bool bInteractive)
	{
		using namespace DreamCityPlotWatchPrivate;
		Plot.RefreshDrawing();
		// A plot claiming a lot is no landmark: the city does not read it, it follows the city -- but for one reshaping its lot,
		// whose footprint, let go of, is the lot's outline in the city's overrides.
		if (Plot.IsClaimed())
		{
			return Plot.IsReshaping() && !bInteractive && ReshapeFromPlot(Plot) ? 1 : 0;
		}
		for (auto It = LastServed.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr())
			{
				It.RemoveCurrent();
			}
		}
		const UWorld* World = Plot.GetWorld();
		if (!World || World->WorldType != EWorldType::Editor)
		{
			return 0;
		}
		TArray<TWeakObjectPtr<ADreamCityActor>>& Served = LastServed.FindOrAdd(&Plot);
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
			if (Plot.Serves(*It))
			{
				Served.Add(*It);
				ToMake.AddUnique(*It);
			}
		}
		// A plot is read the way a spline is: by cities that follow their level, compiled once, and while it is dragged only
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
