// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityDiagnostic.h"

struct FDreamCityRoad;

// Roundabouts: where roads on the ground meet, a ring road round an island in place of the junction. Every road that comes
// into the circle the ring runs along is cut back to it, and the ring -- one way, drawn the way its traffic runs, the island
// on the side away from the kerb -- joins them there; its traffic is on its way at those junctions and every road coming in
// gives way (FDreamCityRoad::bRoundabout). The island is a landmark the roads keep off, drawn by the roundabout's grammar.

namespace DreamCity
{
	/** How near At the junction a roundabout is drawn at must be, cm. */
	inline constexpr double RoundaboutReach = 3000.0;

	/** The least radius of a roundabout's ring, cm; and the least radius its island may be left with, inside the ring. */
	inline constexpr double RoundaboutLeast = 1000.0;
	inline constexpr double RoundaboutIslandLeast = 300.0;

	/** How far apart the points of a ring are along it at most, cm. */
	inline constexpr double RoundaboutStep = 300.0;

	/** How far inside the ring's kerb its island's edge is, cm. */
	inline constexpr double RoundaboutIslandGap = 10.0;

	/** What laying a city's roundabouts made. */
	struct FDreamCityRoundaboutsResult
	{
		/** Each roundabout's island, a landmark named `island <name>`. */
		TArray<FDreamCityLandmark> Islands;

		/** The roads a roundabout cut into pieces: each piece after the first's source, and the source of the road it was cut from. */
		TArray<TPair<FGuid, FGuid>> Pieces;

		TArray<FDreamCityDiagnostic> Diagnostics;
	};

	/**
	 * Lays each roundabout in Roads, in order. Its middle is where roads on the ground meet nearest At, within RoundaboutReach --
	 * where two cross, or where one ends on another, within Tolerance of it. Every road on the ground that comes into the circle
	 * of its Radius is cut where it does, what lies inside left out: the first piece keeps the road's source, piece k after it
	 * is RoundaboutPieceSource's. Each must come within Tolerance of the middle there, or the roundabout is said (DCT5505) and
	 * left out -- as is one with no junction near At, one whose ring would leave its island less than RoundaboutIslandLeast,
	 * and one whose class the city does not have. The ring is a closed road along the circle, a point every RoundaboutStep at
	 * most and one where each road meets it, of the roundabout's class -- the most important of the roads that come into it
	 * where it names none -- with all its lanes one way: the way that leaves the island on the side away from the kerb,
	 * counter-clockwise seen from above where traffic keeps right. Its heights run evenly round between those of the roads it
	 * meets.
	 */
	DREAMCITYELEMENTS_API FDreamCityRoundaboutsResult LayRoundabouts(TArray<FDreamCityRoad>& Roads, TConstArrayView<FDreamCityRoundaboutDefinition> Roundabouts,
		TConstArrayView<FDreamCityRoadClass> Classes, bool bKeepRight, double Tolerance);

	/** The ring's source: the 128-bit XXH3 of "roundabout/<name>". */
	DREAMCITYELEMENTS_API FGuid RoundaboutSource(FName Roundabout);

	/** The source of piece k, from 1, of the road Source cut by the roundabout Name: the 128-bit XXH3 of
	 *  "<source>/roundabout/<name>/<k>". */
	DREAMCITYELEMENTS_API FGuid RoundaboutPieceSource(const FGuid& Source, FName Roundabout, int32 Piece);
}
