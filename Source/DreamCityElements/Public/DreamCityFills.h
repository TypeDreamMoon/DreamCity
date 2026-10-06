// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

// Fills: the roads a district lays inside a block the authored roads closed. Each fill is a pure function of
// the block's outline, an anchor and an axis the block's identity fixes, its parameters and a seed; what comes
// out is roads, each with its parent edge identity, for the layout to planarize with the roads around them.
//
// Identities never depend on positions. They count from the block's anchor -- the corner node with the smallest
// identity -- along its axis -- the direction of the smallest boundary parent edge leaving that node -- so a
// block keeps its fill's identities for as long as its boundary keeps its parent edges, however its corners are
// dragged. Jitter and every other random value are drawn after identities are assigned, from streams seeded by
// those identities.
//
// Roads run between points on the outline: they end on the roads around the block, where planarizing joins
// them.

/** Where a fill counts from. */
struct FDreamCityFillFrame
{
	/** The fill's district and the block it fills: the parents of every identity the fill makes. */
	FDreamCityId District;
	FDreamCityId Face;

	/** The block along its roads' centrelines, counter-clockwise, cm. */
	TArray<FVector2D> Polygon;

	/** The block's anchor node and the direction of its axis. */
	FVector2D Anchor = FVector2D::ZeroVector;
	FVector2D Axis = FVector2D(1, 0);

	/** The fill's own seed; every random stream derives from it and an identity. */
	uint64 Seed = 0;

	/** Keep each identity's readable recipe, for the identity sidecar. */
	bool bRecordRecipes = false;
};

/** One road a fill lays. */
struct FDreamCityFillRoad
{
	FDreamCityId ParentEdge;

	/** Empty unless the frame asked for recipes. */
	FString Recipe;

	FName Class;

	/** Ends on the block's outline, or at a crossing where a merge took the rest away. */
	TArray<FVector2D> Points;
};

/** A grid: two families of straight streets crossing at right angles. */
struct FDreamCityGridSettings
{
	/** Distance between neighbouring streets along the axis and across it, cm. */
	FVector2D Cell = FVector2D(9000, 6000);

	/** The grid turned from the block's axis, radians. */
	double Turn = 0;

	/** Each street moved sideways by up to this fraction of half its spacing. */
	double Jitter = 0;

	/** The chance that a stretch of street between two crossings is left out, joining the blocks either side. */
	double Merge = 0;

	/** A street whose middle lies closer than this fraction of its spacing to the block's edge is left out: it
	 *  would only cut a sliver off the block, or run along one of the block's own roads. */
	double MinGap = 0.35;

	FName Class;
};

/** Districts within a district: patches of a jittered hexagonal lattice, each the land nearest its lattice point,
 *  with a road along every border between two of them. */
struct FDreamCityPatchworkSettings
{
	/** Distance between neighbouring lattice points, cm. */
	double Spacing = 21000;

	/** Each lattice point moved by up to this fraction of half the spacing. */
	double Jitter = 0.5;

	/** A border road shorter than this fraction of the spacing is left out. */
	double MinRoad = 0.15;

	/** Class of the border roads. */
	FName Class;
};

/** Streets that wander: the borders of a heavily jittered lattice's cells, the way an old town's lanes run between
 *  plots that grew rather than were laid out. Borders meet three at a time at odd angles; dropping some joins
 *  plots into larger irregular blocks. */
struct FDreamCityOrganicSettings
{
	/** Distance between neighbouring lattice points, cm: about the size of a block. */
	double Spacing = 3100;

	/** Each lattice point moved by up to this fraction of half the spacing. */
	double Jitter = 0.9;

	/** The chance that a border carries no street. */
	double Drop = 0.12;

	/** A street shorter than this fraction of the spacing is left out. None by default: leaving a short street
	 *  out would part the two lanes it joins, where merging its two junctions makes one crossing of them. */
	double MinRoad = 0;

	FName Class;
};

/** One patch: a district of its own, H(District, district, "patch", face, i, j) from its lattice position. */
struct FDreamCityPatch
{
	FDreamCityId Id;
	FIntPoint Lattice = FIntPoint::ZeroValue;

	/** Its jittered lattice point: the land nearest it is the patch's. */
	FVector2D Site = FVector2D::ZeroVector;

	/** Its share of the block, counter-clockwise; for drawings and for asking which patch a point is in. */
	TArray<FVector2D> Polygon;

	uint64 Seed = 0;
};

struct FDreamCityFillResult
{
	TArray<FDreamCityFillRoad> Roads;

	/** Patchwork only. */
	TArray<FDreamCityPatch> Patches;
};

/**
 * A grid. Street k of axis U runs along the grid's first direction, k spacings across from the anchor; street k
 * of axis V runs across it. A street the outline cuts into several pieces, or a merge breaks into several
 * stretches, gives one road per run: H(Edge, district, "grid", face, axis, k, piece, first stretch).
 */
DREAMCITYELEMENTS_API FDreamCityFillResult FillGrid(const FDreamCityFillFrame& Frame, const FDreamCityGridSettings& Settings);

/**
 * A patchwork. Border roads are H(Edge, district, "patchwork", face, smaller patch, larger patch, piece). Which
 * patch a later block belongs to is the patch whose site is nearest the block: Voronoi cells are exactly that.
 */
DREAMCITYELEMENTS_API FDreamCityFillResult FillPatchwork(const FDreamCityFillFrame& Frame, const FDreamCityPatchworkSettings& Settings);

/**
 * Organic streets. Each border is a road, H(Edge, district, "organic", face, i, j, i', j', piece) from the lattice
 * positions of its two cells, the earlier row first; whether it is dropped is drawn from that identity.
 */
DREAMCITYELEMENTS_API FDreamCityFillResult FillOrganic(const FDreamCityFillFrame& Frame, const FDreamCityOrganicSettings& Settings);

struct FDreamCityNetwork;
struct FDreamCityBlock;

namespace DreamCity
{
	/**
	 * The frame a fill counts from in a block: the block's outer outline, its anchor -- the node on its boundary
	 * with the smallest identity -- and its axis, the direction a boundary road leaves the anchor in, the road with
	 * the smallest parent edge identity among those that do. The seed is H(seed, district seed, block). Holes are
	 * not part of the outline: a fill lays its roads across them.
	 */
	DREAMCITYELEMENTS_API FDreamCityFillFrame FillFrameOf(const FDreamCityNetwork& Network, const FDreamCityBlock& Block, const FDreamCityId& District,
		uint64 DistrictSeed, bool bRecordRecipes = false);
}
