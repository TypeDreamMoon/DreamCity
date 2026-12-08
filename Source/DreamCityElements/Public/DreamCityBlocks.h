// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityBlocks.generated.h"

struct FDreamCityNetwork;

/** One side of a sub-edge that bounds a block. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityBlockSide
{
	GENERATED_BODY()

	/** Index into FDreamCityNetwork::SubEdges. */
	UPROPERTY()
	int32 SubEdge = INDEX_NONE;

	/** The block lies on the sub-edge's right, as a driver along its points sees it in Unreal's world (+Y is on the
	 *  right of a road running along +X); otherwise on its left. Walking the block's boundary counter-clockwise in
	 *  X/Y terms runs along the points of a sub-edge it lies on the right of. */
	UPROPERTY()
	bool bRight = false;
};

/**
 * A block: a bounded face of the ground layer's roads, H(Face, {parent edges on its boundary}). The boundary
 * is every sub-edge with the block on one side only: a dead end, or a road lying loose inside the block, has
 * the block on both sides and is a spike, not boundary, so adding one keeps the block. A loop of roads lying
 * loose inside is a hole, and its roads are boundary.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityBlock
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	/** The parent edges on the boundary, sorted: the recipe. */
	UPROPERTY()
	TArray<FDreamCityId> Parents;

	/** Several blocks share the parent edges and the corner junctions; this one is told apart by the order of their
	 *  centroids, quantised to a metre, and its identity may change when the geometry moves. */
	UPROPERTY()
	bool bPositionAnchored = false;

	/** The tie-break ordinal among the blocks sharing its parent edges and corners, or INDEX_NONE. */
	UPROPERTY()
	int32 Ordinal = INDEX_NONE;

	/** The block's area between road centrelines; usually one part. */
	UPROPERTY()
	TArray<FDreamCityArea> Shape;

	UPROPERTY()
	TArray<FDreamCityBlockSide> Sides;

	/** Sub-edges with the block on both sides, by index. */
	UPROPERTY()
	TArray<int32> Spikes;

	/** cm^2. */
	UPROPERTY()
	double Area = 0;

	UPROPERTY()
	FVector2D Centroid = FVector2D::ZeroVector;

	/** The region it is of, by where its middle lies (FDreamCityRegion; City.md, Regions), or None. */
	UPROPERTY()
	FName Region;
};

struct DREAMCITYELEMENTS_API FDreamCityBlocksResult
{
	/** Sorted by identity. */
	TArray<FDreamCityBlock> Blocks;
	TArray<FDreamCityDiagnostic> Diagnostics;
	TArray<FDreamCityIdentityRecord> Identities;
};

/**
 * The corners of a network's blocks: where a block's boundary turns from one parent edge to another, each named by the parent
 * edges of the block meeting there and how many nodes where they all meet come before it along the smallest of them -- so a road
 * from beyond ending at a corner, which renames its junction, leaves the corner's name. What tells apart blocks sharing their
 * parent edges (FindBlocks), and what a block's print keeps (FDreamCityBlockPrint). Holds the network by reference.
 */
class DREAMCITYELEMENTS_API FDreamCityBlockCorners
{
public:
	explicit FDreamCityBlockCorners(const FDreamCityNetwork& InNetwork);

	/** Block's corners, sorted; none for a block of no sides. */
	TArray<FDreamCityId> Of(const FDreamCityBlock& Block) const;

private:
	const FDreamCityNetwork& Network;

	/** By node: where along each parent edge meeting there it lies, the least where a closed road meets itself. */
	TArray<TMap<FDreamCityId, double>> Along;

	/** By parent edge: the nodes along it. */
	TMap<FDreamCityId, TArray<int32>> NodesAlong;
};

namespace DreamCity
{
	/**
	 * The blocks of a network: the bounded faces of its ground layer, from PCGEx's cluster-free planar face
	 * enumerator, the outside left out. A boundary road (EDreamCityRoadKind::Boundary) is a parent edge like
	 * any other, and faces outside it are not blocks.
	 */
	DREAMCITYELEMENTS_API FDreamCityBlocksResult FindBlocks(const FDreamCityNetwork& Network, bool bRecordRecipes = false);
}
