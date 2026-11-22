// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNoWays.h"

FIntVector FDreamCityNoWays::SquareOf(const FVector& At)
{
	return FIntVector(FMath::FloorToInt32(At.X / Across), FMath::FloorToInt32(At.Y / Across), FMath::FloorToInt32(At.Z / Up));
}

bool FDreamCityNoWays::Knows(const FVector& From, const FVector& To, const double Now) const
{
	const double* Kept = Until.Find(FKey(SquareOf(From), SquareOf(To)));
	return Kept && Now < *Kept;
}

void FDreamCityNoWays::Remember(const FVector& From, const FVector& To, const double Now)
{
	// Those gone stale let go of as another comes, so the table holds no more than a few seconds' worth.
	if (Until.Num() >= 256)
	{
		for (auto It = Until.CreateIterator(); It; ++It)
		{
			if (It.Value() <= Now)
			{
				It.RemoveCurrent();
			}
		}
	}
	Until.Add(FKey(SquareOf(From), SquareOf(To)), Now + KeepSeconds);
}

void FDreamCityNoWays::Forget(const FBox& Where, const double Reach)
{
	if (!Where.IsValid)
	{
		return;
	}
	const FBox Near = Where.ExpandBy(Reach);
	const auto Within = [&Near](const FIntVector& Square)
	{
		const FBox Box(FVector(Square.X * Across, Square.Y * Across, Square.Z * Up), FVector((Square.X + 1) * Across, (Square.Y + 1) * Across, (Square.Z + 1) * Up));
		return Box.Intersect(Near);
	};
	for (auto It = Until.CreateIterator(); It; ++It)
	{
		if (Within(It.Key().Key) || Within(It.Key().Value))
		{
			It.RemoveCurrent();
		}
	}
}
