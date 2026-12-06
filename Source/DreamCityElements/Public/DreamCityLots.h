// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityLot.h"
#include "DreamCityLots.generated.h"

struct FDreamCityBlock;
struct FDreamCityNetwork;
struct FDreamCityStreets;

/** What becomes of a block's land no frontage reaches. */
UENUM()
enum class EDreamCityInnerLand : uint8
{
	/** Inner lots, each facing no street. */
	Lots,
	/** Open ground: the lots around it are its courtyard's walls. */
	Courtyard,
	/** Once every frontage is cut, each frontage lot grows deeper along its own cell: to the middle of the block where
	 *  a street lies opposite, to its far side where none does. What is still left goes to the lot it shares the most
	 *  boundary with where that leaves the lot a shape a building fits, and is open ground where not. */
	Merge,
};

/** What open public ground is: paved, or green. The lots round it face it. */
enum class EDreamCityOpenKind : uint8
{
	/** A landmark's setback ground, a plaza, a square. */
	Plaza,
	/** A park. */
	Park,
};

/** Something raised over the ground that the lots keep from under: a rail line's deck, its middle at its own heights, open or
 *  a loop, half its width, and how much further either side the ground is kept open for its piers, cm. One that passes
 *  through the buildings instead keeps that much off their walls (DreamCityThrough.h). */
struct DREAMCITYELEMENTS_API FDreamCityOverhead
{
	TArray<FVector> Line;
	bool bClosed = false;
	double HalfWidth = 0.0;
	double Margin = 0.0;
	bool bThrough = false;
};

/** Open public ground inside a block that no lot may take, as a ring, cm. */
struct DREAMCITYELEMENTS_API FDreamCityOpenGround
{
	EDreamCityOpenKind Kind = EDreamCityOpenKind::Plaza;
	TArray<FVector2D> Ring;
};

/**
 * How a district cuts its blocks into lots: `Lots = subdivide(...)`.
 * Lengths in centimetres, areas in square centimetres, angles in degrees.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLotRules
{
	GENERATED_BODY()

	/** The ground's height at a place, where the city gives it (FDreamCityGroundField): what a sunken road is measured below to
	 *  know whether it is open to the sky. Unset, the height of the ground road nearest it. */
	TFunction<double(const FVector2D&)> GroundAt;

	/** A lot's frontage is drawn as FrontageMin + (FrontageMax - FrontageMin) * u^FrontageSkew, u uniform in
	 *  [0, 1): a skew above 1 favours narrow lots. */
	UPROPERTY()
	double FrontageMin = 500.0;

	UPROPERTY()
	double FrontageMax = 950.0;

	UPROPERTY()
	double FrontageSkew = 1.0;

	/** The chance a lot is a wide one, its frontage multiplied by WideFactor. */
	UPROPERTY()
	double Wide = 0.0;

	UPROPERTY()
	double WideFactor = 2.1;

	/** How deep a lot reaches from its street. Land deeper than this is cut off and becomes inner lots.
	 *  0 means no limit. */
	UPROPERTY()
	double MaxDepth = 3000.0;

	/** Each cut leans off the street's normal by an angle drawn in [-Angle, Angle]. */
	UPROPERTY()
	double Angle = 0.0;

	/** Pieces smaller than this are not lots: they stay open ground. */
	UPROPERTY()
	double MinArea = 600000.0;

	/** A lot larger than this is cut in two across its longest side, and its halves again, while both halves keep
	 *  MinArea; a half that faces no street is an inner lot. 0 means no limit. */
	UPROPERTY()
	double MaxArea = 0.0;

	/** A lot no wider than this -- the largest circle that fits in it -- is no lot to build on: it joins the lot it
	 *  shares the longest boundary with, if the two together are wide enough, and stays open ground otherwise.
	 *  0 leaves thin lots as they are. */
	UPROPERTY()
	double MinWidth = 400.0;

	/** Steps and notches in a lot's footprint smaller than this are folded away: the boundary between two lots is
	 *  straightened where it jogs by less than half of it, and a bay or bulge narrower than it is filled. 0 leaves
	 *  footprints as they are cut. */
	UPROPERTY()
	double Notch = 200.0;

	/** A corner sharper than this has its tip cut off, degrees. 0 leaves sharp corners. */
	UPROPERTY()
	double MinCorner = 30.0;

	UPROPERTY()
	EDreamCityInnerLand Inner = EDreamCityInnerLand::Lots;

	/** Inner lots may reach a street through a pole this wide, cut out of a frontage lot beside them along its side:
	 *  flag lots. 0: they may not. */
	UPROPERTY()
	double Flag = 0.0;

	/** The district builds lots against each other ("Party = Shared"): the edges between them are shared walls,
	 *  each built by one of the two lots. */
	UPROPERTY()
	bool bPartyWalls = false;

	/** The block is not cut: its buildable land is one lot, as a block reserved whole for one grammar is. */
	UPROPERTY()
	bool bWhole = false;

	/** Land no lot may take, as rings, cm: the footprints of the landmarks standing in the block, grown by their
	 *  setbacks, and the back alleys a grid leaves through it. Zoning fills it; it is not saved. */
	TArray<TArray<FVector2D>> KeepOut;

	/** Open public ground inside the block that no lot may take either, as rings, cm: the ground round a landmark kept by its
	 *  setback. The lots round it face it: their edges along it are Front, tagged "open" and with the kind of ground. Zoning
	 *  fills it; it is not saved. */
	TArray<FDreamCityOpenGround> OpenGround;

	/** The open public ground across a street from the block, by the street's sub-edge: a block reserved as a park, a
	 *  plaza or a square. A lot's front edges along that street are tagged as the edges along open ground are. Zoning
	 *  fills it; it is not saved. */
	TMap<FDreamCityId, EDreamCityOpenKind> OpenAcross;

	/** What is raised over the block, besides its raised roads: the ground under it is kept open for its piers, carved out of
	 *  the lots once they are cut, as under a raised road. Zoning fills it; it is not saved. */
	TArray<FDreamCityOverhead> Overhead;

	/** How far past its sidewalks the ground under a raised road is kept open, by the road's class, cm; 3 m for a class not
	 *  here. Zoning fills it; it is not saved. */
	TMap<FName, double> RaisedClearance;

	/** The classes of the raised roads that pass through the buildings of the block instead, their clearance off the walls
	 *  (FDreamCityRoadClass::bThrough). Zoning fills it; it is not saved. */
	TSet<FName> Through;

	UPROPERTY()
	FDreamCityId District;
};

/** Why land of a block no lot holds is left so (FDreamCityOpenLand::Why). */
enum class EDreamCityOpenLandWhy : uint8
{
	/** Land the lots leave: a courtyard they shut in, spare land along a street, a strip before a building drawn by hand. */
	Left,

	/**
	 * A gap between lots, too small or too narrow for a lot or a yard: with lots all round it, under 20 m2, or under 2 m across
	 * somewhere; or under 2 m across with two lots or more along most of its edges, one end of it open -- the gap between two
	 * houses that opens onto their street. The buildings either side build their own walls along it, their lots' edges there
	 * tagged gap (DreamCity::LotEdgeTags::Gap), and it is dressed as a gap (DreamCityYards.h).
	 */
	Gap,
};

/**
 * Land of a block that no lot holds once its lots are cut -- a courtyard the lots shut in, a scrap no lot took, a strip left
 * open before a building drawn by hand -- as the block's mesh of lots has it, so that it meets the lots round it edge to edge.
 * What the yards are laid on (DreamCityYards.h); not kept in the asset.
 */
struct DREAMCITYELEMENTS_API FDreamCityOpenLand
{
	FDreamCityId Block;

	/** Why it is left open: a gap between lots, or land as the lots leave it. */
	EDreamCityOpenLandWhy Why = EDreamCityOpenLandWhy::Left;

	/** Counter-clockwise, without holes, cm. */
	TArray<FVector2D> Ring;

	/** Per edge, Ring[i] to Ring[i + 1], what lies across it, as a lot's edges say: a lot (Side, its identity), a street (Front,
	 *  its parent edge), open public ground (Front, tagged open and its kind), or nothing (Side, tagged boundary or wall where
	 *  the city's edge or a town wall is across). */
	TArray<FDreamCityLotEdge> Edges;

	/** The yard grammar it is dressed with, as zoning chose it for its block: a zone's over the block, else its district's.
	 *  None leaves it as it is. */
	FName Yard;
};

/**
 * A block inside its street lines: its land less what its streets and its dead ends, and their junctions, pave and walk on, as
 * they are shaped -- the land its lots are cut from, before anything is kept out of it. Open public ground in the block is
 * dressed on what of it lies here (DreamCity::DressOpenGround). Not kept in the asset.
 */
struct DREAMCITYELEMENTS_API FDreamCityBlockLand
{
	FDreamCityId Block;

	/** Counter-clockwise outers with their holes, cm. */
	TArray<FDreamCityArea> Land;
};

struct DREAMCITYELEMENTS_API FDreamCityLotsResult
{
	/** Sorted by identity. */
	TArray<FDreamCityLot> Lots;

	/** Each block's land no lot holds, in the blocks' order, each block's from the westmost, then the southmost corner. */
	TArray<FDreamCityOpenLand> OpenLand;

	/** Each block inside its street lines, in the blocks' order. */
	TArray<FDreamCityBlockLand> BlockLand;
	TArray<FDreamCityDiagnostic> Diagnostics;
	TArray<FDreamCityIdentityRecord> Identities;
};

/**
 * What cutting blocks into lots again can take from the times before. Each block's lots are kept under a fingerprint
 * of everything cutting it reads -- the block, its rules, the seed root, and every street it is cut back from: its
 * sub-edge, its parent edge and, with shaped streets, its street lines and the surfaces of it and its junctions -- so a
 * block as it was comes out as it did, to the bit, without being cut again. Positions in the network's arrays are not
 * part of it: a road added elsewhere does not cut a block again. Blocks are cut on many threads; the cache is read
 * there and written after.
 */
struct DREAMCITYELEMENTS_API FDreamCityLotCache
{
	/** Begins a build: EndBuild then forgets every block it did not use, and counts from here. */
	void BeginBuild();
	void EndBuild();

	/** Of the blocks the build since BeginBuild cut, how many it took from the cache, and how many it cut. */
	int32 Kept = 0;
	int32 Cut = 0;

	struct FEntry
	{
		FDreamCityLotsResult Result;
		uint32 Build = 0;
	};

	/** By fingerprint. */
	TMap<uint64, FEntry> Blocks;
	uint32 Build = 0;
};

namespace DreamCity
{
	/** The edge tag of a kind of open ground (DreamCity::LotEdgeTags). */
	DREAMCITYELEMENTS_API FName OpenTag(EDreamCityOpenKind Kind);

	/**
	 * Cuts every block into lots. The buildable part of a block is the block less every road surface in it (half
	 * the road's width plus its sidewalk). Its edges along a street are frontage; each frontage is walked in its
	 * parent edge's direction and cut into lots whose widths, wide lots and cut angles are drawn from each lot's
	 * own identity, so nothing else -- not the city seed, not the order blocks are visited in -- moves them.
	 * Frontages are claimed in order of their parent edges' identities, so a corner goes to the smaller one, as
	 * the corner lot's identity does. Lots reach MaxDepth at most; what stays unclaimed and is big enough becomes
	 * inner lots. Dead ends and loose roads inside a block do not re-cut it: they are carved out of the lots they
	 * cross, which keep their identities.
	 *
	 * Lot identities are H(Lot, face, frontage parent edge, k) with k counted along that parent edge in its
	 * direction, the frontage parent edge being the smallest of the streets the lot faces; inner lots are
	 * H(Lot, face, "inner", k) with k from their centroids quantised to a metre, and are position-anchored.
	 *
	 * Given the network's shaped streets, the road surfaces are those -- carriageways, sidewalks, junction faces and
	 * the sidewalks round their corners -- so lots end on the street lines and their corners follow the kerbs';
	 * without, each road's surface is its centreline grown by its half width and sidewalk.
	 */
	DREAMCITYELEMENTS_API FDreamCityLotsResult SubdivideBlocks(const FDreamCityNetwork& Network, TConstArrayView<FDreamCityBlock> Blocks,
		const FDreamCityLotRules& Rules, uint64 SeedRoot, bool bRecordRecipes = false, const FDreamCityStreets* Streets = nullptr);

	/** The same with rules of each block's own -- its district's -- in the blocks' order; a block the cache holds is
	 *  taken from it, and one it cuts goes into it. */
	DREAMCITYELEMENTS_API FDreamCityLotsResult SubdivideBlocks(const FDreamCityNetwork& Network, TConstArrayView<FDreamCityBlock> Blocks,
		TConstArrayView<FDreamCityLotRules> RulesPerBlock, uint64 SeedRoot, bool bRecordRecipes = false, const FDreamCityStreets* Streets = nullptr,
		FDreamCityLotCache* Cache = nullptr);

	/** Sets each shared wall's overlap in world height, stored above each lot's own base. Both bounds are zero
	 *  where either lot has no Height or the buildings do not overlap. Call after writing heights or bases. */
	DREAMCITYELEMENTS_API void ResolvePartyTops(TArray<FDreamCityLot>& Lots);

	/** Writes Clearance on every lot an elevated road (layer above 0) passes over: the height of the road's
	 *  centreline above the lot's base where it is lowest over the lot. */
	DREAMCITYELEMENTS_API void WriteClearances(const FDreamCityNetwork& Network, TArray<FDreamCityLot>& Lots);

	/** The same of what else is raised over them: the height of its middle above the lot's base where it is lowest over the lot. */
	DREAMCITYELEMENTS_API void WriteClearances(TConstArrayView<FDreamCityOverhead> Overhead, TArray<FDreamCityLot>& Lots);
}
