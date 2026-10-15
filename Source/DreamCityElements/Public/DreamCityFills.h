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

	/** When it is asked of each block instead -- follow(), a draw -- the expression of the city's that says it, degrees
	 *  (FDreamCityDefinition::Expressions); INDEX_NONE when Turn says it. */
	int32 TurnExpr = INDEX_NONE;

	/** Each street moved sideways by up to this fraction of half its spacing. */
	double Jitter = 0;

	/** The chance that a stretch of street between two crossings is left out, joining the blocks either side. */
	double Merge = 0;

	/** A street whose middle lies closer than this fraction of its spacing to the block's edge is left out: it
	 *  would only cut a sliver off the block, or run along one of the block's own roads. */
	double MinGap = 0.35;

	/** The chance that a stretch of a cell's middle, between two crossings, is a back alley: a strip of paving between
	 *  the two rows of lots that face the streets along the cell's long sides. Alleys are not roads. */
	double Alley = 0;

	/** How wide a back alley is, cm. */
	double AlleyWidth = 260;

	FName Class;
};

/** A back alley a grid leaves through a cell: no lot reaches into it. */
struct FDreamCityFillAlley
{
	/** Its middle, cm. */
	TArray<FVector2D> Points;

	/** cm. */
	double Width = 0;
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

/**
 * Streets that follow a field: at every point of the block, the two directions at right angles that the lines of
 * the field nearest it run in, blended by nearness. Streets are traced along those directions from a lattice of
 * seeds a spacing apart, so they bend with curved roads and stay about a spacing from their neighbours.
 */
struct FDreamCityTensorSettings
{
	/** Distance between neighbouring streets, cm. */
	double Spacing = 6000;

	/** The lines the field follows, cm; none follows the block's own roads, its outline. */
	TArray<TArray<FVector2D>> Field;

	/** No street starts closer than this fraction of the spacing to the block's edge: it would run along one of the
	 *  block's own roads. */
	double MinGap = 0.35;

	/** A street shorter than this fraction of the spacing is left out. */
	double MinRoad = 0.25;

	FName Class;
};

/**
 * Farmland: the block split, and its pieces split again, across the longer side of each one's smallest bounding
 * rectangle until every piece is no longer than the size it drew, with a track along every cut. Each field is a block
 * the tracks close, and a lot of its own.
 */
struct FDreamCityFieldSettings
{
	/** How long a field's longer side may be, cm: each piece draws its own between the two. */
	double SizeMin = 6000;
	double SizeMax = 14000;

	/** The hedge round each field, cm: its lot carries it as lot.hedge, for the grammar. */
	double Hedge = 200;

	/** A track shorter than this fraction of the smallest size is left out, joining the two fields it would part. */
	double MinRoad = 0.15;

	/** The fields' sides run along Orient and across it, radians from the block's axis; without it each piece is cut
	 *  across the longer side of the smallest box round it. */
	bool bOriented = false;
	double Orient = 0;

	/** When Orient is asked of each block -- follow(), a draw -- the expression of the city's that says it, degrees;
	 *  INDEX_NONE when Orient says it. */
	int32 OrientExpr = INDEX_NONE;

	/** Class of the tracks. */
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

	/** Grid only: its back alleys. */
	TArray<FDreamCityFillAlley> Alleys;
};

/**
 * A grid. Street k of axis U runs along the grid's first direction, k spacings across from the anchor; street k
 * of axis V runs across it. A street the outline cuts into several pieces, or a merge breaks into several
 * stretches, gives one road per run: H(Edge, district, "grid", face, axis, k, piece, first stretch). With an Alley
 * chance, the middle of the cells between streets k and k + 1 of the axis along the cells' long sides is a back alley
 * stretch by stretch between the streets crossing it, each drawn from street k's stream.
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

/**
 * Streets along a field. Seeds lie on a lattice a spacing apart, counted from the block's anchor along its axis (i)
 * and across it (j). From each seed, in order of i then j, a street is traced each way along the field's direction
 * nearest the axis (family 0) and the one nearest across it (family 1), unless a street running that way already
 * passes near. A street ends where it leaves the block, or where it comes alongside another; an end of the second
 * kind is cut back to the last street it crossed, so nothing is left hanging inside the block. A street that comes
 * round to where it started ends there. Each is H(Edge, district, "tensor", face, family, k, n): k is its seed's
 * place across it (j for family 0, i for family 1), n counts the streets that started at the same k before it.
 * Nothing is random: the same block and settings give the same streets to the bit.
 */
DREAMCITYELEMENTS_API FDreamCityFillResult FillTensor(const FDreamCityFillFrame& Frame, const FDreamCityTensorSettings& Settings);

/**
 * Fields. A piece of the block is named by the path of cuts that made it, "" the block itself, then for each cut "/0"
 * for the part behind it along the piece's longer side and "/1" for the part beyond, ".k" added when the cut leaves
 * several parts on one side, counted along the cut. A piece draws its size and where across it the cut falls from a
 * stream seeded by H(Edge, district, "fields", face, path) alone; a piece longer than its size is cut, and the cut is a
 * track per run of it inside the piece, H(Edge, district, "fields", face, path, run). Neither the city's seed nor any
 * other piece moves a cut.
 */
DREAMCITYELEMENTS_API FDreamCityFillResult FillFields(const FDreamCityFillFrame& Frame, const FDreamCityFieldSettings& Settings);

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

	/**
	 * Joins the ends of a fill's roads that stop short. An end that touches neither the block's outline nor another road of
	 * the fill, and lies within Reach of one of them, moves to the nearest point of it, unless its road would then cross
	 * another. Fills leave such ends where they drop a road that was too short: a patchwork's border that ran into the
	 * dropped ones ends where they began, a hand's breadth from the outline. Roads keep their identities, and the same
	 * fill gives the same result.
	 */
	DREAMCITYELEMENTS_API void JoinFillEnds(const FDreamCityFillFrame& Frame, FDreamCityFillResult& Result, double Reach = 800.0);
}
