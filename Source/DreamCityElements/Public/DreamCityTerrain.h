// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLayout;
struct FDreamCityLot;

/**
 * The ground a city standing on ground of its own (Ground = Height(...)) is drawn as, fitted to its streets: under a road
 * or a junction on the ground, as high as its surface; within Ease of their edges, easing back to the ground's own height.
 * So the land meets every street line where the sidewalk lies and never comes up through a road, and a road climbing a hill
 * runs through cuttings and over embankments of the ground's own. Elsewhere it is the layout's ground.
 */
class DREAMCITYELEMENTS_API FDreamCityFittedGround
{
public:
	/** How far beyond a street's edge the ground eases back to its own height, cm. */
	static constexpr double Ease = 1000.0;

	explicit FDreamCityFittedGround(const FDreamCityLayout& Layout);

	/** Whether the layout has ground of its own to fit: none for flat ground, and for ground a level actor gives. */
	bool IsSet() const;

	/** Its height at a point, cm. */
	double At(const FVector2D& Point) const;

private:
	/** A piece of street surface: a ring, its points at the surface's heights; a strip's four corners, row to row; a corner's
	 *  sidewalk, as high as its outline where it comes nearest, as it is drawn; or anything else, on the plane through its
	 *  corners. */
	struct FPiece
	{
		TArray<FVector> Ring;
		FBox2D Bounds = FBox2D(ForceInit);
		bool bStrip = false;
		bool bOutline = false;
	};

	void Add(TArray<FVector>&& Ring, bool bStrip = false, bool bOutline = false);

	/** A ground junction's corners' sidewalks, each its kerb and its street line, at the heights it is drawn at. */
	TArray<TArray<FVector>> CornerRings(int32 Node) const;

	const FDreamCityLayout& Layout;
	TArray<FPiece> Pieces;
	TMap<FIntPoint, TArray<int32>> Buckets;
};

namespace DreamCity
{
	/** The height a lot's terrace stands at on fitted ground: the ground's where its first front meets the street, or at its
	 *  middle where it faces none. */
	DREAMCITYELEMENTS_API double TerraceHeight(const FDreamCityLot& Lot, const FDreamCityFittedGround& Ground);
}
