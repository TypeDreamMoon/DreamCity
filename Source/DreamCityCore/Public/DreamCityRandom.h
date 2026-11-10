// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "Math/RandomStream.h"

/**
 * Randomness comes from identity: every entity and every grammar scope draws from a stream of its own, seeded
 * from its identity, so changing one thing never reshuffles the random choices of its neighbours.
 *
 *   city seed root  = H(seed, city.id, Seed)
 *   building seed   = H(seed, seed root, building.id)
 *   scope seed      = H(seed, building seed, scope path)
 *
 * Seeds are hashed with FDreamCityIdBuilder under the Seed kind, with the parent seed in the parent position.
 */
namespace DreamCity
{
	DREAMCITYCORE_API uint64 SeedRoot(const FDreamCityId& City, int64 Seed);
	DREAMCITYCORE_API uint64 SeedFor(uint64 ParentSeed, const FDreamCityId& Entity);
	DREAMCITYCORE_API uint64 SeedFor(uint64 ParentSeed, FStringView ScopePath);
}

/**
 * One random stream. It draws from the engine's FRandomStream seeded with the low 32 bits of the seed; the
 * wrapper exists so the generator can be swapped for a 64-bit one without touching any caller.
 */
class DREAMCITYCORE_API FDreamCityRandom
{
public:
	explicit FDreamCityRandom(uint64 InSeed);

	/** In [0, 1). */
	double Fraction();

	/** In [Min, Max). */
	double Range(double Min, double Max);

	/** In [Min, Max], both ends included. */
	int32 RangeInt(int32 Min, int32 Max);

	/** An index drawn in proportion to the weights; negative weights count as zero. INDEX_NONE when every weight
	 *  is zero or there are none. */
	int32 Weighted(TArrayView<const double> Weights);

	uint64 GetSeed() const
	{
		return Seed;
	}

	/** Where the stream is, for SetState to take it back there: what it draws from then on is what it would have. */
	uint32 GetState() const
	{
		return uint32(Stream.GetCurrentSeed());
	}

	void SetState(const uint32 State)
	{
		Stream.Initialize(int32(State));
	}

private:
	uint64 Seed = 0;
	FRandomStream Stream;
};
