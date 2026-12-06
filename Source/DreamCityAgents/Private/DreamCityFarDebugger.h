// Copyright DreamMoon. All Rights Reserved.

#pragma once

#if WITH_GAMEPLAY_DEBUGGER

#include "CoreMinimal.h"
#include "GameplayDebuggerCategory.h"

/**
 * The gameplay debugger's Dream City Far category (Far.md, What it costs): each baked city's far view -- the quality it is
 * drawn at and its budget there, what each layer draws and holds, the cells drawn, its game thread's time -- and the GPU
 * time DreamCity.Far.Measure found each comparison takes, as far as it may be trusted.
 */
class FDreamCityFarDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FDreamCityFarDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void CollectData(APlayerController* OwnerPC, AActor* DebugActor) override;
};

#endif
