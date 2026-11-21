// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityOccupancy.h"
#include "DreamCitySpotUser.h"
#include "NativeGameplayTags.h"
#include "DreamCityInteractionEvents.generated.h"

class UActorComponent;

/** What happens at the points someone uses, told among the city's agents' events (DreamCityAgentEvents.h): Location the point,
 *  Actor who it is about where they are an actor, Payload an FDreamCitySpotEvent. */
namespace DreamCity::Tags
{
	/** Someone sat down, leant, lay or stood at a point: what they reserved, or took straight away, in use. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SpotTaken);

	/** Someone let go of a point, or their reservation of it ran out (Why Expired). */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SpotFreed);

	/** Someone's reservation taken by someone before them: told of the one put off. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SpotBumped);

	/** A point gone from under whoever held it -- its piece knocked over or put off, its component gone: told of them. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SpotLost);
}

/** What the events of the points say (DreamCity.Event.Spot.*). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySpotEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCitySpotRef Spot;

	/** Its kind: seat, lean, lie, use, stand, or a game's. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Kind;

	/** Whom it is about. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCitySpotUser User;

	/** Why they hold it no more, for Freed (Released or Expired), Bumped and Lost. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCitySpotLoss Why = EDreamCitySpotLoss::Released;

	/** Of a city's piece, its identity; of a point component, it. */
	UPROPERTY()
	FDreamCityId Piece;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<UActorComponent> Component;
};
