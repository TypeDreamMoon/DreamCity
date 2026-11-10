// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLayout;

// Carriageway painted as somewhere no vehicle drives through or stands: hatched in yellow, a line just within its edge and
// bars across it. Two kinds. What no traffic crosses of a junction's face, where a road whose class says Channelize comes
// into a junction of three roads or more: the face less the way each of its movements takes through it, as wide as its lane
// and a margin either side, and less a band along each kerb -- what a turn leaves by a kerb is the kerb's -- each piece left
// that reaches the face's edge and is big and wide enough to read: what the ways through ring round in its middle is left.
// And a box on the lane at each stop of a line that says StopBox, where its vehicles stand: from just ahead of where a
// vehicle's front stands back as far as the line says, within the lane's edges and clear of its road's crossings.
// And a box nobody stops in, in the middle of the face of a junction of three roads or more a road whose class says
// KeepClear comes into: a rectangle square to its main road, as big as the face holds clear of its edge and of what is
// hatched on it, crossed by a grid or by its two diagonals.

/** What is painted within a zone's line. */
enum class EDreamCityHatchPattern : uint8
{
	/** Bars across it along FDreamCityHatch::Bars. */
	Bars,

	/** Thin lines along Bars and square to it, a grid: a box nobody stops in. */
	Grid,

	/** Its two diagonals, its outline a rectangle: a box nobody stops in. */
	Cross,
};

/** A zone hatched. */
struct DREAMCITYELEMENTS_API FDreamCityHatch
{
	/** Its edge in plan, and the edges of the holes in it. A box nobody stops in is a rectangle, its corners in turn. */
	TArray<FVector2D> Outline;
	TArray<TArray<FVector2D>> Holes;

	/** What is painted within its line. */
	EDreamCityHatchPattern Pattern = EDreamCityHatchPattern::Bars;

	/** The way its bars run, in plan, a unit vector: at 45 degrees to the way traffic passes it -- a junction's, to the way
	 *  through it nearest its middle; a stop's box, to its lane; a box nobody stops in, to its sides. */
	FVector2D Bars = FVector2D(1.0, 0.0);

	/** The junction whose face it lies on, an index into the network's nodes; INDEX_NONE for a stop's box on its lane. */
	int32 Node = INDEX_NONE;

	/** A stop's box: the line, an index into the traffic's lines, and the stop, an index into its stops; and its lane's middle
	 *  along it, at the lane's heights, for the heights the box lies at. */
	int32 Line = INDEX_NONE;
	int32 Stop = INDEX_NONE;
	TArray<FVector> Along;

	/** A stop's box: its height at a point of it, its lane's middle's nearest there. */
	double HeightAlong(const FVector2D& Point) const;
};

namespace DreamCity::Hatching
{
	/** How far either side of a lane's way through a junction what is hatched keeps, past half the lane's width, cm. */
	inline constexpr double WayMargin = 30.0;

	/** How far from a junction's kerbs what is hatched keeps, cm. */
	inline constexpr double KerbMargin = 150.0;

	/** What is left of a face is hatched where it covers this much, cm2, and is this wide somewhere, cm. */
	inline constexpr double LeastArea = 40000.0;
	inline constexpr double LeastWidth = 100.0;

	/** How far past where a vehicle's front stands at a stop its box reaches, how far within its lane's edges it keeps, and how
	 *  far clear of its road's crossings, cm. */
	inline constexpr double StopBoxAhead = 100.0;
	inline constexpr double StopBoxInset = 20.0;
	inline constexpr double CrossingClear = 100.0;

	/** How far a box nobody stops in keeps within its junction's face -- clear of the crossings and the kerbs -- and clear of what
	 *  is hatched on it, and how long each of its sides is at the least, cm. */
	inline constexpr double KeepClearInset = 100.0;
	inline constexpr double KeepClearLeast = 300.0;

	/** What no traffic crosses of the faces of the junctions of three roads or more a road whose class says Channelize comes
	 *  into, junction by junction. */
	DREAMCITYELEMENTS_API TArray<FDreamCityHatch> Channels(const FDreamCityLayout& Layout);

	/** The box on the lane at each stop of each line that says StopBox, line by line and stop by stop. */
	DREAMCITYELEMENTS_API TArray<FDreamCityHatch> StopBoxes(const FDreamCityLayout& Layout);

	/** The box nobody stops in on the face of each junction whose KeepClear says one (FDreamCityJunction::KeepClear), junction
	 *  by junction, clear of the zones Channels hatched there. */
	DREAMCITYELEMENTS_API TArray<FDreamCityHatch> KeepClear(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityHatch> Channels);
}
