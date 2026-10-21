// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLot.h"

struct FDreamCityIdentityRecord;
struct FDreamCityLayout;
struct FDreamCityNetwork;
struct FDreamCitySurfaceMesh;
struct FDreamCityTransit;

// Ways through buildings: a raised road or rail line of a class that says Through runs through the buildings of the blocks
// it crosses, instead of the lots keeping off the ground under it. The lots it lies over, out to its clearance, are cut into
// the pieces of their buildings (DreamCity::SubdivideBlocks): those beside it, built as the building is, and those under it,
// built up to the underside of its deck and again from its headroom over it to the building's top. The building keeps the
// lot's identity and every piece draws from its seed; what the way passes through is open, its walls the faces of the
// pieces beside it, its roof the underside of the piece over it.

// So too a street through a building over it: where a district asks, two buildings facing each other across a street are
// joined over it by a piece of the one with the lesser identity, from a floor of theirs high enough over the street to the
// lower one's top -- the street passing under the building.

/** How a district's lots are joined over their streets: `Spans = spans(Chance, Floors, FloorHeight, Width, Spacing)`. */
struct FDreamCitySpanRules
{
	/** The chance a pair of lots facing each other across a street is joined over it, each pair drawing its own; 0 for none. */
	double Chance = 0.0;

	/** The floor of theirs the piece over the street stands from, drawn from MinFloor to MaxFloor, counted up from the ground
	 *  floor, 0; each FloorHeight high, cm. */
	int32 MinFloor = 2;
	int32 MaxFloor = 4;
	double FloorHeight = 350.0;

	/** How wide it is along the street, cm. */
	double Width = 1200.0;

	/** How far apart along one street they stand at least, cm. */
	double Spacing = 8000.0;

	bool IsSet() const
	{
		return Chance > 0.0;
	}
};

/** A way through buildings: its middle at its own heights -- the top of its deck -- open or a loop; half its width, its
 *  deck, sidewalks and platforms; and how far its clearance keeps the buildings off it either side, cm. */
struct DREAMCITYELEMENTS_API FDreamCityThroughWay
{
	TArray<FVector> Line;
	bool bClosed = false;
	double HalfWidth = 0.0;
	double Margin = 0.0;
};

namespace DreamCity
{
	/** How far under the underside of a way's deck the piece of a building under it stops, cm. */
	inline constexpr double ThroughGap = 50.0;

	/** A piece of a building under or over a way lower than this is not built, cm. */
	inline constexpr double LeastPiece = 250.0;

	/** A piece of a landmark narrower than this all along -- the sliver left where its edge runs just over a street line --
	 *  is no piece, cm. */
	inline constexpr double LeastPieceWidth = 100.0;

	/** The ways through buildings: the raised roads of the classes Clearances names, each with its class's clearance, and the
	 *  raised rail lines that say so, each with RailMargin. */
	DREAMCITYELEMENTS_API TArray<FDreamCityThroughWay> ThroughWays(const FDreamCityNetwork& Network, const TMap<FName, double>& Clearances, const FDreamCityTransit& Transit);

	/**
	 * Builds the pieces of the buildings the ways pass through, once the lots are zoned and on their ground. Every piece
	 * (FDreamCityLot::Building) takes its building's grammar, use, height and setbacks, and no piece of a building, nor the
	 * building's own lot, covers less than its whole lot. A piece over the roads a landmark arches over (lot.over, from
	 * CutLandmark) stands from its floor to the building's top, and is left out where that is less than LeastPiece. A piece
	 * under a way (lot.through) stands up to ThroughGap under the
	 * underside of the way's deck where it is lowest over the piece, and is left out where that is less than LeastPiece; over
	 * it, from TunnelHeadroom over the way where it is highest to the building's top, if that is LeastPiece or more, stands
	 * another piece, H(Lot, piece, "over"): its floor's height over the piece under it is lot.over, it is for nothing, and it
	 * builds none of the walls it shares -- the pieces beside it build theirs whole, and its neighbours over the way are each
	 * the piece over the way beside it. New identities go to Identities, sorted.
	 */
	DREAMCITYELEMENTS_API void BuildThrough(TArray<FDreamCityLot>& Lots, TConstArrayView<FDreamCityThroughWay> Ways, TArray<FDreamCityIdentityRecord>& Identities, bool bRecord);

	/**
	 * Cuts a landmark's lot, as the blocks' lots are cut, where the ways pass through it, and -- for one that arches over the
	 * streets, Arch over them -- where the roads on the ground pass under it, their surfaces out to their street lines: into
	 * its pieces beside them, its pieces under the ways (lot.through), and its pieces over the roads, from Arch over the
	 * highest of them under it (lot.through, and lot.over Arch), drawn as BuildThrough draws the pieces over the ways. The
	 * landmark keeps its identity on its largest piece beside them -- under them, over them, where none is -- and the rest are
	 * pieces of it -- none narrower than LeastPieceWidth, each with no corner nearer another than a centimetre --,
	 * H(Lot, landmark, "piece", k), those beside first, then under, then over, each kind numbered from its
	 * middles to the metre. An edge of a piece along the landmark's own keeps what that edge faces -- a piece over the streets
	 * faces there the street it spans, the one nearest its middle; one between two pieces is a wall they share, the piece
	 * beside building it, except that a piece beside one over the streets faces there the street under it, a front as high
	 * as it is, the piece over it building nothing there; any other edge is a side. Only the pieces under the ways keep the
	 * landmark's clearance. The lot alone, unchanged, where nothing passes through or under it. New identities go to
	 * Identities, sorted.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityLot> CutLandmark(const FDreamCityLot& Landmark, double Arch, const FDreamCityNetwork& Network, TConstArrayView<FDreamCityThroughWay> Ways,
		uint64 SeedRoot, TArray<FDreamCityIdentityRecord>& Identities, bool bRecord);

	/**
	 * The pieces of buildings over the streets the layout's lots ask for, as RulesOf says each lot's district joins them
	 * (null for none): each pair of lots across a street from each other (DreamCity::LotsAcross), both joined by their
	 * districts, as wide as what joins them, draws from its own stream, H(Lot, "span", the two lots' identities), whether it
	 * is joined and from which floor -- the one with the lesser identity's rules -- raised while it would stand less than
	 * TunnelHeadroom over the street; it is left out where that passes MaxFloor, or less than two floors are left under the
	 * lower building's top, and along each street where it stands nearer than its Spacing to one kept before it. Each is a
	 * piece of the lesser lot's building: Width wide, straight across the street at the middle of the overlap, from one
	 * building's street line to the other's and on into each by its street setback and SkybridgeEmbed, from its floor to
	 * the lower top; its ends are walls it shares with the two buildings and builds none of, its sides face along the
	 * street; lot.through, and lot.over its floor's height over the lesser lot's base. New identities go to Identities, sorted.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityLot> PlaceSpans(const FDreamCityLayout& Layout, TFunctionRef<const FDreamCitySpanRules*(const FDreamCityLot&)> RulesOf,
		TArray<FDreamCityIdentityRecord>& Identities, bool bRecord);

	/** How far apart the lamps under the roof over a way through a building stand, along its longest edge and across, and how
	 *  long and wide each is, cm. */
	inline constexpr double ThroughLampSpacing = 800.0;
	inline constexpr double ThroughLampLength = 150.0;
	inline constexpr double ThroughLampWidth = 30.0;

	/** Draws the underside of every piece of a building over a way passing through it (lot.over), facing down, into Out: the
	 *  roof of what the way passes through; and into Lamps, a lamp under it every ThroughLampSpacing in rows along its
	 *  longest edge, those that lie wholly under it, a few centimetres down. */
	DREAMCITYELEMENTS_API void BakeThrough(TConstArrayView<FDreamCityLot> Lots, FDreamCitySurfaceMesh& Out, FDreamCitySurfaceMesh& Lamps);
}
