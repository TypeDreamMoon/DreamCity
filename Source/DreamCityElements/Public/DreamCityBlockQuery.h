// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityBlockQuery.generated.h"

class UDreamCityData;
struct FDreamCityBlock;

/**
 * What a block of a city is known by beyond its identity -- where its middle is, how large it is, the region it is of and the
 * roads round it -- kept with what a game keeps by the block, a snapshot of its pieces or a save: what finds the block again
 * once the city is baked anew and the block's identity is no more (DreamCity::Blocks::Follow).
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityBlockPrint
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FDreamCityId Id;

	UPROPERTY(SaveGame)
	FVector2D Centroid = FVector2D::ZeroVector;

	/** cm^2. */
	UPROPERTY(SaveGame)
	double Area = 0.0;

	UPROPERTY(SaveGame)
	FName Region;

	/** The parent edges round it, sorted. */
	UPROPERTY(SaveGame)
	TArray<FDreamCityId> Parents;

	/** Where its boundary turns from one parent edge to another, sorted (FDreamCityBlockCorners): what tells it from another
	 *  round by as many of the same roads. */
	UPROPERTY(SaveGame)
	TArray<FDreamCityId> Corners;
};

/**
 * Where a city's blocks are: each block's shape, to the road centrelines round it, by square cells of the plane. A point on a
 * road's sidewalk is in the block on its side of the road; a point on a centreline or outside the city in none. Built from a
 * city's blocks as they are and never changed: pure, and any thread may ask of it.
 */
class DREAMCITYELEMENTS_API FDreamCityBlockIndex
{
public:
	/** How large a cell is, cm. */
	static constexpr double CellSize = 3200.0;

	explicit FDreamCityBlockIndex(const UDreamCityData& City);

	/** The index of the block (UDreamCityData::Blocks) Point is in, or INDEX_NONE. */
	int32 At(const FVector2D& Point) const;

	/** The indices of the blocks whose shapes a circle or a polygon -- a ring, either way round -- overlaps, by their shapes
	 *  and not their bounds, in the order of the city's blocks. */
	void Within(const FVector2D& Center, double Radius, TArray<int32>& Out) const;
	void In(TConstArrayView<FVector2D> Polygon, TArray<int32>& Out) const;

	/** The index of the block whose identity is Block, or INDEX_NONE. */
	int32 IndexOf(const FDreamCityId& Block) const;

	/** The corners of the block of index Block (FDreamCityBlockCorners), sorted; none for a block of no sides. */
	const TArray<FDreamCityId>& CornersOf(int32 Block) const;

	int32 Num() const
	{
		return Bounds.Num();
	}

	/** What the city's blocks were as the index was built: whether it is the index of them still. */
	uint64 GetKey() const
	{
		return Key;
	}

	static uint64 KeyOf(const UDreamCityData& City);

private:
	const UDreamCityData* City = nullptr;
	uint64 Key = 0;
	TArray<FBox2D> Bounds;
	TMap<FIntPoint, TArray<int32>> Cells;
	TMap<FDreamCityId, int32> ById;
	TArray<TArray<FDreamCityId>> Corners;

	void Candidates(const FBox2D& Box, TArray<int32>& Out) const;
};

/** A city's blocks asked of: where they are, what is within a circle or a polygon, and finding one again. Any thread; none
 *  changes anything. */
namespace DreamCity::Blocks
{
	/** The index of City's blocks, built once for its blocks as they are and kept while they stay so. */
	DREAMCITYELEMENTS_API TSharedRef<const FDreamCityBlockIndex> IndexOf(const UDreamCityData& City);

	/** The block Point is in; none on a road's centreline or outside the city. */
	DREAMCITYELEMENTS_API FDreamCityId BlockAt(const UDreamCityData& City, const FVector2D& Point);

	/** The blocks a circle or a polygon overlaps, by their shapes, sorted by identity: the same asking, the same answer. */
	DREAMCITYELEMENTS_API void BlocksWithin(const UDreamCityData& City, const FVector2D& Center, double Radius, TArray<FDreamCityId>& Out);
	DREAMCITYELEMENTS_API void BlocksIn(const UDreamCityData& City, TConstArrayView<FVector2D> Polygon, TArray<FDreamCityId>& Out);

	DREAMCITYELEMENTS_API const FDreamCityBlock* FindBlock(const UDreamCityData& City, const FDreamCityId& Block);

	/** The region Block is of, or None. */
	DREAMCITYELEMENTS_API FName RegionOf(const UDreamCityData& City, const FDreamCityId& Block);

	/** Block's print, Block one of City's. */
	DREAMCITYELEMENTS_API FDreamCityBlockPrint PrintOf(const UDreamCityData& City, const FDreamCityBlock& Block);

	/** How far a block's middle may have gone and still be found again by its print, cm, and how much smaller or larger it may
	 *  be, as a part. */
	inline constexpr double FollowWithin = 800.0;
	inline constexpr double FollowAreaRatio = 2.0;

	/**
	 * The block Print is of in City: the block of its identity; with none, the block of the same region whose middle is within
	 * FollowWithin of the print's and whose area is from half to twice its, the one sharing the most of its parent edges, then
	 * the most of its corners, then the nearest. Null where none is.
	 */
	DREAMCITYELEMENTS_API const FDreamCityBlock* Follow(const UDreamCityData& City, const FDreamCityBlockPrint& Print, bool* bOutById = nullptr);
}
