// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"

struct FDreamCityLot;

// A lot reshaped by hand (FDreamCityLotOverride::Outline): it keeps its identity, its grammar and its values and is grown on
// the outline a hand drew instead of the one the city cut, and the lots beside it give way where they overlap it.
namespace DreamCity::Lots
{
	/** Less of its ground than this share, or than LeastArea, a lot giving way to one reshaped keeps none, and goes. */
	constexpr double LeastShare = 0.1;
	constexpr double LeastArea = 200000.0;

	/**
	 * Gives a lot the outline Outline, counter-clockwise in plan: each new edge that runs along one of its old edges keeps
	 * what the city said of that one -- its category, its tags, the wall it shares -- and every other is a side, sharing
	 * nothing. False, and the lot left as it was, for an outline of fewer than three corners or no area.
	 */
	DREAMCITYELEMENTS_API bool Reshape(FDreamCityLot& Lot, TConstArrayView<FVector2D> Outline);

	/**
	 * The lots beside those reshaped, by index, made to give way: each that overlaps one keeps the largest piece of itself
	 * outside them all, its edges as Reshape gives them; one left less than LeastShare of its ground, or than LeastArea, goes,
	 * said (DCT6006, an Info). A lot reshaped earlier does not give way to one reshaped later. Lots that go are removed.
	 */
	DREAMCITYELEMENTS_API void GiveWay(TArray<FDreamCityLot>& Lots, TConstArrayView<int32> Reshaped, TArray<FDreamCityDiagnostic>& OutDiagnostics);
}
