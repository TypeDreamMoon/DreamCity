// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class FDreamCityFittedGround;
struct FDreamCityLayout;

// A park on a slope cut into level terraces (FDreamCityLayout::ParkTerraces, the step between them): on ground of its own,
// each park whose ground climbs a step or more across it is cut where the ground passes each multiple of the step, each piece
// level halfway between the two -- the ground's own contours, sampled every Sample and drawn straight between -- a piece too
// small to walk on given to the terrace beside it, and a piece round another cut open so none has a hole. The bake draws each
// terrace as it draws a lot's on ground of its own, its walls standing where the land beyond is higher or lower; and between
// each two terraces a step apart, a way down: a flight of steps from the upper's edge out across the lower, at the middle of
// the longest run of edge they share, and where that run is long and straight enough, a ramp too, along the lower's side of
// it, from its start down towards the steps.

/** One level piece of a park. */
struct DREAMCITYELEMENTS_API FDreamCityParkTerrace
{
	/** H(Terrace, the park's block, level, ordinal): its pieces by level, each level's by where its middle lies. */
	FDreamCityId Id;

	/** The park it is of: an index into the layout's parks. */
	int32 Park = INDEX_NONE;

	/** Its outline, with no holes: where it meets the next terrace exactly as that one meets it. */
	TArray<FVector2D> Ring;

	/** Its outline with the points that hardly turn it left out, within Smooth of it: what a grammar dressing it reads. */
	TArray<FVector2D> Outline;

	/** The height it is level at, its top as drawn, cm. */
	double Z = 0;
};

/** A way down from one terrace to the next. */
struct DREAMCITYELEMENTS_API FDreamCityParkWay
{
	/** A ramp; else a flight of steps. */
	bool bRamp = false;

	/** The terraces it joins, indices into the terraces: the upper, the lower. */
	int32 Upper = INDEX_NONE;
	int32 Lower = INDEX_NONE;

	/** Where it leaves the upper terrace: a flight's top edge's middle on the upper's edge; a ramp's top end's middle, against
	 *  the upper's edge -- at the upper's height. */
	FVector Top = FVector::ZeroVector;

	/** The way it goes down, level and unit: a flight's out across the lower terrace, a ramp's along the edge. */
	FVector2D Down = FVector2D(1.0, 0.0);

	/** How wide and how long it is in plan, cm; and how far it falls, the step. */
	double Width = 0;
	double Length = 0;
	double Drop = 0;

	/** A flight's steps: how many risers, each Drop / Risers high, and as many treads less one, each Length / (Risers - 1)
	 *  deep. */
	int32 Risers = 0;
};

struct DREAMCITYELEMENTS_API FDreamCityParkTerraces
{
	TArray<FDreamCityParkTerrace> Terraces;
	TArray<FDreamCityParkWay> Ways;

	/** The parks that are terraced, by their index in the layout's parks. */
	TSet<int32> Terraced;
};

namespace DreamCity::Parks
{
	/** How far apart the ground is sampled across a park, cm. */
	inline constexpr double Sample = 200.0;

	/** A piece of a terrace smaller than this is given to the terrace beside it, cm2. */
	inline constexpr double LeastPiece = 80000.0;

	/** How far a terrace's Outline strays from its Ring at most, and its shortest side, cm. */
	inline constexpr double Smooth = 15.0;
	inline constexpr double ShortestSide = 50.0;

	/** A flight: how wide, how high a riser at most and how deep a tread, cm. */
	inline constexpr double FlightWidth = 240.0;
	inline constexpr double Riser = 16.0;
	inline constexpr double Tread = 32.0;

	/** A ramp: how wide, and how far it runs for each centimetre it falls. */
	inline constexpr double RampWidth = 180.0;
	inline constexpr double RampRun = 8.0;

	/** How far from a run's end and from the flight a ramp keeps, cm; and how far a run may stray from straight along a ramp. */
	inline constexpr double RampClear = 150.0;
	inline constexpr double RampStraight = 40.0;

	/** The terraces and the ways between them of every park the layout's ParkTerraces cuts, park by park: none where it has
	 *  no step, or no ground of its own. */
	DREAMCITYELEMENTS_API FDreamCityParkTerraces Terraces(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Ground);
}
