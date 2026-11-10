// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLandmark;
struct FDreamCityRailClass;
struct FDreamCityRoad;
struct FDreamCityRoadClass;
struct FDreamCityTransit;

// The halls of raised stations: on the ground under a station's platforms -- what the line keeps open of it -- a building
// of its own, a landmark standing under the line's deck, drawn by the grammar its class names (Transit.md, Stations' halls).

namespace DreamCity
{
	/** How far a hall keeps from the streets drawn on the ground under its station, past their sidewalks; how far below the
	 *  underside of its line's deck its roof stays; and the least piece of ground one stands on, cm and cm². */
	inline constexpr double HallStreetGap = 100.0;
	inline constexpr double HallUnderDeck = 50.0;
	inline constexpr double HallLeast = 400000.0;

	/**
	 * A hall for each raised station whose class names one, and does not pass through buildings: the ground under its
	 * platforms -- the station's length, out to its platforms' outer edges either side -- less the roads drawn on the ground
	 * there, their sidewalks and HallStreetGap; each piece of it of HallLeast or more a landmark under the line (bUnderLine),
	 * named "hall <line> <station> <k>", its pieces numbered along the line, drawn by the class's Hall grammar. How high each
	 * stands is the layout's to say, from the line over it.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityLandmark> StationHalls(const FDreamCityTransit& Transit, TConstArrayView<FDreamCityRailClass> RailClasses,
		TConstArrayView<FDreamCityRoad> Roads, TConstArrayView<FDreamCityRoadClass> Classes);
}
