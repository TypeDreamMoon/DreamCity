// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityLot.h"
#include "DreamCityYards.generated.h"

struct FDreamCityLayout;
struct FDreamCityDressedStreet;
struct FDreamCityExpandOptions;
struct FDreamCityGrammarIR;
struct FDreamCityKit;

// The ground round a city's buildings, once they have grown (City.md, Yards). A lot whose district dresses its yards is its
// building's ground, its ways out and its yards, meeting edge to edge with nothing over: a yard before the building, a gap
// beside it, a yard behind it, a corner where two streets meet, a court the building closes round. The land of a block no lot
// holds is a courtyard, shut in by the lots, spare land, along a street, or a gap between lots too small or too narrow for
// either (EDreamCityOpenLandWhy::Gap). Each is a piece of ground of its own, with an
// identity, that the district's yard grammar dresses as a lot is built on. Lengths in centimetres, world X and Y.

/** What a piece of ground round the buildings is, and so the symbol a yard grammar starts it as (DreamCity::YardStarts). */
UENUM()
enum class EDreamCityYardKind : uint8
{
	/** Between a building and the street it faces: FrontYard. */
	Front,
	/** Between a building and the line of the lot beside it: SideYard. */
	Side,
	/** Behind a building, towards the lot behind: BackYard. */
	Back,
	/** At the corner of a lot two streets meet at, before the building on both: CornerYard. */
	Corner,
	/** Shut in: a block's land the lots round it close in, or a court a building closes round: Courtyard. */
	Courtyard,
	/** Land no building stands on that faces a street: a block's scrap, or a lot nothing is built on: Spare. */
	Spare,
	/** The ground a door's way out takes, from the door to the street it meets or a landing before it: Door. */
	Door,
	/** The same of a garage's: Drive. */
	Drive,
	/** A gap between lots (EDreamCityOpenLandWhy::Gap), the buildings either side building their blind walls along it: GapYard.
	 *  A grammar with no GapYard leaves it as it is. */
	Gap,
};

/**
 * A piece of ground round the buildings: a yard of a lot, a way out of its building, or a piece of a block's land no lot holds.
 * Its edges say what lies across each, as a lot's do (DreamCity::YardEdgeTags): a street (Front), its building (Back), and
 * anything else -- a lot's line, another yard, a way, open land -- Side, with tags.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityYard
{
	GENERATED_BODY()

	/** A lot's yard H(Lot, lot, "yard", cell, k); a lot built on nowhere H(Lot, lot, "yard", "whole"); a way out H(Lot, its
	 *  point, "way"); a block's land H(Lot, block, "open land", k). */
	UPROPERTY()
	FDreamCityId Id;

	/** The lot it is of; none for a block's land. */
	UPROPERTY()
	FDreamCityId Lot;

	UPROPERTY()
	FDreamCityId Block;

	/** The yard grammar it is dressed with, as zoning chose it: its lot's (FDreamCityLot::Yard), a block's land its block's. */
	UPROPERTY()
	FName Grammar;

	UPROPERTY()
	EDreamCityYardKind Kind = EDreamCityYardKind::Front;

	/** Counter-clockwise, without holes, from the start of its outer edge: the longest run along a street or open public
	 *  ground, else along its lot's line, else -- a courtyard -- its longest edge; a way's, along its building. */
	UPROPERTY()
	TArray<FVector2D> Polygon;

	/** Edges[i] runs from Polygon[i] to Polygon[i + 1]: its category, what is across, and tags. */
	UPROPERTY()
	TArray<FDreamCityLotEdge> Edges;

	/** The height of its ground, cm: its lot's base, or a block's land's. */
	UPROPERTY()
	double BaseZ = 0;

	/** SeedFor(seed root, Id): every draw its dressing makes comes from it. */
	UPROPERTY()
	uint64 Seed = 0;

	/** A way's: the point its building's grammar marked, and whether it meets a street. */
	UPROPERTY()
	FDreamCityId Way;

	UPROPERTY()
	bool bConnected = false;

	/** Its area, how far it reaches in from its outer edge and how long it runs along it, cm and cm2: yard.area, yard.depth,
	 *  yard.length. */
	UPROPERTY()
	double Area = 0;

	UPROPERTY()
	double Depth = 0;

	UPROPERTY()
	double Length = 0;

	/** How many ways out open onto it: yard.doors. */
	UPROPERTY()
	int32 Doors = 0;
};

/** The tags of a yard's edges, beside a lot's (DreamCity::LotEdgeTags, "boundary", "wall"). */
namespace DreamCity::YardEdgeTags
{
	/** Across is a building: its own (Back), or a neighbour's on the lot's line. */
	inline const FName Building = TEXT("building");

	/** Across is another lot, its line between them. */
	inline const FName Lot = TEXT("lot");

	/** Across is a yard of the lot across. */
	inline const FName Yard = TEXT("yard");

	/** Across is another yard of the same lot: where its yards meet. */
	inline const FName Seam = TEXT("seam");

	/** Across is a door's way out, or a garage's. */
	inline const FName Path = TEXT("path");
	inline const FName Drive = TEXT("drive");

	/** Across is a block's land no lot holds: shut in, along a street, or a gap between lots. */
	inline const FName Courtyard = TEXT("courtyard");
	inline const FName Spare = TEXT("spare");
	inline const FName Gap = TEXT("gap");

	/** On a line shared with another lot or a block's land: this side builds what stands on it -- a fence, a hedge -- the other
	 *  side nothing. */
	inline const FName Own = TEXT("own");
}

/** What the yards are laid from, of one lot of the layout. */
struct FDreamCityYardLot
{
	/** The yard grammar its ground is dressed with: its lot's, as zoning chose it, when that is a yard grammar the city
	 *  holds. None, its ground is not laid out. */
	FName Yard;

	/** Its grammar built nothing on it at all: all of it is spare. */
	bool bEmpty = false;

	/** Its building's ground (FDreamCityGrammarOutput::Footprints), whether or not its yards are laid: what a neighbour's yard
	 *  sees across their line. */
	TArray<TArray<FVector2D>> Footprints;
};

namespace DreamCity::Yards
{
	/** A yard narrower than this, cm -- the largest circle in it -- is no yard: it is left to the lot's ground. */
	inline constexpr double LeastWidth = 10.0;

	/** How far a landing goes out before a way out that meets no street, cm: a door's, a garage's. */
	inline constexpr double DoorLanding = 150.0;
	inline constexpr double DriveLanding = 500.0;

	/** The symbol a yard grammar starts a piece of ground of this kind as. */
	DREAMCITYELEMENTS_API FName StartOf(EDreamCityYardKind Kind);

	/** Whether a lot's ground is laid out as yards at all: not a block reserved whole, a field, a town wall's stretch, gate or
	 *  tower, a lot claimed for a building made by hand, nor a piece of a building a way passes through or over a street. */
	DREAMCITYELEMENTS_API bool HasYards(const FDreamCityLot& Lot);

	/**
	 * The ground round the buildings, once they have grown and their ways out are met to the streets (Layout.Connections):
	 * of each lot Lots gives a yard grammar and HasYards allows, its building's ground, its ways out and its yards; of each block
	 * Blocks gives one, its land no lot holds (Layout.OpenLand), less any lot and the ways that open onto it -- each yard to be
	 * dressed with the grammar given (FDreamCityYard::Grammar). Each lot's on its own, the lots in parallel, every boolean on
	 * the layout's one grid: the same layout and buildings give the same yards to the bit, sorted by identity. Lots is in the layout's order. Each identity made is recorded in OutIdentities when given.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityYard> Lay(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityYardLot> Lots, const TMap<FDreamCityId, FName>& Blocks,
		TArray<FDreamCityIdentityRecord>* OutIdentities = nullptr);

	/** The values a yard grammar reads of a yard as yard.<name> (DreamCity::YardValues). */
	DREAMCITYELEMENTS_API TMap<FName, double> ValuesOf(const FDreamCityYard& Yard);

	/**
	 * Each of the layout's yards, ways out and pieces of open land dressed as ground of its own (DreamCity::DressGround) with the
	 * yard grammar it was laid for (FDreamCityYard::Grammar), starting as the symbol of its kind; one whose grammar GrammarOf does
	 * not hold as a yard grammar, or that has no symbol of its kind, is not dressed. It is a lot of its own: the yard's identity,
	 * seed, polygon, edges and base, and its lot's values, district and use -- a block's land, its area alone -- read as lot.*,
	 * with its yard.*. What it places stands on the ground of its lot's yards, never on a building, a way or another lot -- a
	 * block's land on itself -- or is left out; a block's land follows the ground where the city stands on ground of its own.
	 * Each piece of dressing is the yard's lot's (FDreamCityDressedStreet::Lot), a block's land its own; in the yards' order.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> Dress(const FDreamCityLayout& Layout, TFunctionRef<const FDreamCityGrammarIR*(FName Grammar)> GrammarOf,
		TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options);
}
