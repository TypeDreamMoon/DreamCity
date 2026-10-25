// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

#include "DreamCityDecks.generated.h"

/**
 * A raised floor for people on foot (`deck Name { Area = ...; Height = ...; }` in a .dct): flat, at one height, walked round
 * inside its edge. The ground under it is kept from the lots and paved; a landmark whose footprint lies on it stands on it,
 * and a way on foot that ends on it steps onto the way round it.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityDeck
{
	GENERATED_BODY()

	/** H(Lot, city, "deck", name). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FName Name;

	/** Its edge, counter-clockwise, cm. */
	UPROPERTY()
	TArray<FVector2D> Outline;

	/** Its floor's height, cm. */
	UPROPERTY()
	double Z = 0;

	/** How far apart the columns under it stand, each way, cm. */
	UPROPERTY()
	double Spacing = 1200.0;

	/** How far in from its edge the way round it is walked, cm: DeckWalkInset; a station's platform's, nearer its middle. */
	UPROPERTY()
	double WalkInset = 200.0;
};

namespace DreamCity
{
	/** How far in from a deck's edge the way round it is walked, cm. */
	inline constexpr double DeckWalkInset = 200.0;

	/** How deep a deck's slab is, and how high and thick the parapet along its edge, cm. */
	inline constexpr double DeckSlab = 80.0;
	inline constexpr double DeckParapet = 110.0;
	inline constexpr double DeckParapetThickness = 25.0;

	/** The deck whose edge holds Point in plan and whose floor is within Height of it; INDEX_NONE where there is none. */
	DREAMCITYELEMENTS_API int32 DeckAt(TConstArrayView<FDreamCityDeck> Decks, const FVector& Point, double Height);

	/** Whether the ring lies on the deck: every corner of it within the deck's edge. */
	DREAMCITYELEMENTS_API bool OnDeck(const FDreamCityDeck& Deck, TConstArrayView<FVector2D> Ring);
}
