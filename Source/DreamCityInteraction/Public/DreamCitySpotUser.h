// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtrTemplates.h"
#include "DreamCitySpotUser.generated.h"

/** The interaction's log: what a save could not take back, what a point component lacks. Its warnings say a DCI code. */
DREAMCITYINTERACTION_API DECLARE_LOG_CATEGORY_EXTERN(LogDreamCityInteraction, Log, All);

/**
 * One point someone uses, as the world's interaction knows it while it runs: of what -- a city's items, or a point component
 * -- by Source, the number the interaction gave it as it came; of which of a city's items, Item; and which of its points,
 * Point, in the order DreamCity::Interaction::SpotsOf lays them, or a component lays its own. Good for as long as its source
 * is: a city baked again, or a component gone, and what was held of it is let go. What a save keeps is the piece's identity
 * and Point instead.
 */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySpotRef
{
	GENERATED_BODY()

	/** 0 for no point. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Source = 0;

	/** Of a city, the item (FDreamCityInteractionItems); of a point component, 0. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Item = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Point = INDEX_NONE;

	FDreamCitySpotRef() = default;

	FDreamCitySpotRef(const int32 InSource, const int32 InItem, const int32 InPoint)
		: Source(InSource)
		, Item(InItem)
		, Point(InPoint)
	{
	}

	bool IsValid() const
	{
		return Source != 0 && Item >= 0 && Point >= 0;
	}

	bool operator==(const FDreamCitySpotRef& Other) const = default;

	/** By source, item and point: the order the interaction settles what is the same for everyone in. */
	bool operator<(const FDreamCitySpotRef& Other) const
	{
		return Source != Other.Source ? Source < Other.Source : Item != Other.Item ? Item < Other.Item : Point < Other.Point;
	}

	/** "3/120/1": source, item, point. */
	FString ToString() const;

	friend uint32 GetTypeHash(const FDreamCitySpotRef& Ref)
	{
		return HashCombineFast(HashCombineFast(::GetTypeHash(Ref.Source), ::GetTypeHash(Ref.Item)), ::GetTypeHash(Ref.Point));
	}
};

/**
 * Who uses a point, from the least to the most of them: someone of a crowd, a game's own character, someone of a story -- a
 * crowd's cast -- and a player. One above another takes a point the other has only reserved; a point in use is nobody else's,
 * whoever they are.
 */
UENUM(BlueprintType)
enum class EDreamCitySpotUserKind : uint8
{
	None,

	/** Someone of a crowd: Object the crowd, Number theirs in it. */
	Person,

	/** A game's own character, none of the city's: Name the id the game gives it, or, with none, Object its actor. */
	Npc,

	/** Someone of a crowd's cast (DreamCityCast.h): Name theirs. */
	CastMember,

	/** A local player: Number their index among the players. */
	Player,
};

/** Someone who uses a point (EDreamCitySpotUserKind): told apart by what their kind says they are known by. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySpotUser
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCitySpotUserKind Kind = EDreamCitySpotUserKind::None;

	/** A player's index; a person's Number in their crowd. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Number = INDEX_NONE;

	/** Someone of a cast's name; a game's character's id. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Name;

	/** A person's crowd; a game's character with no id, its actor. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TWeakObjectPtr<UObject> Object;

	static FDreamCitySpotUser OfPlayer(int32 Index);
	static FDreamCitySpotUser OfCast(FName Name);
	static FDreamCitySpotUser OfNpc(FName Id, UObject* Actor = nullptr);
	static FDreamCitySpotUser OfPerson(const UObject* Crowd, int32 Number);

	bool IsValid() const
	{
		return Kind != EDreamCitySpotUserKind::None;
	}

	/** How much they come before others: a higher one takes what a lower one only reserved. */
	uint8 Priority() const
	{
		return static_cast<uint8>(Kind);
	}

	/** Whether a save keeps what they hold: a player's, a cast's, and a game's character's that has an id. A crowd's people are
	 *  made again as a save is taken back, and so is what they hold. */
	bool IsKept() const;

	/** The same one: of the same kind and known by the same, as their kind says. */
	bool operator==(const FDreamCitySpotUser& Other) const;

	/** "player 0", "person 12", "cast Aiko", "npc Guard". */
	FString ToString() const;

	friend DREAMCITYINTERACTION_API uint32 GetTypeHash(const FDreamCitySpotUser& User);
};
