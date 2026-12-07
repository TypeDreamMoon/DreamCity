// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class UDreamCityData;

/**
 * What can be seen from where across a baked city, as its far view stands (Far.md, Sightlines): its buildings as the boxes of
 * their masses (UDreamCityData::FarMasses), a pitched roof as high as halfway up it, and its ground as the far view draws it
 * (UDreamCityData::FarGround). Built once of a city; anything may ask it, on any thread.
 */
class DREAMCITYELEMENTS_API FDreamCitySightField
{
public:
	/** Of City, the masses of IgnoreLots left out: the lots of what is looked at. */
	explicit FDreamCitySightField(const UDreamCityData& City, TConstArrayView<FDreamCityId> IgnoreLots = {});

	/**
	 * Whether nothing of the city stands between From and To: no box -- but those of IgnoreLot, where it is given, the lot looked
	 * from -- and no ground more than GroundSlack over the line. Where something does, the index into the masses of the first
	 * box found in the way, or INDEX_NONE for the ground, in OutBlocker.
	 */
	bool IsClear(const FVector& From, const FVector& To, const FDreamCityId& IgnoreLot = FDreamCityId(), int32* OutBlocker = nullptr) const;

	/** The height of the far view's ground at Point, between its corners; 0 where it has none. */
	double GroundAt(const FVector2D& Point) const;

	/** The lot of a mass, by its index. */
	const FDreamCityId& LotOf(int32 Mass) const;

	/** How high a mass stands at its top: its eaves, or halfway up its roof. */
	double TopOf(int32 Mass) const;

	int32 NumMasses() const
	{
		return Boxes.Num();
	}

	/** How far over the line between two places the ground may come and not be in the way, cm: the far view's ground is
	 *  sampled 8 m apart, and a place on a street stands on it. */
	static constexpr double GroundSlack = 50.0;

	/** How wide a square of the grid boxes are found by is, cm. */
	static constexpr double Cell = 3200.0;

private:
	struct FSightBox
	{
		FVector2D Middle;
		FVector2D AxisX;
		FVector2D Half;
		double Bottom = 0.0;
		double Top = 0.0;
		FDreamCityId Lot;
	};

	/** Whether the segment from A to B passes through a box. */
	static bool Crosses(const FSightBox& Box, const FVector& A, const FVector& B);

	TArray<FSightBox> Boxes;
	TMap<FIntPoint, TArray<int32>> In;

	FVector2D GroundOrigin = FVector2D::ZeroVector;
	double GroundStep = 0.0;
	int32 GroundWidth = 0;
	int32 GroundHeight = 0;
	TArray<float> GroundHeights;
};
