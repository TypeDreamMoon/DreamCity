// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;
class ALandscape;
class UDreamCityData;
struct FDreamCityLandscapeWrite;

namespace DreamCityEditor
{
	/**
	 * Writes a baked city into a landscape as Write says (DreamCityEnvironment.h), into an edit layer of its own made where
	 * the landscape has none: the landscape under the city's ground Sink under it, easing back to its own height over Blend
	 * beyond it, against the landscape's other visible layers added up as it adds them; and PaintLayer painted as much as the
	 * city has built. Undoable. False, with Why, where it cannot; what it could not do but did the rest goes in OutSaid.
	 */
	bool WriteCityToLandscape(ALandscape& Landscape, const UDreamCityData& City, const FDreamCityLandscapeWrite& Write, FText& OutWhy, TArray<FText>* OutSaid = nullptr);

	/** What a city actor's WriteToLandscape does: its city into its Landscape, what is said in the Dream City message log. */
	void WriteActorToLandscape(ADreamCityActor& Actor);
}
