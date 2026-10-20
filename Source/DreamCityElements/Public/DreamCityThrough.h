// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLot.h"

struct FDreamCityIdentityRecord;
struct FDreamCityNetwork;
struct FDreamCitySurfaceMesh;
struct FDreamCityTransit;

// Ways through buildings: a raised road or rail line of a class that says Through runs through the buildings of the blocks
// it crosses, instead of the lots keeping off the ground under it. The lots it lies over, out to its clearance, are cut into
// the pieces of their buildings (DreamCity::SubdivideBlocks): those beside it, built as the building is, and those under it,
// built up to the underside of its deck and again from its headroom over it to the building's top. The building keeps the
// lot's identity and every piece draws from its seed; what the way passes through is open, its walls the faces of the
// pieces beside it, its roof the underside of the piece over it.

/** A way through buildings: its middle at its own heights -- the top of its deck -- open or a loop; half its width, its
 *  deck, sidewalks and platforms; and how far its clearance keeps the buildings off it either side, cm. */
struct DREAMCITYELEMENTS_API FDreamCityThroughWay
{
	TArray<FVector> Line;
	bool bClosed = false;
	double HalfWidth = 0.0;
	double Margin = 0.0;
};

namespace DreamCity
{
	/** How far under the underside of a way's deck the piece of a building under it stops, cm. */
	inline constexpr double ThroughGap = 50.0;

	/** A piece of a building under or over a way lower than this is not built, cm. */
	inline constexpr double LeastPiece = 250.0;

	/** The ways through buildings: the raised roads of the classes Clearances names, each with its class's clearance, and the
	 *  raised rail lines that say so, each with RailMargin. */
	DREAMCITYELEMENTS_API TArray<FDreamCityThroughWay> ThroughWays(const FDreamCityNetwork& Network, const TMap<FName, double>& Clearances, const FDreamCityTransit& Transit);

	/**
	 * Builds the pieces of the buildings the ways pass through, once the lots are zoned and on their ground. Every piece
	 * (FDreamCityLot::Building) takes its building's grammar, use, height and setbacks, and no piece of a building, nor the
	 * building's own lot, covers less than its whole lot. A piece under a way (lot.through) stands up to ThroughGap under the
	 * underside of the way's deck where it is lowest over the piece, and is left out where that is less than LeastPiece; over
	 * it, from TunnelHeadroom over the way where it is highest to the building's top, if that is LeastPiece or more, stands
	 * another piece, H(Lot, piece, "over"): its floor's height over the piece under it is lot.over, it is for nothing, and it
	 * builds none of the walls it shares -- the pieces beside it build theirs whole, and its neighbours over the way are each
	 * the piece over the way beside it. New identities go to Identities, sorted.
	 */
	DREAMCITYELEMENTS_API void BuildThrough(TArray<FDreamCityLot>& Lots, TConstArrayView<FDreamCityThroughWay> Ways, TArray<FDreamCityIdentityRecord>& Identities, bool bRecord);

	/** Draws the underside of every piece of a building over a way passing through it (lot.over), facing down, into Out: the
	 *  roof of what the way passes through. */
	DREAMCITYELEMENTS_API void BakeThrough(TConstArrayView<FDreamCityLot> Lots, FDreamCitySurfaceMesh& Out);
}
