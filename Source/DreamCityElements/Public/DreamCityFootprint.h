// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// What a building footprint offers to build on, measured the way subdivision judges the lots it cuts. Lengths in
// centimetres, angles in degrees; rings are counter-clockwise, as lots are.

namespace DreamCity
{
	/**
	 * How wide a building can be on the footprint: the diameter of the largest circle that fits inside the ring, to
	 * within Precision. A strip of land a few metres across has a small width however long it is, and so has a crescent
	 * round a corner; a lot with a thin tail is as wide as its body. 0 for a ring with no area.
	 */
	DREAMCITYELEMENTS_API double FootprintWidth(TConstArrayView<FVector2D> Ring, double Precision = 5.0);

	/**
	 * The sharpest corner of the footprint: the smallest interior angle among its convex corners, 180 where it has
	 * none. Edges shorter than a centimetre are not edges, so they do not make a corner.
	 */
	DREAMCITYELEMENTS_API double SharpestCorner(TConstArrayView<FVector2D> Ring);
}
