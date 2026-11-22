// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityShop.generated.h"

/**
 * A shop: its lot's, and which of the lot's shops it is. A lot has one shop -- DreamCity::Brands::Assign gives it one category
 * and one brand -- so its Index is 0; Index is for a lot whose street front is shared among shops. What a save, a state table
 * or a room keeps a shop by, never an index into a city's lists, which a bake again may number otherwise -- kept in a game's save
 * too, as FDreamCityId is. It is no identity of its own: a shop's random numbers come from H(its lot's identity,
 * "life/shop/<Index>").
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityShopId
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FDreamCityId Lot;

	UPROPERTY(SaveGame)
	int32 Index = 0;

	bool IsValid() const
	{
		return Lot.IsValid() && Index >= 0;
	}

	bool operator==(const FDreamCityShopId& Other) const
	{
		return Lot == Other.Lot && Index == Other.Index;
	}

	friend uint32 GetTypeHash(const FDreamCityShopId& Shop)
	{
		return HashCombineFast(GetTypeHash(Shop.Lot), ::GetTypeHash(Shop.Index));
	}
};
