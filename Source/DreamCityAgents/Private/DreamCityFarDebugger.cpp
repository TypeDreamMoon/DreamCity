// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFarDebugger.h"

#if WITH_GAMEPLAY_DEBUGGER

#include "DreamCityActor.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarMeasure.h"
#include "DreamCityFarNear.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

FDreamCityFarDebuggerCategory::FDreamCityFarDebuggerCategory()
{
	bShowOnlyWithDebugActor = false;
}

TSharedRef<FGameplayDebuggerCategory> FDreamCityFarDebuggerCategory::MakeInstance()
{
	return MakeShared<FDreamCityFarDebuggerCategory>();
}

void FDreamCityFarDebuggerCategory::CollectData(APlayerController* OwnerPC, AActor* DebugActor)
{
	namespace Far = DreamCity::Far;
	UWorld* World = OwnerPC ? OwnerPC->GetWorld() : nullptr;
	if (!World)
	{
		return;
	}
	constexpr double Megabyte = 1024.0 * 1024.0;
	const TCHAR* const LayerNames[Far::FarLayers] = { TEXT("buildings"), TEXT("ground"), TEXT("lights"), TEXT("traffic") };
	AddTextLine(FString::Printf(TEXT("{white}near range {yellow}%.0f m{white} (0: as the map loads)"), Far::NearRangeNow()));
	bool bAny = false;
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		const UDreamCityFarComponent* View = It->Far;
		if (!View)
		{
			continue;
		}
		bAny = true;
		const int32 Quality = View->GetQuality();
		const Far::FFarBudget Budget = Far::BudgetOf(FMath::Max(Quality, 0));
		AddTextLine(FString::Printf(TEXT("{white}%s: quality {yellow}%d{white} (wanted %d, at most %d); budget %.1f ms in the city, %.1f ms out of it, %.0f MB"),
			*It->GetActorNameOrLabel(), Quality, View->WantedQuality(), View->MaxQuality, Budget.CityMs, Budget.OutsideMs, Budget.Bytes / Megabyte));
		int64 Bytes = 0;
		FString Layers;
		for (int32 Layer = 0; Layer < Far::FarLayers; ++Layer)
		{
			const Far::FFarLayerCost Cost = View->CostOf(static_cast<Far::EFarLayer>(Layer));
			Bytes += Cost.Bytes;
			Layers += FString::Printf(TEXT("%s%s %d (%.1f MB)"), Layers.IsEmpty() ? TEXT("") : TEXT(", "), LayerNames[Layer], Cost.Instances, Cost.Bytes / Megabyte);
		}
		AddTextLine(FString::Printf(TEXT("{white}  %s"), *Layers));
		const bool bOverMemory = Budget.Bytes > 0 && Bytes > Budget.Bytes;
		const bool bOverThread = View->GetTickMs() > Budget.GameThreadMs && Quality > Far::Quality::Off;
		AddTextLine(FString::Printf(TEXT("{white}  memory %s%.1f MB{white}; game thread %s%.3f ms{white}; cells drawn %d, its boxes hidden in %d"),
			bOverMemory ? TEXT("{red}") : TEXT("{green}"), Bytes / Megabyte, bOverThread ? TEXT("{red}") : TEXT("{green}"), View->GetTickMs(),
			View->NumDrawnCells(), View->NumHiddenCells()));
	}
	if (!bAny)
	{
		AddTextLine(TEXT("{grey}no baked city's far view here"));
	}
	const TArray<Far::Measure::FResult>& Results = Far::Measure::Results();
	if (Results.IsEmpty())
	{
		AddTextLine(TEXT("{grey}GPU: not measured in this run (DreamCity.Far.Measure <plan>)"));
		return;
	}
	AddTextLine(TEXT("{white}GPU, as measured (B over A, each segment's quickest tenth of frames):"));
	// The last few, the last last.
	for (int32 Index = FMath::Max(0, Results.Num() - 12); Index < Results.Num(); ++Index)
	{
		const Far::Measure::FResult& Each = Results[Index];
		const Far::Measure::FVerdict& Verdict = Each.Least;
		FString Said;
		if (!Each.Spoilt.IsEmpty())
		{
			Said = FString::Printf(TEXT("{red}spoilt: %s"), *Each.Spoilt);
		}
		else if (Verdict.bTrusted)
		{
			Said = FString::Printf(TEXT("{green}%+.2f ms{white} (spread %.2f, floor %.2f)"), Verdict.Cost, Verdict.Spread, Verdict.Floor);
		}
		else if (Verdict.bBelowFloor)
		{
			Said = FString::Printf(TEXT("{grey}in the noise, under %.2f ms"), 2.0 * Verdict.Floor);
		}
		else
		{
			Said = FString::Printf(TEXT("{red}unsteady{white} (spread %.2f)"), Verdict.Spread);
		}
		AddTextLine(FString::Printf(TEXT("{white}  %s, hour %g, %s: %s"), *Each.Place, Each.Hour, *Each.Compare, *Said));
	}
}

#endif
