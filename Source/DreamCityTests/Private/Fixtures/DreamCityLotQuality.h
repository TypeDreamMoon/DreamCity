// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLayout.h"

namespace DreamCityTests
{
	/** What counts as a lot no real city would build on. */
	struct FLotQualityLimits
	{
		/** A lot no wider than this holds no building worth the name: the largest circle in it, cm. */
		double ThinWidth = 400.0;

		/** A footprint with a reflex corner on an edge shorter than this, between corners that really turn, has a notch
		 *  or a step, unless a street runs along the edge, cm. */
		double NotchSize = 200.0;

		/** A corner sharper than this is a spike, degrees. */
		double SharpAngle = 30.0;
	};

	/** How a layout's lots fare as ground to build on: how many of the lots subdivision cut are too thin, notched or
	 *  sharp. Lots a zoning rule made (a reserved block, a landmark, a field, a stretch of town wall) are not counted:
	 *  their shape is not subdivision's. */
	struct FLotQuality
	{
		int32 Lots = 0;
		TArray<FDreamCityId> Thin;
		TArray<FDreamCityId> Notched;
		TArray<FDreamCityId> Sharp;

		FString Describe() const;
	};

	FLotQuality MeasureLotQuality(const FDreamCityLayout& Layout, const FLotQualityLimits& Limits = FLotQualityLimits());

	/** Whether a lot's footprint has a notch or a step under the limits. */
	bool HasNotch(const FDreamCityLot& Lot, double NotchSize);

	/** The area of a ring, cm2; positive when it winds counter-clockwise. */
	double RingArea(TConstArrayView<FVector2D> Ring);

	/** How many of the points on a grid, Spacing apart over the lots' bounds, lie in no lot, one lot, and two or more:
	 *  the ground the lots cover, and where they overlap. */
	struct FCoverage
	{
		int32 Bare = 0;
		int32 Single = 0;
		int32 Overlapped = 0;
	};

	FCoverage CoverageOf(const TArray<FDreamCityLot>& Lots, double Spacing);

	/** How many of the points on a grid, Spacing apart, inside the lots lie inside another lot as well: lots that
	 *  overlap. Looks only where lots' bounds meet, so it serves a whole city. */
	int32 OverlappedSamples(const TArray<FDreamCityLot>& Lots, double Spacing, TArray<TTuple<FVector2D, FDreamCityId, FDreamCityId>>* OutWhere = nullptr);

	/** The lots' footprints together, cm2. */
	double TotalArea(const TArray<FDreamCityLot>& Lots);
}
