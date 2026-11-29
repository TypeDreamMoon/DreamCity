// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityQuerySubsystem.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "DreamCityQueryLibrary.generated.h"

/** What a game's Blueprints -- its debug panel, its story -- ask of its cities (Query.md): UDreamCityQuerySubsystem's answers. */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityQueryLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Where in the world's cities Location is: its city, district, block, lot and address. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static FDreamCityPlaceInfo WhereIs(const UObject* WorldContext, FVector Location);

	/** Where the first player's pawn stands -- at its feet. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static FDreamCityPlaceInfo WhereAmI(const UObject* WorldContext);

	/** The place as WhereAmI says it, a line each. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query")
	static FString PlaceToString(const FDreamCityPlaceInfo& Place);

	/** Takes the first player's pawn to Place, X and Y in metres, onto the ground there once it is loaded
	 *  (DreamCity.Debug.GoTo). Whether it goes. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static bool TeleportTo(const UObject* WorldContext, FVector2D Place);
};
