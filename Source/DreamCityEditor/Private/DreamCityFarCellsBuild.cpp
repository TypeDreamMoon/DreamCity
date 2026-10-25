// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarCellsBuild.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFarCells.h"
#include "DreamCityRuntimeComponent.h"
#include "HAL/PlatformTime.h"
#include "Logging/MessageLog.h"
#include "Misc/ScopedSlowTask.h"

#define LOCTEXT_NAMESPACE "DreamCityFarCells"

namespace DreamCityEditor
{
	double FarCellSizeOf(const ADreamCityActor& Actor)
	{
		if (const UDreamCityRuntimeComponent* Runtime = Actor.FindComponentByClass<UDreamCityRuntimeComponent>())
		{
			return Runtime->CellSize;
		}
		if (Actor.City && Actor.City->FarCellSize > 0.0)
		{
			return Actor.City->FarCellSize;
		}
		return GetDefault<UDreamCityRuntimeComponent>()->CellSize;
	}

	int32 BuildFarCells(ADreamCityActor& Actor)
	{
		FMessageLog Log(TEXT("DreamCity"));
		const FText Label = FText::FromString(Actor.GetActorLabel());
		UDreamCityData* City = Actor.City;
		if (!City)
		{
			Log.Error(FText::Format(LOCTEXT("NoCity", "{0}: compile the city before building its far cells."), Label));
			Log.Open(EMessageSeverity::Error);
			return 0;
		}
		const double CellSize = FarCellSizeOf(Actor);
		FScopedSlowTask Task(1, FText::Format(LOCTEXT("Building", "Building {0}'s far cells"), FText::FromString(City->City)));
		Task.MakeDialog();
		Task.EnterProgressFrame(1);
		const double Started = FPlatformTime::Seconds();
		City->Modify();
		const int32 Made = DreamCity::Project::MakeFarCells(*City, CellSize);
		City->MarkPackageDirty();
		int32 Triangles = 0;
		for (const FDreamCityFarCell& Far : City->FarCells)
		{
			Triangles += Far.Mesh.Indices.Num() / 3;
		}
		Log.Info(FText::Format(LOCTEXT("Built", "{0}: {1} far cells of {2} m, {3} triangles, in {4} s."), Label, Made,
			FText::AsNumber(FMath::RoundToInt32(CellSize / 100.0)), Triangles, FText::AsNumber(FMath::RoundToInt(FPlatformTime::Seconds() - Started))));
		Log.Notify(FText::Format(LOCTEXT("Notify", "Built {0} far cells"), Made), EMessageSeverity::Info, true);
		return Made;
	}
}

#undef LOCTEXT_NAMESPACE
