// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class UDreamCityData;
class UWorld;

/**
 * A way out of a lot of a region shut (DreamCity::Regions) that nothing of the city closes -- an open shop front into its
 * room, a door drawn in its front that is walked through (a door of Kind = Pass), a door point with no door -- facing a road
 * of a region open: stopped up while its region is shut by a box the player and a game's characters do not get through, and
 * marked shut on the navigation by whoever keeps it (Interaction.md, Regions).
 */
struct FDreamCityBlockedOpening
{
	const UDreamCityData* City = nullptr;
	FDreamCityId Lot;

	/** The door point it is of. */
	FDreamCityId Point;

	/** On the ground at its threshold, world space, cm; level, out of the lot. */
	FVector Location = FVector::ZeroVector;
	FVector Facing = FVector::ForwardVector;

	/** How wide it is across its face and how high it is from Location, cm. */
	double Width = 0.0;
	double Height = 0.0;
};

namespace DreamCity::Interaction
{
	/** The world's openings stopped up now, as its regions last opened or shut. Game thread. */
	DREAMCITYINTERACTION_API void ForEachBlockedOpening(const UWorld& World, TFunctionRef<void(const FDreamCityBlockedOpening& Opening)> Each);

	/** Told after the world's openings are stopped up or opened again, their boxes made: what marks them on the navigation
	 *  hears it. Game thread. */
	DREAMCITYINTERACTION_API TMulticastDelegate<void(const UWorld&)>& OnBlockedOpeningsChanged();
}
