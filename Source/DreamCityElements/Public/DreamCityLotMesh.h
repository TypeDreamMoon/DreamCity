// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// A block's lots, and the land among them no lot holds, as one partition of the ground: every corner once, every boundary
// between two regions once. What moves a corner or a boundary moves it for whatever lies on either side, so the lots go on
// meeting edge to edge, with no slit between them, whatever is done to them once they are cut. Rings are counter-clockwise
// lists of corner indices, with no holes; lengths in centimetres.

struct DREAMCITYELEMENTS_API FDreamCityLotMesh
{
	/** Corners nearer each other than this are one corner, and a corner this near an edge lies on it, cm: the booleans'
	 *  rounding, well past their grid, and far short of anything a lot is drawn with. */
	static constexpr double Same = 1.0e-4;

	struct FRegion
	{
		/** Corner indices, counter-clockwise, no corner twice. Empty once the region is gone. */
		TArray<int32> Ring;

		/** Whose it is: the caller's lot, or INDEX_NONE for land no lot holds. */
		int32 Owner = INDEX_NONE;
	};

	TArray<FVector2D> Points;
	TArray<FRegion> Regions;

	/**
	 * The mesh of rings, each counter-clockwise or clockwise but without holes: region I of ring I, with Owners[I].
	 * Corners within Tolerance of each other are one -- where they stand the one of them that stands first, westmost then
	 * southmost, whatever order they are given in; a corner within Tolerance of another ring's edge splits that edge, so two
	 * boundaries drawn a hair apart are one; a ring that runs out and back along itself loses the hair, and one that comes by
	 * a corner twice keeps its larger loop, the rest given to no lot. Where two rings claim the same side of a boundary the
	 * first keeps it, and OutOverlaps counts it.
	 */
	static FDreamCityLotMesh Build(TConstArrayView<TArray<FVector2D>> Rings, TConstArrayView<int32> Owners, int32* OutOverlaps = nullptr, double Tolerance = Same);

	bool IsLive(const int32 Region) const
	{
		return Regions.IsValidIndex(Region) && Regions[Region].Ring.Num() >= 3;
	}

	/** The region whose ring runs from corner From to corner To, or INDEX_NONE. */
	int32 RegionAlong(int32 From, int32 To) const;

	/** The region an owner holds, or INDEX_NONE: the first, where it holds more. */
	int32 RegionOf(int32 Owner) const;

	TArray<FVector2D> RingOf(int32 Region) const;
	double AreaOf(int32 Region) const;

	/** How long the boundary two regions share is. */
	double SharedLength(int32 A, int32 B) const;

	/** The live regions across a region's boundary, each with how much of it they share, in the order its ring meets them. */
	TArray<TPair<int32, double>> Neighbours(int32 Region) const;

	/** The one ring round two regions, as corners: false where they share no boundary, or what they make together is not one
	 *  ring without holes. */
	bool JoinedRing(int32 A, int32 B, TArray<int32>& OutRing) const;

	/** Region From joins region Into, whose ring then goes round both; From is gone. False, and nothing changes, where
	 *  JoinedRing is. */
	bool Join(int32 Into, int32 From);

	/** A corner at Point on the edge between corners From and To, put into every ring that runs along that edge, either way:
	 *  its index. The corner already there where Point is within Same of one. */
	int32 InsertCorner(int32 From, int32 To, const FVector2D& Point);

	/**
	 * Cuts a region in two along the straight line from its corner A to its corner B: it keeps its ring from A round to B,
	 * the rest -- from B round to A -- is a new region of NewOwner, whose index comes back. INDEX_NONE, and nothing changes,
	 * where A and B are beside each other, the line leaves the region, or it crosses an edge.
	 */
	int32 Split(int32 Region, int32 A, int32 B, int32 NewOwner);

	/** Takes the corners out of every ring they are in. The caller sees that every ring stays sound: each corner lies between
	 *  corners its rings keep, on a boundary nothing else crosses once it is gone. */
	void RemoveCorners(const TSet<int32>& Corners);

	/**
	 * Takes out corners that are no corner -- within StraightDeviation of the line between their neighbours, the same
	 * regions on either side of both their edges -- and makes edges shorter than MinEdge one corner, where every ring stays
	 * sound: the corner more edges meet at stays, else one on the land's edge, else the first. A region left with fewer than
	 * three corners is gone.
	 */
	void Clean(double MinEdge, double StraightDeviation);

	/** Whether the mesh is what it promises -- rings simple and counter-clockwise, each boundary once, no corner on an edge
	 *  and no two edges crossing -- and why not, when it is not. */
	bool IsSound(FString* OutWhy = nullptr) const;

private:
	/** The region of each edge, from corner to corner as its ring runs. */
	TMap<uint64, int32> EdgeRegion;

	static uint64 Key(int32 From, int32 To)
	{
		return (static_cast<uint64>(static_cast<uint32>(From)) << 32) | static_cast<uint32>(To);
	}

	void Index();
};
