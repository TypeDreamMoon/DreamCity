// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// An interchange where a road passes over another: the ramps that take traffic from the one to the other, as lines with
// their heights, for a city to draw as roads of a ramp class. Each ramp leaves the one road and joins the other on the
// kerb's side of the traffic it carries, so it is a road that comes down (or up) onto a level nearer the ground at both its
// ends (City.md, Raised and sunken roads); the city puts each on a level of its own, so ramps that cross in plan never meet.

enum class EDreamCityInterchangeType : uint8
{
	/** Four ramps between a road passing over and the street under it: for each way along the upper road one leaving it
	 *  before the crossing and coming down to the street, and one going up from the same place on the street to join it
	 *  after. The two ramps of each side meet the street at one junction. */
	Diamond,

	/** Eight ramps between two roads that pass over one another, each way along each turning right onto the other by an outer
	 *  ramp and left by a loop: no traffic ever crosses another's way. A loop leaves its road and joins the other along a
	 *  straight at a shallow angle, as far as its nose and on, so both are tapers (Roads.md), and turns round between them on a
	 *  circle of its radius, clear of both roads' decks. */
	Cloverleaf,

	/** Eight ramps between two roads that pass over one another, each way along each turning right onto the other by an outer
	 *  ramp, as a cloverleaf's, and left by a flyover: leaving its road Reach before the crossing on the kerb's side, sweeping
	 *  over both roads close by the crossing, and joining the other road Reach beyond it on the kerb's side of the way it now
	 *  goes. The flyovers off the road over run a tier above both roads, those off the road under a tier above them, so the
	 *  four that cross pass over one another: no loops, no weaving. */
	Stack,

	/** Four ramps where one road, the stem, ends just past the other: it crosses the through road and splits at its end into
	 *  a loop and a ramp round it. The way along the through road on the stem's end's side turns left onto the stem by the
	 *  loop, leaving after the crossing; the stem's traffic turns left onto that way by the ramp round the loop, joining it
	 *  beyond; on the other side, each turns right onto the other by an outer ramp, as a cloverleaf's. The loop turns round
	 *  on a circle of its radius, or less where the stem ends too near the through road for it, clear of the through road's
	 *  deck. */
	Trumpet,
};

struct FDreamCityInterchangeSpec
{
	EDreamCityInterchangeType Type = EDreamCityInterchangeType::Diamond;

	/** Whether traffic keeps right: the kerb's side is the right of the way it goes. */
	bool bKeepRight = true;

	/** A diamond's: how far along the upper road from the crossing its ramps leave and join it, and along the street from it
	 *  where they meet it, cm. A stack's flyovers leave and join their roads Reach from the crossing too. */
	double Reach = 22000.0;
	double Spread = 6000.0;

	/** A cloverleaf's: the radius of its loops, and of its outer ramps (0: six and a half times the loops'), cm. A stack's
	 *  outer ramps reach Outer from the crossing too (0: a quarter further than its Reach), round the outside of its flyovers;
	 *  a trumpet's loop is of Radius at most, and its outer ramps reach Outer (0: six and a half times Radius). */
	double Radius = 4500.0;
	double Outer = 0.0;

	/** How steeply a ramp that has to pass over or under a road or another ramp may climb, cm per cm. */
	double Grade = 0.06;

	/** Half the width of the road over, of the road under and of a ramp, cm: a cloverleaf's loops keep clear of both roads'
	 *  decks, and leave and join them where their noses clear the other road. */
	double OverHalfWidth = 1000.0;
	double UnderHalfWidth = 1000.0;
	double RampHalfWidth = 250.0;

	/** How far apart the points of a ramp's line are, cm at most. */
	double Spacing = 1000.0;
};

/** A ramp: its line, from where its traffic leaves to where it joins, heights kept; and which it is, for naming it. */
struct FDreamCityRampLine
{
	FString Label;

	/** True when it leaves the upper road (Over); false when it leaves the lower one. */
	bool bFromOver = true;
	TArray<FVector> Points;
};

namespace DreamCity
{
	/**
	 * The ramps of an interchange between Over, the road passing over, and Under, where their lines first cross in plan (cm,
	 * heights kept). Each ramp starts on the road its traffic leaves and ends on the road it joins, on their lines, at their
	 * heights there, and climbs or falls between them evenly, easing in and out -- but where, in plan, it crosses either road or
	 * another ramp away from its ends, it passes 5 m clear of it, over or under, the higher by their heights there going over,
	 * never below the lower road, climbing no more steeply than Grade. False, with OutError said, when the lines do not cross,
	 * Over is not 5 m above Under there, a ramp would leave or join beyond the end of a road, the roads cross too sharply for a
	 * cloverleaf's loops to turn round between them, a trumpet's stem ends too near the through road for its loop or further
	 * past it than its outer ramps reach, or a ramp cannot pass clear of what it crosses within its length. A trumpet's stem is
	 * whichever road ends nearer the crossing, past it: its loop and the ramp round it start and end at that end.
	 */
	DREAMCITYELEMENTS_API bool MakeInterchange(TConstArrayView<FVector> Over, TConstArrayView<FVector> Under, const FDreamCityInterchangeSpec& Spec,
		TArray<FDreamCityRampLine>& OutRamps, FString& OutError);
}
