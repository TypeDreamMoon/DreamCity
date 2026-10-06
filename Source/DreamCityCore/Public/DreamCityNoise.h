// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Smooth noise over the city's plane, for values that should drift across a city rather than jump from lot to
 * lot: district predicates, heights that cluster, tints. Two-dimensional simplex noise summed over octaves,
 * returned in [0, 1].
 *
 * The field is a pure function of its seed and the world position, so a lot's value depends on where the lot
 * stands and on nothing else -- not on its identity, not on the order lots are visited in. Seed it from the
 * city's seed root and the name of what it drives, so that two fields never share a pattern:
 *
 *   const FDreamCityNoise Heights(DreamCity::SeedFor(SeedRoot, TEXT("noise/height")));
 *
 * Gradients come from a fixed table picked by an integer hash, and the arithmetic is additions,
 * multiplications and floors, so one build of the plugin gives the same field on every machine.
 */
class DREAMCITYCORE_API FDreamCityNoise
{
public:
	explicit FDreamCityNoise(uint64 InSeed);

	/**
	 * The field at Position, in centimetres, with features about Scale centimetres across, summed over Octaves
	 * octaves each half the size and half the weight of the one before. In [0, 1], 0.5 on average. Doubling
	 * both the position and the scale gives the same value.
	 */
	double Sample(const FVector2D& Position, double Scale, int32 Octaves = 1) const;

	uint64 GetSeed() const
	{
		return Seed;
	}

private:
	uint64 Seed = 0;
};
