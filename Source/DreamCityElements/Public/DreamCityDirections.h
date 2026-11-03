// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

struct FDreamCityLayout;

// Direction signs: traffic coming into a junction by one of its roads is shown which way leads where -- left, straight on and
// right, the road each way is and what it leads to -- on a sign a corner profile stands before the junction
// (point("directions"); Grammar.md, Direction signs). Which ways there are and what they say is read off the network; the
// sign is drawn as a diagram of the ways, an arrow up the middle branching to each, with what each says at its end.

/** One way out of a junction, as a direction sign shows it. */
struct FDreamCityWayOut
{
	/** The road it leaves the junction by, a sub-edge of the network; INDEX_NONE where there is no way out that way. */
	int32 SubEdge = INDEX_NONE;

	/** What the sign says of it, a line each, two at most: the road's title, where it is not the road coming in, and where it
	 *  leads -- a landmark along it, else a district it comes into. Empty says nothing but the arrow. */
	TArray<FString> Words;

	bool IsSet() const
	{
		return SubEdge != INDEX_NONE;
	}
};

/** What finding where ways out lead reads of a layout's lots, read once for every sign of a city: the middle of each lot, the
 *  lots facing each road, and where the landmarks with a title lie. Titles are by identity, districts' and landmark lots';
 *  it keeps them by reference, and the layout too, so it lives no longer than either. */
struct DREAMCITYELEMENTS_API FDreamCityWaysOutReading
{
	FDreamCityWaysOutReading(const FDreamCityLayout& InLayout, const TMap<FDreamCityId, FString>& InTitles);

	const FDreamCityLayout& Layout;
	const TMap<FDreamCityId, FString>& Titles;
	TArray<FVector2D> Middles;
	TMap<FDreamCityId, TArray<int32>> Facing;
	TArray<TPair<FVector2D, FString>> Landmarks;
};

/** The ways out of a junction for traffic coming in by one of its roads. */
struct FDreamCityDirections
{
	FDreamCityWayOut Left;
	FDreamCityWayOut Straight;
	FDreamCityWayOut Right;

	bool IsEmpty() const
	{
		return !Left.IsSet() && !Straight.IsSet() && !Right.IsSet();
	}
};

namespace DreamCity::Directions
{
	/** A way out within this of carrying on is straight on, degrees; one that turns back more than Back is no way out. */
	inline constexpr double StraightWithin = 35.0;
	inline constexpr double Back = 150.0;

	/** How far along a way out, carrying on as straight as the roads let it, a sign looks for where it leads, cm; how near the
	 *  way the middle of a landmark's lot comes to be along it, and of a lot facing it to be beside it; how far past the junction
	 *  a lot has to lie to be along the way out rather than on a corner of the junction; and how much the way may turn at a
	 *  junction and still be carried on. */
	inline constexpr double Reach = 80000.0;
	inline constexpr double LandmarkNear = 6000.0;
	inline constexpr double DistrictNear = 6000.0;
	inline constexpr double PastTheJunction = 2000.0;
	inline constexpr double CarryOnWithin = 40.0;

	/**
	 * The ways out of the junction at Node for traffic coming in by the sub-edge Arriving: of the others with a lane leaving the
	 * junction, the one nearest straight on within StraightWithin, and on each side the one nearest square to it.
	 * What each says: its parent road's title, where it has one and is not the road coming in carried on straight; and where it
	 * leads, followed from the junction as straight as the roads let it for Reach -- the Titles of the first landmark lot
	 * whose middle comes within LandmarkNear of it, else of the first district other than the one coming in -- the district of
	 * most of the lots beside the road it comes by -- a lot of which faces the way, its middle within DistrictNear beside it
	 * and PastTheJunction along it at least. First is by how far along the way. Titles are by identity: districts' and
	 * landmark lots'. Where every way out leads to one place, none of them says it: that tells nobody which way to take.
	 */
	DREAMCITYELEMENTS_API FDreamCityDirections WaysOut(const FDreamCityLayout& Layout, int32 Node, int32 Arriving, const TMap<FDreamCityId, FString>& Titles);

	/** WaysOut with the layout's lots read once beforehand, for the many signs of one city. */
	DREAMCITYELEMENTS_API FDreamCityDirections WaysOut(const FDreamCityWaysOutReading& Reading, int32 Node, int32 Arriving);

	/**
	 * A direction sign's face Width wide and Height high drawn flat, its middle at the origin, X to the right as it is read and
	 * Y up: an arrow up from the bottom of the middle to the middle, on up to a head where there is a way straight on, and
	 * out to a head at either side where there is a way that way; what each way says at its head, its lines one under the
	 * other -- above for straight on, beside for the turns -- as big as their room holds. Triangles, three corners each,
	 * counter-clockwise. False where the font cannot be read.
	 */
	DREAMCITYELEMENTS_API bool ShapeSign(const FDreamCityDirections& Ways, double Width, double Height, const FString& FontFile, TArray<FVector2D>& OutCorners,
		FString* OutMissing = nullptr);
}
