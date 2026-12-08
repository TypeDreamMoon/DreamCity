// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

// Fills: the roads a district lays inside a block the authored roads closed. Each fill is a pure function of
// the block's outline, its holes and what it holds, an anchor and an axis the block's identity fixes, its parameters
// and a seed; what comes
// out is roads, each with its parent edge identity, for the layout to planarize with the roads around them.
//
// Identities never depend on positions. They count from the block's anchor -- the corner node with the smallest
// identity -- along its axis -- the direction of the smallest boundary parent edge leaving that node -- so a
// block keeps its fill's identities for as long as its boundary keeps its parent edges, however its corners are
// dragged. Jitter and every other random value are drawn after identities are assigned, from streams seeded by
// those identities.
//
// A fill lays its roads only where they may run: inside the block, outside its holes, and clear of what the block
// holds that no road crosses -- a landmark's ground, the strip under a ramp too low to pass under. Roads run between
// points on the edge of that: on the roads around the block and round its holes they end where planarizing joins them;
// at what they keep clear of, they are joined by a street along it or taken back to the last street they cross
// (DreamCity::MeetObstacles), so no road a fill lays ends on nothing. Under a raised road high enough to pass under they
// cross, but a grid lays none along it there or beside it, as near as its streets keep apart (FDreamCityFillOverhead).

/** What a fill keeps its roads clear of inside its block. */
struct FDreamCityFillObstacle
{
	/** Its identity: the parent of a street a fill lays along it. */
	FDreamCityId Id;

	/** Where no centreline of the fill's roads may run, counter-clockwise, cm: the ground itself, grown by how far the
	 *  roads keep off it and by their own half width and sidewalk. */
	TArray<FVector2D> Ring;

	/** Whether the fill's roads that reach it are joined by a street along its edge, as round a landmark's ground the
	 *  lots face; else each is taken back to the last street it crosses, as from a ramp nothing reaches. */
	bool bFrontage = false;
};

/** A raised road high enough over the block for its roads to pass under: they may cross under it, but none runs along
 *  under it or beside it, as near as it keeps its other streets apart. */
struct FDreamCityFillOverhead
{
	/** Its middle, in plan, cm. */
	TArray<FVector2D> Line;

	/** How far out from its middle the ground under it is kept open, and a road of the fill's half width and sidewalk
	 *  more, cm. */
	double HalfWidth = 0;
};

/** A road round the block, for a fill that asks which of them is the quietest (FillLoop). */
struct FDreamCityFillStreet
{
	/** Its middle, in plan, cm. */
	TArray<FVector2D> Line;

	/** How far it reaches out from its middle -- its half width and its sidewalk -- cm: the narrower, the quieter. Negative
	 *  for an edge no lane leaves by: the city's boundary, water, a wall, a way for people on foot alone. */
	double Reach = 0;

	/** How far along it from its first point and from its last a road of the fill meeting it keeps from the junction there,
	 *  cm: what that junction asks of it and what one where the fill's road meets it would (DreamCity::JunctionNeed), so the
	 *  two are not merged into one, and the straight the road keeps between them. Negative where the caller does not say. */
	double StartKeep = -1;
	double EndKeep = -1;
};

/** Where a fill counts from. */
struct FDreamCityFillFrame
{
	/** The fill's district and the block it fills: the parents of every identity the fill makes. */
	FDreamCityId District;
	FDreamCityId Face;

	/** The block along its roads' centrelines, counter-clockwise, cm. */
	TArray<FVector2D> Polygon;

	/** Its holes along roads' centrelines: the roads round a block inside it, water or a wall lying in it. Its roads end on
	 *  them as on its outline. */
	TArray<TArray<FVector2D>> Holes;

	/** What its roads keep clear of. */
	TArray<FDreamCityFillObstacle> Obstacles;

	/** The raised roads its roads pass under. */
	TArray<FDreamCityFillOverhead> Overheads;

	/** The roads round it (DreamCity::FillFrameOf). */
	TArray<FDreamCityFillStreet> Streets;

	/** How far apart a road of the fill and one of the block's own need their centrelines to run side by side, cm: a gap
	 *  narrower than this between the block's roads and what the fill keeps clear of holds no road, and is kept clear
	 *  with it, so the street along an obstacle there runs on to the block's road instead. */
	double Room = 0;

	/** How far a road of the fill reaches out from its middle -- its half width and sidewalk -- cm. A street laid along an
	 *  obstacle is of the fill's class, so the fill's other roads keep twice this off its middle where they run beside it
	 *  (DreamCity::MeetObstacles). None, and they are left as the fill laid them. */
	double Reach = 0;

	/** The block's anchor node and the direction of its axis. */
	FVector2D Anchor = FVector2D::ZeroVector;
	FVector2D Axis = FVector2D(1, 0);

	/** Where what the fill asks of the block is asked, and how large it is, cm^2: the block's own centroid and area for a block
	 *  of one part with no hole, else its part's outline's centroid and the part's area (DreamCity::FillFrameOf). */
	FVector2D Centroid = FVector2D::ZeroVector;
	double Area = 0;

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

	/** A street all round an obstacle the block holds: its last point runs back to its first. */
	bool bClosed = false;

	/** The obstacle a street along one runs along (DreamCity::MeetObstacles); none for any other road. */
	FDreamCityId Along;

	/** Ends a hand holds where they are -- a kept road's locked ends (DreamCityKeptStreets.h): JoinFillEnds leaves them. */
	bool bStartHeld = false;
	bool bEndHeld = false;

	/** Drawn by hand, a spline the city reads as a small road (DreamCityKeptStreets.h): the level's, so never kept. */
	bool bDrawn = false;

	/** Drawn new by hand, not a road a fill laid drawn as a spline (FDreamCityKeptStreet::bMeetsNear): its ends stay where
	 *  the hand put them, and laid it is taken as a road drawn by hand (FDreamCityRoad::bDrawnNew). One a fill laid, drawn,
	 *  is laid again as that fill laid it. */
	bool bDrawnNew = false;

	/** Bent by a hand (DreamCityRoadEdits.h): the pipeline holds it as it holds a road drawn by hand. */
	bool bHeld = false;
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

	/** Where the city says no turn, the grid runs square to its block's main road instead of along an axis far off it
	 *  (DreamCity::BuildCity). */
	bool bSquare = true;

	/** Each street moved sideways by up to this fraction of half its spacing. */
	double Jitter = 0;

	/** The chance that a stretch of street between two crossings is left out, joining the blocks either side. */
	double Merge = 0;

	/** A street whose middle lies closer than this fraction of its spacing to the block's edge is left out: it
	 *  would only cut a sliver off the block, or run along one of the block's own roads. One whose middle only passes near
	 *  a hole's road is laid, but for its stretches running along the hole. */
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

	/** Keep the room a road of the fill needs beside the block's own (FDreamCityFillFrame::Room) clear of the patches'
	 *  corners: a border ending at a corner of three patches within it is carried on to the block's road, and one wholly
	 *  within it left out (Docs/Fills.md, Patchwork). On unless a city says Room = false; off, every border is laid as
	 *  drawn, as it was before the patchwork could keep room. */
	bool bRoom = true;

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

/**
 * Lanes in a U, the way homes are reached off a quiet street: each lane leaves one of the block's quietest roads, runs
 * along it a depth in, and comes back to it, a row of homes between the two. A road long enough takes several side by
 * side, a depth apart; a block deep enough takes one off another of its roads too, where it keeps clear of the first.
 */
struct FDreamCityLoopSettings
{
	/** How far in from the road it leaves a lane runs along it, middle to middle, cm. A block too shallow for it takes a
	 *  lane as deep as it allows, down to half of this or the room a road of the fill needs beside the block's, and none
	 *  where it allows less. */
	double Depth = 3000;

	/** How far along its road one lane runs at most, cm: a longer road takes several. */
	double Span = 12000;

	/** How far along its road one lane runs at least, cm: a road too short for one takes none. */
	double MinSpan = 3000;

	/** The radius a lane turns on from its legs into its stretch along the road, cm. */
	double Radius = 600;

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

/**
 * Lanes in a U. The block's outline is taken as straight runs, k counted from the corner at or after the one nearest its
 * anchor -- a corner turns more than 15 degrees, and a run bending more than 1.5 m off its chord is parted there too --
 * and the runs are tried quietest first (the road along each reaching least out from its middle, FDreamCityFillFrame::
 * Streets), then longest, then by k. Along a run, the lanes keep the room a road of the fill needs from its ends and 2 m
 * more -- or, where the road there says what the junction at that end and one of a lane would ask of it and a straight
 * between them (FDreamCityFillStreet::StartKeep, EndKeep), that, if it is more: so neither is merged into the other, and the
 * lane dragged to the corner, nor the two overlap on the road between them. Its legs keep the same, each way, from a
 * junction where the road ends between the run's corners: one that would stand nearer is drawn back to the edge of what is
 * kept, toward the other leg, and a lane left shorter than MinSpan is not laid. Each is
 * H(Edge, district, "loop", face, k, i), i counted along the run. A lane is laid where all of it lies in the block, clear
 * of its holes and obstacles, as far from its edge as a road of the fill needs wherever it is deeper in than that and no
 * nearer any other edge than its own road where it is not, and clear of every lane laid before it; else shallower, and
 * else not at all. Nothing is random.
 */
DREAMCITYELEMENTS_API FDreamCityFillResult FillLoop(const FDreamCityFillFrame& Frame, const FDreamCityLoopSettings& Settings);

struct FDreamCityNetwork;
struct FDreamCityBlock;

namespace DreamCity
{
	/**
	 * The frame a fill counts from in a part of a block (FDreamCityBlock::Shape, the first unless Part says): the part's
	 * outline and its holes, its anchor -- the node on its outline with the smallest identity, a hole's left out -- and its
	 * axis, the direction an outline road leaves the anchor in, the road with the smallest parent edge identity among those
	 * that do -- toward its next junction where a hand bent it or moved a junction of it (FDreamCityParentEdge::bHeld); and
	 * every road round the block, as wide as each reaches. The seed is H(seed, district seed, block); a part past the first
	 * is its own face, H(block, "part", its anchor). It keeps clear of nothing: what the block holds is the caller's to add
	 * (FDreamCityFillFrame::Obstacles).
	 */
	DREAMCITYELEMENTS_API FDreamCityFillFrame FillFrameOf(const FDreamCityNetwork& Network, const FDreamCityBlock& Block, const FDreamCityId& District,
		uint64 DistrictSeed, bool bRecordRecipes = false, int32 Part = 0);

	/**
	 * Joins the ends of a fill's roads that stop short. An end that touches neither the block's outline nor another road of
	 * the fill, and lies within Reach of one of them, moves to the nearest point of it, unless its road would then cross
	 * another. Fills leave such ends where they drop a road that was too short: a patchwork's border that ran into the
	 * dropped ones ends where they began, a hand's breadth from the outline. Ends on the block's roads nearer each other than
	 * two roads need side by side then meet halfway, on the nearest of them, the nearest two first; ends that meet already
	 * are one junction and stay. Roads keep their identities, and the same fill gives the same result. A street along an
	 * obstacle is MeetObstacles', laid after the fill's roads are joined: one kept with them is neither joined nor joined to,
	 * so a block that takes its roads again joins them as its fill did. A road drawn new by hand ends where the hand put it, met to
	 * the block's edge as kept roads are (FDreamCityFillRoad::bDrawnNew): it is joined to, but its ends never move.
	 */
	DREAMCITYELEMENTS_API void JoinFillEnds(const FDreamCityFillFrame& Frame, FDreamCityFillResult& Result, double Reach = 800.0);

	/**
	 * Where a fill's roads end at an obstacle (FDreamCityFillObstacle), so that none ends on nothing. Each stretch of an
	 * obstacle with a frontage that the fill's roads reach -- its edge between two of the block's roads, or all the way
	 * round -- gets a street along all of it, of the class of the first road reaching it: H(Edge, district, "frontage",
	 * face, obstacle, first road), the first by identity -- unless a street runs along it already, one kept as a fill laid
	 * it: met again, a fill's roads stay as they were. A road reaching an obstacle without one is taken back to the
	 * last road it crosses or that meets it, or left out where none does; and a road that ended on one taken back or left
	 * out is in turn, until none is left ending on nothing. Roads keep their identities, and the same fill gives the same
	 * result.
	 */
	DREAMCITYELEMENTS_API void MeetObstacles(const FDreamCityFillFrame& Frame, FDreamCityFillResult& Result);
}
