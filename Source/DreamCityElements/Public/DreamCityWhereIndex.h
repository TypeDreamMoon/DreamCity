// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityData;

/**
 * What of a baked city lies where on its ground: its lots and its blocks, each found by a grid of squares Cell wide, built once
 * of the city as it is (Query.md, Where a place is). A few megabytes for a city of twenty thousand lots; anything may ask it, on
 * any thread, once it is built. Built again when the city is baked again: Revision says of which bake it is.
 */
class DREAMCITYELEMENTS_API FDreamCityWhereIndex
{
public:
	/** How wide a square of the grid is, cm. */
	static constexpr double Cell = 3200.0;

	explicit FDreamCityWhereIndex(const UDreamCityData& City);

	/**
	 * The lot Location stands in, by index into the city's Lots; INDEX_NONE where none does -- on a road, in a yard of no lot,
	 * out of the city. Of lots over one another -- a piece of a building on a deck over the street's -- the highest whose ground is
	 * no more than a metre over Location; the lowest where every one's is.
	 */
	int32 LotAt(const FVector& Location) const;

	/** The block Location is in, by index into the city's Blocks: its area between the centrelines of the roads round it, a road's
	 *  nearer half with it; INDEX_NONE out of every block. */
	int32 BlockAt(const FVector2D& Point) const;

	/** The bake it was built of (UDreamCityData::Revision). */
	int32 GetRevision() const { return Revision; }

	SIZE_T GetAllocatedSize() const;

private:
	const UDreamCityData* City = nullptr;
	int32 Revision = INDEX_NONE;
	TMap<FIntPoint, TArray<int32>> LotsIn;
	TMap<FIntPoint, TArray<int32>> BlocksIn;
	TArray<FBox2D> LotBounds;
	TArray<FBox2D> BlockBounds;
};
