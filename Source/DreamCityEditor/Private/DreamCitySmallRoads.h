// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;

namespace DreamCityEditor
{
	/** What a city actor's Let Kept Small Roads Go does: the small roads and blocks its overrides keep -- kept by a DreamCity
	 *  that kept them, frozen -- in the box of the level's other selected actors, in plan, or every one with none selected,
	 *  let go (DreamCity::Kept::Replan), in one undoable step, and the city compiled again: those blocks are filled as any
	 *  other, and their roads moved with edits { } from then on. Returns how many went. */
	int32 LetKeptSmallRoadsGo(ADreamCityActor& Actor);
}
