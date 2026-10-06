// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRandom.h"

namespace DreamCity
{
	uint64 SeedRoot(const FDreamCityId& City, const int64 Seed)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Seed, City).Int(Seed).Build().Value;
	}

	uint64 SeedFor(const uint64 ParentSeed, const FDreamCityId& Entity)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Seed, FDreamCityId(EDreamCityIdKind::Seed, ParentSeed)).Id(Entity).Build().Value;
	}

	uint64 SeedFor(const uint64 ParentSeed, const FStringView ScopePath)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Seed, FDreamCityId(EDreamCityIdKind::Seed, ParentSeed)).Text(ScopePath).Build().Value;
	}
}

FDreamCityRandom::FDreamCityRandom(const uint64 InSeed)
	: Seed(InSeed)
	, Stream(static_cast<int32>(static_cast<uint32>(InSeed)))
{
}

double FDreamCityRandom::Fraction()
{
	return Stream.GetFraction();
}

double FDreamCityRandom::Range(const double Min, const double Max)
{
	return Min + (Max - Min) * Fraction();
}

int32 FDreamCityRandom::RangeInt(const int32 Min, const int32 Max)
{
	return Stream.RandRange(Min, Max);
}

int32 FDreamCityRandom::Weighted(const TArrayView<const double> Weights)
{
	double Total = 0;
	for (const double Weight : Weights)
	{
		Total += FMath::Max(Weight, 0.0);
	}
	if (Total <= 0)
	{
		return INDEX_NONE;
	}
	double Pick = Fraction() * Total;
	int32 Last = INDEX_NONE;
	for (int32 Index = 0; Index < Weights.Num(); ++Index)
	{
		const double Weight = FMath::Max(Weights[Index], 0.0);
		if (Weight <= 0)
		{
			continue;
		}
		Last = Index;
		if (Pick < Weight)
		{
			return Index;
		}
		Pick -= Weight;
	}
	// Rounding can leave Pick a hair past the last weight.
	return Last;
}
