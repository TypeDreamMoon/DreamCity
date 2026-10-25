// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;

namespace DreamCityEditor
{
	/** What a city actor's Keep Small Roads does: its fills' roads and blocks as last baked (UDreamCityData::FilledStreets)
	 *  into its overrides, made for it where it has none; said in the Dream City message log. Returns how many roads. */
	int32 KeepSmallRoads(ADreamCityActor& Actor);

	/** What its Replan Small Roads does: the kept roads and blocks in the box of the level's other selected actors, in plan,
	 *  or every one with none selected, let go (DreamCity::Kept::Replan), and the city compiled again. Returns how many went. */
	int32 ReplanSmallRoads(ADreamCityActor& Actor);
}
