// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"

/**
 * Where a city's baked surfaces fail to meet, looked for from above on a grid of places. A hole is a place nothing is
 * drawn under -- a strip open between a wall and the ground cut beside it, a gap between a ramp and the taper it meets.
 * A step is two neighbouring places whose highest floors part by more than a kerb, with nothing standing between them to
 * close it -- a deck's end hanging over the ground with no face under its edge, a taper lower than the freeway beside it.
 * What lies under a surface turned to the sky is its floor; a face standing up closes a step it stands across, hanging from
 * the higher floor's edge.
 */
struct DREAMCITYELEMENTS_API FDreamCitySeams
{
	/** The places looked at, and how many of them nothing is drawn under. */
	int32 Places = 0;
	TArray<FVector2D> Holes;

	/** Each step: the higher place, at its floor's height, how far down the lower floor lies, and the kinds of surface the
	 *  higher floor and the lower are. */
	TArray<FVector> Steps;
	TArray<double> Drops;
	TArray<EDreamCitySurfaceKind> Higher;
	TArray<EDreamCitySurfaceKind> Lower;
};

/** The seams in one square of the ground: how many holes and steps, the deepest drop, and where to look -- its first
 *  seam, and the kinds of floor the first step parts. */
struct FDreamCitySeamSquare
{
	FIntPoint Square = FIntPoint::ZeroValue;
	int32 Holes = 0;
	int32 Steps = 0;
	double Drop = 0.0;
	FVector At = FVector::ZeroVector;
	bool bStep = false;
	EDreamCitySurfaceKind Higher{};
	EDreamCitySurfaceKind Lower{};
};

namespace DreamCity
{
	/** What a city's seams are looked for within: its boundary in plan, as its network draws it; empty when it has none. */
	DREAMCITYELEMENTS_API TArray<FVector2D> SeamsRingOf(const FDreamCityNetwork& Network);

	/** Seams gathered by the squares of Size cm they lie in, the square with the most first, ties by place. */
	DREAMCITYELEMENTS_API TArray<FDreamCitySeamSquare> GatherSeams(const FDreamCitySeams& Seams, double Size = 2000.0);

	/**
	 * Looks for seams in surfaces, every Spacing cm over the places inside Within (a ring in plan, counter-clockwise or
	 * not), a step being a drop of more than MinStep. Surfaces of the Building, StreetPiece, Marking and Lamp kinds are
	 * left out: what grammars and profiles build stands on the floor, not in it.
	 */
	DREAMCITYELEMENTS_API FDreamCitySeams FindSeams(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, TConstArrayView<FVector2D> Within, double Spacing = 100.0,
		double MinStep = 40.0);
}
