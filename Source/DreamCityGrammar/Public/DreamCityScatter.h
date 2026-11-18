// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Where a scatter puts things (Grammar.md, Scatter): an ordered dither. One pattern of points on a square that wraps -- no
 * two nearer than a spacing and the square filled with them, ranked as they spread, each next the one farthest from those
 * before it -- is laid over a plane, scaled so that no two of its points are nearer than the scatter's spacing, tile after
 * tile. A point is kept
 * where its rank is under the density there, so more density keeps every point less did and adds more; and as the tiles
 * are laid from the plane's origin, not from what is scattered over, changing where that is changes only the points near
 * the change. Each tile's ranks are turned by a shift of its own, from the scatter's seed, so the tiles do not repeat
 * where they are thinned.
 */
namespace DreamCity::Scatter
{
	/** About how many points the pattern has: as many as fill its tile at the spacing that gives about this many. */
	inline constexpr int32 PatternPoints = 1024;

	/** One point of the pattern: where on its unit tile, and its rank, from 0 for the first to under 1. */
	struct FPatternPoint
	{
		FVector2D At = FVector2D::ZeroVector;
		double Rank = 0.0;
	};

	/** The pattern, and the least distance between two of its points, the tile wrapping. Made once, the same on every machine:
	 *  integer draws and IEEE arithmetic. */
	struct FPattern
	{
		TArray<FPatternPoint> Points;
		double Least = 0.0;
	};

	DREAMCITYGRAMMAR_API const FPattern& Pattern();

	/** One place the pattern puts a point: its tile and its index in the pattern -- what names it -- where it is in the plane,
	 *  and its rank, its tile's shift added. */
	struct FPlace
	{
		FIntPoint Tile = FIntPoint::ZeroValue;
		int32 Index = 0;
		FVector2D At = FVector2D::ZeroVector;
		double Rank = 0.0;
	};

	/**
	 * Every place of the pattern laid over the plane no nearer than Spacing, that lies in Bounds, by tile -- rows of tiles
	 * from the least Y, each from the least X -- and within one by index. False, and none, where there would be more than
	 * Limit of them, or Spacing is not positive.
	 */
	DREAMCITYGRAMMAR_API bool Places(const FBox2D& Bounds, double Spacing, uint64 Seed, int32 Limit, TArray<FPlace>& OutPlaces);
}
