// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLane;
struct FDreamCityLayout;

// The arrows painted on the lanes coming into a junction, saying which ways each lane goes on: straight, left, right or a
// mix, as its movements through the junction do. Painted where a road brings two lanes or more into a junction of three
// roads or more, a little before its stop line, and again further back on a long approach; a road of one lane each way
// has none, as most cities paint them.

/** One arrow on a lane. */
struct DREAMCITYELEMENTS_API FDreamCityTurnArrow
{
	/** The lane, by its index in the traffic's lanes. */
	int32 Lane = INDEX_NONE;

	/** Which ways it points. */
	bool bStraight = false;
	bool bLeft = false;
	bool bRight = false;

	/** Where along the lane its tail is, cm from the lane's start; it is Length long. */
	double Tail = 0.0;

	/** How much of its full width it keeps, so it stays inside a narrow lane. */
	double Squeeze = 1.0;
};

namespace DreamCity::Arrows
{
	/** How long an arrow is, tail to tip; and how far before the stop line its tip is, cm. */
	inline constexpr double Length = 500.0;
	inline constexpr double BeforeStop = 300.0;

	/** On an approach this much longer, a second arrow, its tip this far before the stop line, cm. */
	inline constexpr double SecondAt = 3000.0;

	/**
	 * An arrow's shape in its own frame -- X along the lane from its tail, Y to the lane's right, cm -- as rings that
	 * overlap: a shaft, a head ahead for straight on, and for each turn a bar out of the shaft and a head pointing that way.
	 * Squeeze narrows it across.
	 */
	DREAMCITYELEMENTS_API TArray<TArray<FVector2D>> Glyph(bool bStraight, bool bLeft, bool bRight, double Squeeze = 1.0);

	/** Every arrow on the layout's lanes, lane by lane, nearest the stop line first. */
	DREAMCITYELEMENTS_API TArray<FDreamCityTurnArrow> TurnArrows(const FDreamCityLayout& Layout);

	/** Where a point of an arrow's frame lies on its lane: Along from the lane's start, Across to its right, at the height
	 *  of the lane's middle there. */
	DREAMCITYELEMENTS_API FVector OnLane(const FDreamCityLane& Lane, double Along, double Across);
}
