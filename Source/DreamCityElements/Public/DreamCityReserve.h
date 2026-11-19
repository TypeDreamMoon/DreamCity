// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

// Reserving whole blocks for something other than ordinary lots: a share of a district's land drawn by lot for
// temples, plazas and pocket parks, and single blocks chosen by merit for what a town has one of -- its castle,
// its cathedral, its market. A reserved block is handed whole to its grammar and not cut into lots.
//
// Draws are per block and per reservation, seeded by the block's identity, so adding or removing a block moves
// the choice only where the share's cut-off falls, never across the district. Choices by merit take the highest
// score, the smaller identity on a tie.

/** A block that may be reserved. */
struct FDreamCityReserveCandidate
{
	FDreamCityId Block;

	/** cm2. */
	double Area = 0;

	/** Merit for each reservation that chooses by merit, in the reservations' order; higher is better. A missing
	 *  score, or one that is not finite, means the block may not be chosen for it. */
	TArray<double> Scores;
};

struct FDreamCityReservation
{
	FName Name;

	/** Reserve this share of the district's area, drawn by lot... */
	double Share = 0;

	/** ...or this many blocks, the best by score. A reservation with a count ignores its share. */
	int32 Count = 0;

	/** Only blocks of this area may be reserved, cm2. */
	double MinArea = 0;
	double MaxArea = TNumericLimits<double>::Max();
};

/**
 * What each candidate is reserved for, in the candidates' order; NAME_None for an ordinary block. Reservations
 * are served in their order, counts and shares alike, and a block goes to the first that takes it. A share takes
 * blocks in the order drawn for it, each that lands it nearer its share of the district's area than leaving it would,
 * and passes over one that would carry it further past its share than it is short of it, for one after it that fits.
 * A share of more than nothing that would take none -- every block it may take carrying it further past than it is
 * short -- takes the one that carries it least far past: the smallest, the first drawn of those. A share of nothing takes
 * none. Scores[k] belongs to the k-th reservation with a count.
 */
DREAMCITYELEMENTS_API TArray<FName> ReserveBlocks(TConstArrayView<FDreamCityReserveCandidate> Candidates, TConstArrayView<FDreamCityReservation> Reservations, uint64 Seed);
