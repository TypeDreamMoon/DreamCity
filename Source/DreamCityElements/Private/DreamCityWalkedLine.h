// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// A line walked by its length in plan, for what is laid along a street drawn on the ground: an underground street under it,
// walkways over its sidewalks (DreamCityUnderground.h, DreamCityWalkways.h).

namespace DreamCity
{
	/** A line's points, without those that repeat the one before in plan, and how far along it each lies in plan, cm. */
	struct FDreamCityWalkedLine
	{
		TArray<FVector> Points;
		TArray<double> Stations;

		explicit FDreamCityWalkedLine(TConstArrayView<FVector> InPoints);

		double Length() const
		{
			return Stations.IsEmpty() ? 0.0 : Stations.Last();
		}

		/** Where it is At along it, and which way it runs there in plan. */
		FVector At(double Station, FVector2D& OutWay) const;

		/** The points it passes between From and To, strictly inside them, as they are. */
		TArray<FVector> Between(double From, double To) const;

		/** The longest stretch of it whose points lie inside Ring (none: all of it), walked every Step; false where none. */
		bool LongestInside(TConstArrayView<FVector2D> Ring, double Step, double& OutFrom, double& OutTo) const;
	};

	/** How far Point lies from a line in plan, cm. */
	double DistanceToLine(TConstArrayView<FVector> Line, const FVector2D& Point);
}
