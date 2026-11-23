// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCitySpotUser.h"
#include "Engine/DataAsset.h"
#include "Engine/DeveloperSettings.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "SmartObjectDefinition.h"
#include "DreamCitySmartObjects.generated.h"

class UDreamCityData;
class USmartObjectDefinition;
struct FDreamCityInteractionTemplate;

/** What the points near the players as Smart Objects could not be: their warnings say a DCI code. */
DREAMCITYSMARTOBJECTS_API DECLARE_LOG_CATEGORY_EXTERN(LogDreamCitySmartObjects, Log, All);

/** The activity of a point's slot, by its kind: a seat, somewhere to lean, to lie, a use, somewhere to stand; any other
 *  kind's DreamCity.Spot.<Kind> where the project has that tag, else DreamCity.Spot (DCI1020). */
namespace DreamCity::SmartObjects::Tags
{
	DREAMCITYSMARTOBJECTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Spot);
	DREAMCITYSMARTOBJECTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Seat);
	DREAMCITYSMARTOBJECTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Lean);
	DREAMCITYSMARTOBJECTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Lie);
	DREAMCITYSMARTOBJECTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Use);
	DREAMCITYSMARTOBJECTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Stand);
}

/** What a point's slot is used as (its behavior definition, USmartObjectSubsystem::MarkSlotAsOccupied): its kind, the word
 *  its animation goes by and the event it says (Kits.md, Interaction). The animation is the game's to play. */
UCLASS(EditInlineNew)
class DREAMCITYSMARTOBJECTS_API UDreamCitySmartObjectBehavior : public USmartObjectBehaviorDefinition
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName Kind;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FName Anim;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FString Event;
};

/**
 * The Smart Object definitions of a city's points, one for each point of each of its kinds of piece -- a bench's two seats,
 * two -- by DreamCity::SmartObjects::KeyOf; made from a baked city by the DreamCitySmartObjects commandlet, as its kits say
 * now. Each is a slot of one: a point laid along its piece as many times as it fits is a Smart Object each time.
 */
UCLASS(BlueprintType)
class DREAMCITYSMARTOBJECTS_API UDreamCitySmartObjectDefinitions : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Dream City")
	TMap<FString, TObjectPtr<USmartObjectDefinition>> Definitions;

	/** The definition of a template's Point-th point; null for none. */
	const USmartObjectDefinition* Find(const FDreamCityInteractionTemplate& Template, int32 Point) const;
};

/** How a game's points near the players are Smart Objects (Project Settings > Plugins > Dream City Smart Objects). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Smart Objects"))
class DREAMCITYSMARTOBJECTS_API UDreamCitySmartObjectsSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** The definitions the points are made of; none, and nothing is made (DCI1024). */
	UPROPERTY(Config, EditAnywhere, Category = "Dream City")
	TSoftObjectPtr<UDreamCitySmartObjectDefinitions> Definitions;

	/** How far round each player, across the ground, a point is a Smart Object, cm. Every one within it is found by each
	 *  search of the engine's that reaches it: the further it is, the more each search has to go through. */
	UPROPERTY(Config, EditAnywhere, Category = "Dream City", meta = (ClampMin = "500", ClampMax = "10000", Units = "cm"))
	double Radius = 4000.0;

	/** At most so many made a frame; those left made the next. */
	UPROPERTY(Config, EditAnywhere, Category = "Dream City", meta = (ClampMin = "1", ClampMax = "500"))
	int32 MaxPerFrame = 50;

	virtual FName GetCategoryName() const override
	{
		return TEXT("Plugins");
	}
};

/** What a point's Smart Object is of (its owner data, USmartObjectSubsystem::GetOwnerData): the city, the point as the
 *  world's interaction knows it, the piece, and which of its kind's points. */
USTRUCT(BlueprintType)
struct DREAMCITYSMARTOBJECTS_API FDreamCitySmartObjectOwner
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<const UDreamCityData> City;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FDreamCitySpotRef Spot;

	UPROPERTY()
	FDreamCityId Piece;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Point = INDEX_NONE;
};

/** The user data a game claims a point's slot with to say who claims it as Dream City knows them -- a player, someone of a
 *  cast. Claimed with an actor's (FSmartObjectActorUserData), a game's character of that actor; with neither, one of the
 *  slot's own. */
USTRUCT(BlueprintType)
struct DREAMCITYSMARTOBJECTS_API FDreamCitySmartObjectUser
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Dream City")
	FDreamCitySpotUser User;
};

/** The user data Dream City claims a slot with for whoever holds its point otherwise -- someone of a crowd, or anyone not
 *  using the Smart Objects: the slot is shown claimed, and taken by nobody through them. */
USTRUCT()
struct DREAMCITYSMARTOBJECTS_API FDreamCitySmartObjectMirror
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Unused = 0;
};

namespace DreamCity::SmartObjects
{
	/** "Kit|Slot|2|seat": a template's point by its kit, slot, which of its points and its kind; a grammar's -- of no kit nor
	 *  slot -- by its kind. */
	DREAMCITYSMARTOBJECTS_API FString KeyOf(const FDreamCityInteractionTemplate& Template, int32 Point);

	/** The activity tag of a kind of point (DreamCity::SmartObjects::Tags); bKnown false where the project has none of its own. */
	DREAMCITYSMARTOBJECTS_API FGameplayTag TagOf(FName Kind, bool& bKnown);

	/** A template's Point-th point as a definition of one slot, at the point's own place facing its way, with a way in from
	 *  each side it is come to from, made in Outer as Name. Null where it has no such point. */
	DREAMCITYSMARTOBJECTS_API USmartObjectDefinition* MakeDefinition(const FDreamCityInteractionTemplate& Template, int32 Point, UObject* Outer, FName Name);

	/** Every point of every kind of piece of City's, each once: its template, which of its points, and its key. */
	DREAMCITYSMARTOBJECTS_API void ForEachPoint(const UDreamCityData& City, TFunctionRef<void(const FDreamCityInteractionTemplate& Template, int32 Point, const FString& Key)> Do);
}
