// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLayout;

// The guide lines painted through a junction for the traffic turning across the oncoming: a dashed line along each edge of
// each lane's way through, from where the lane leaves the junction's cut to where the lane it turns onto starts. Painted
// where a road whose class says Guides comes into a junction of three roads or more and its lanes turn across -- left where
// traffic keeps to the right, right where it keeps to the left: the way the lanes of the road running the other way lie.
// Lanes turning side by side share the line between them; two that turn onto the same lane have none, as a junction
// that funnels them is left for the drivers to read.

/** One edge of one lane's way through a junction. */
struct DREAMCITYELEMENTS_API FDreamCityGuideLine
{
	/** The movement whose way it edges, by its index in the traffic's movements. */
	int32 Movement = INDEX_NONE;

	/** Along the edge, from the lane's end to the next lane's start, at the height of the way. */
	TArray<FVector> Points;
};

namespace DreamCity::Guides
{
	/** A dash and the gap after it, along the line, cm. */
	inline constexpr double Dash = 100.0;
	inline constexpr double Gap = 100.0;

	/** Every guide line of the layout's junctions, junction by junction, lane by lane from the middle of each road out. */
	DREAMCITYELEMENTS_API TArray<FDreamCityGuideLine> GuideLines(const FDreamCityLayout& Layout);

	/** A line cut into dashes Dash long with Gap between them, from its start; a last dash shorter than half of Dash is left
	 *  out. */
	DREAMCITYELEMENTS_API TArray<TArray<FVector>> Dashes(TConstArrayView<FVector> Line, double DashLength = Dash, double GapLength = Gap);
}
