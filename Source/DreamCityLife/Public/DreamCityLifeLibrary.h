// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDirection.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamCityLifeLibrary.generated.h"

/** What a game directs of the city's life in a world, from anywhere (Life.md, Profiles): UDreamCityDirectionSubsystem's, by a
 *  world context. */
UCLASS()
class DREAMCITYLIFE_API UDreamCityLifeLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Every city's people of the world as Profile has them, but a crowd given its own. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext"))
	static void SetCrowdProfile(const UObject* WorldContext, const FDreamCityCrowdProfile& Profile);

	/** No stimuli taken until Source pops it as often as it pushed it, and every other source as well. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext", DefaultToSelf = "Source"))
	static void PushReactionsOff(const UObject* WorldContext, const UObject* Source);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext", DefaultToSelf = "Source"))
	static void PopReactionsOff(const UObject* WorldContext, const UObject* Source);

	/** None of the city's people comes within Radius of Center, Source's by Id; with bKeepOut none walks in either, and with
	 *  bClearNow those in it fade from sight. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext", DefaultToSelf = "Source"))
	static void SetNoCrowdArea(const UObject* WorldContext, const UObject* Source, FName Id, FVector Center, float Radius, bool bKeepOut = true, bool bClearNow = false);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext", DefaultToSelf = "Source", AdvancedDisplay = "Id"))
	static void ClearNoCrowdArea(const UObject* WorldContext, const UObject* Source, FName Id = NAME_None);

	/** Those of the city's people in Volume fade from sight and are gone while it stands, Source's. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext", DefaultToSelf = "Source"))
	static void FadeOutCrowd(const UObject* WorldContext, const UObject* Source, const FDreamCityFadeOut& Volume);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Life", meta = (WorldContext = "WorldContext", DefaultToSelf = "Source"))
	static void StopFadeOut(const UObject* WorldContext, const UObject* Source);
};
