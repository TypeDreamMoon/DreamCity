// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"
#include "DreamCityOccupancy.h"
#include "DreamCitySpotUser.h"
#include "NativeGameplayTags.h"
#include "DreamCityInteractionEvents.generated.h"

class AActor;
class UActorComponent;
class UDreamCityData;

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

	/** Someone at a point of the kind use -- a machine, a cash point, a bin, a door's -- in use: told after Taken, with its tags,
	 *  its lot and what that is for, its shop's brand; and told again under the tag its own Event names, where it names one. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SpotUsed);

	/** A piece of a city's hit hard enough to move -- by a vehicle, by anything fast -- and set going as its react says: Location
	 *  where it was hit, Actor what hit it, Payload an FDreamCityPieceEvent. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PieceKnocked);

	/** The same, kicked or pushed by someone on foot. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PieceKicked);

	/** A piece bent by what hit it, drawn with its bent mesh where it stands. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PieceBent);

	/** A piece broken by what hit it: what is left of it drawn where it stood, or nothing, and its pieces flung
	 *  (FDreamCityPieceEvent::Flung). A door broken open is told opened, forced (DreamCity.Event.Door.Opened). */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PieceBroken);

	/** A piece taken up from where it stood -- carried, Location where it is taken up, Actor who took it where they are an actor
	 *  -- or put away into a game's keeping (FDreamCityPieceEvent::bStowed); and one put down, come to rest thrown, or placed
	 *  again, Location where it is now. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PieceTaken);
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PieceMoved);

	/** A door beginning to open -- a curtain gone through -- Location the door, Actor who opened it where they are an actor,
	 *  Payload an FDreamCityDoorEvent; shut; and kept shut to whoever would have opened it, its lock saying no, with why. */
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DoorOpened);
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DoorClosed);
	DREAMCITYINTERACTION_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(DoorRefused);
}

/** What the events of a city's pieces say (DreamCity.Event.Piece.*). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityPieceEvent
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<const UDreamCityData> City;

	/** Its identity, and its item (FDreamCityInteractionItems) where it is one; INDEX_NONE where not. */
	UPROPERTY()
	FDreamCityId Piece;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Item = INDEX_NONE;

	/** What did it, where it is an actor -- a vehicle, a player -- and how fast it came, cm/s; how the piece went. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<AActor> By;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Velocity = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityPieceReaction Reaction = EDreamCityPieceReaction::Unsaid;

	/** Taken: who carries it, or carried it as it was put away; and whether it was put away rather than taken up. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCitySpotUser Holder;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bStowed = false;

	/** Broken: how many of the pieces it breaks into were flung. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Flung = 0;
};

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

	/** For Used: the point's own tags, and the tag its Event names -- none where it names none, or one not registered. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FName> Tags;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FGameplayTag Event;

	/** For Used: the lot its piece stands on, what the lot is for, and the brand of its shop where it is one; none where its
	 *  piece stands by a street, or the point is a component's. */
	UPROPERTY()
	FDreamCityId Lot;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Use;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Brand;
};
