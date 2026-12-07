// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLot.generated.h"

/**
 * What a footprint edge is, for comp(Faces): a side face takes the category of the footprint edge it stands on.
 * Top and Bottom are faces of a mass, not footprint edges, so they are not here.
 */
UENUM()
enum class EDreamCityEdgeCategory : uint8
{
	/** Anything that is none of the others. */
	Side = 0,

	/** Faces a street. A corner lot has two or more. */
	Front,

	/** Neither front nor shared, with its outward normal within 45 degrees of facing away from the main front. */
	Back,

	/** Shared with a neighbouring lot built against it, where both build to the line. */
	Party,
};

/** One edge of a lot's footprint: Polygon[i] to Polygon[i + 1]. */
USTRUCT()
struct DREAMCITYCORE_API FDreamCityLotEdge
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityEdgeCategory Category = EDreamCityEdgeCategory::Side;

	/** Front: the parent road edge the lot faces across this edge. Side, Back or Party between two lots: the
	 *  neighbouring lot. Invalid where there is nothing across. */
	UPROPERTY()
	FDreamCityId Neighbor;

	/** Party edges only: the shared wall's identity, H(Party, smaller lot, larger lot, k). The wall's random
	 *  seed and instances hang off this, not off the owner, so they survive the owner changing. */
	UPROPERTY()
	FDreamCityId Party;

	/** Party edges only: the shared wall's seed, H(seed, city seed root, party). Its randomness draws from this,
	 *  never from the owner's seed, so the wall looks the same whichever lot builds it. */
	UPROPERTY()
	uint64 PartySeed = 0;

	/** Party edges only: whether this lot builds the shared wall. The owner is the lot with the smaller
	 *  identity; the other lot builds nothing between PartyBottom and PartyTop. */
	UPROPERTY()
	bool bOwnsParty = false;

	/** Party edges only: the shared wall starts at the higher building base (cm above this lot's base).
	 *  What stands below it is this building's own Side face. Zero keeps older flat lots compatible. */
	UPROPERTY()
	double PartyBottom = 0;

	/** Party edges only: the shared wall stops at the lower roof (cm above this lot's base).
	 *  What stands above it is this building's own Side face. No overlap has both bounds zero. */
	UPROPERTY()
	double PartyTop = 0;

	/** Free-form marks the grammar can test, such as "wall" for an edge that backs onto a town wall. */
	UPROPERTY()
	TArray<FName> Tags;
};

/**
 * A lot: what the layout hands to the grammar. One lot, one building (building.id == lot.id); the grammar
 * expands it as a pure function of this struct, the grammar and the kit, so lots expand in any order and on
 * any thread with the same result.
 */
USTRUCT()
struct DREAMCITYCORE_API FDreamCityLot
{
	GENERATED_BODY()

	/** H(Lot, face, frontage parent edge, ordinal), or H(Lot, face, "inner", k) for a lot with no frontage. */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityId Face;

	UPROPERTY()
	FDreamCityId District;

	/** The region its block is of (City.md, Regions): what keeps its doors locked to the player while the region is shut
	 *  (DreamCity::Regions). None for a lot of no region, a landmark's. */
	UPROPERTY()
	FName Region;

	/** The regions of the roads its front edges face, each once, as the stretch of road it faces is of: where one of them is
	 *  open while its own is shut, its ways out are stopped up (DreamCity::Interaction::ForEachBlockedOpening). None for a
	 *  landmark's lot, or one facing no road. */
	UPROPERTY()
	TArray<FName> FacesRegions;

	/** The parent road edge the ordinal counts along; invalid for an inner lot. */
	UPROPERTY()
	FDreamCityId FrontageEdge;

	UPROPERTY()
	int32 Ordinal = 0;

	UPROPERTY()
	bool bInner = false;

	/** The identity fell back on a quantised position to break a tie, and may change when geometry moves. */
	UPROPERTY()
	bool bPositionAnchored = false;

	/** The building's seed, H(seed, city seed root, lot id). Every scope seed derives from it. */
	UPROPERTY()
	uint64 Seed = 0;

	/** Where a way passes through a building, the building stands on several lots, each a piece of it: the lot it was cut
	 *  from, whose identity the building keeps and whose seed every piece draws from. Invalid for a lot that is a building
	 *  of its own, and for that lot itself. */
	UPROPERTY()
	FDreamCityId Building;

	/**
	 * The footprint, in centimetres, world X and Y, wound with a positive signed area (counter-clockwise with X
	 * to the right and Y up). Polygon[0] is where the front anchor edge starts -- the front edge whose road has
	 * the smallest identity -- so comp's per-category ordinals have a fixed origin. An inner lot starts at its
	 * edge with the smallest neighbour identity.
	 */
	UPROPERTY()
	TArray<FVector2D> Polygon;

	/** Edges[i] runs from Polygon[i] to Polygon[(i + 1) % Polygon.Num()]. */
	UPROPERTY()
	TArray<FDreamCityLotEdge> Edges;

	/** Height of the ground at the lot, cm. */
	UPROPERTY()
	double BaseZ = 0;

	/** The grammar the lot is expanded with, as chosen by zoning. */
	UPROPERTY()
	FName Grammar;

	/** The grammar a .dct's variant lays on it in some rounds in place of its own (variant <Name> { Grammar }; City.md,
	 *  Variants), and those rounds, a bit each (DreamCity::Rounds). None for none. */
	UPROPERTY()
	FName VariantGrammar;
	UPROPERTY()
	uint8 VariantRounds = 0;

	/** The grammar a .dct's variant lays over what stands on it in some rounds (variant <Name> { Overlay }), and those
	 *  rounds. None for none. */
	UPROPERTY()
	FName OverlayGrammar;
	UPROPERTY()
	uint8 OverlayRounds = 0;

	/** The yard grammar the ground round its building is dressed with (DreamCityYards.h), as chosen by zoning: a zone's over
	 *  it, else its district's; a landmark's own. None leaves that ground as it is. */
	UPROPERTY()
	FName Yard;

	/** The lot.* values a grammar reads: those in DreamCity::LotValues, and whatever zoning adds. Centimetres and
	 *  square centimetres for lengths and areas. */
	UPROPERTY()
	TMap<FName, double> Values;

	/** The city's fields as the lot has them, for its grammar's field.<Name>: each field its grammar reads that the city
	 *  declares, read once at the lot's centre (FDreamCityFields::SampleLot) before it grows. A field not here is one the
	 *  city does not have. */
	UPROPERTY()
	TMap<FName, double> Fields;

	/** What the lot is for -- Home, Shop, Office, a reservation's name, a landmark's own -- as zoning chose it from its
	 *  district's or zone's Use; none where nothing says. People and vehicles go to lots by it. */
	UPROPERTY()
	FName Use;

	/** What the place is in a story, such as home: its plot's Story, for game code and the cast to find it by. */
	UPROPERTY()
	FName Story;

	/** Its address, an index into its city's addresses (DreamCityAddresses.h): its main door's, else its first door's that has
	 *  one, else its own; INDEX_NONE where it has none, as in a city made before addresses. Written once its doors are met to
	 *  their streets, a value: no identity reads it. */
	UPROPERTY()
	int32 Address = INDEX_NONE;
};

/** The keys of FDreamCityLot::Values that more than one part of DreamCity writes or reads. */
namespace DreamCity::LotValues
{
	/** The footprint's area, cm2. Written by the layout. */
	inline const FName Area = TEXT("area");

	/** The length of street the lot faces, cm. Written by the layout. */
	inline const FName Frontage = TEXT("frontage");

	/** From the street to the back of the lot, cm. Written by the layout. */
	inline const FName Depth = TEXT("depth");

	/** 1 for a lot facing two streets or more. Written by the layout. */
	inline const FName Corner = TEXT("corner");

	/** 1 for a lot facing no street. */
	inline const FName Inner = TEXT("inner");

	/** 1 for an inner lot that reaches a street through a pole: a flag lot. Written by the layout. */
	inline const FName Flag = TEXT("flag");

	/** Room under an elevated road above the lot, cm. Written by the layout. */
	inline const FName Clearance = TEXT("clearance");

	/** How far the building stands back from the lot's street edges, cm. Written by zoning, from its district's Setback. */
	inline const FName StreetSetback = TEXT("street_setback");

	/** How far it stands back from the lot's sides that no neighbour builds against, cm. */
	inline const FName SideSetback = TEXT("side_setback");

	/** How far it stands back from the lot's back, cm. */
	inline const FName RearSetback = TEXT("rear_setback");

	/** The most of the lot the building covers, 0 to 1. Written by zoning, from its district's Coverage. */
	inline const FName Coverage = TEXT("coverage");

	/** The building's height, cm. Written by zoning; shared walls' tops are read from it. */
	inline const FName Height = TEXT("height");

	/** 1 for a block reserved whole for its grammar. Written by zoning. */
	inline const FName Reserved = TEXT("reserved");

	/** 1 for a landmark's lot: a footprint placed by hand. Written by zoning. */
	inline const FName Landmark = TEXT("landmark");

	/** 1 for a lot claimed for a building made by hand (FDreamCityLotOverride::bClaimed): it keeps its place and grows
	 *  nothing. Written by the project build, from the overrides. */
	inline const FName Claimed = TEXT("claimed");

	/** 1 for a lot a .dct reserves for a level made by hand (reserve; City.md, Reserves): it keeps its place and grows nothing,
	 *  its height the reserve's. Written by the project build. */
	inline const FName Staged = TEXT("staged");

	/** 1 for a lot whose height a sightline held down below it (sightline; City.md, Sightlines). Written by the project
	 *  build. */
	inline const FName Capped = TEXT("capped");

	/** 1 for a field: a lot of farmland a fields() fill made. Written by zoning. */
	inline const FName Field = TEXT("field");

	/** How wide the hedge round a field is, cm, for its grammar to plant. Written by zoning. */
	inline const FName Hedge = TEXT("hedge");

	/** 1 for a stretch of a town wall built by its grammar. Written by zoning. */
	inline const FName Wall = TEXT("wall");

	/** 1 for a gatehouse's lot on a town wall. Written by zoning. */
	inline const FName Gate = TEXT("gate");

	/** How wide a gatehouse's gateway is, cm: the road's width and sidewalks. Written by zoning. */
	inline const FName Opening = TEXT("opening");

	/** 1 for a tower's lot on a town wall. Written by zoning. */
	inline const FName Tower = TEXT("tower");

	/** How many bridges reach the building across its streets (DreamCitySkybridges.h), and the lowest one's floor over the
	 *  lot's base, cm, for its grammar to open a door there. Written by zoning. */
	inline const FName Bridges = TEXT("bridges");
	inline const FName BridgeFloor = TEXT("bridge_floor");

	/** How high a raised way for people on foot runs along the lot's front over its base, cm -- a walkway over the street's
	 *  sidewalk (DreamCityWalkways.h) -- for its grammar to face it with a shop or a door. Written by zoning. */
	inline const FName Walkway = TEXT("walkway");

	/** 1 for a piece of a building under or over a way passing through it (DreamCityThrough.h), and for a megastructure's
	 *  podium under the deck that is its roof (DreamCityMegastructures.h): its base and height are where the way or the deck
	 *  leaves room, and a piece with nothing over it but the way or the deck has nothing on its roof. Written by the layout. */
	inline const FName Through = TEXT("through");

	/** For the piece of a building over a way passing through it, how high its floor stands over the base of the piece under
	 *  the way, cm, for its grammar to know it starts in the air. Written by zoning. */
	inline const FName Over = TEXT("over");

	/** A shop's lot (DreamCityBrands.h): 1 where it has shops on its ground floor -- it is for Shop, or its district says what
	 *  its shops sell -- its brand, 1 for its city's brands table's first and 0 for none, and how high over its ground its
	 *  side of the street's signs stand, cm, the same along the side. 0 on any other lot. Written before its building grows. */
	inline const FName Shops = TEXT("shops");
	inline const FName Brand = TEXT("brand");
	inline const FName SignBand = TEXT("sign_band");

	/** How far the city lets the lot's building carry advertisements: its field Advertising as the lot has it (City.md,
	 *  Adverts) -- 1 Strict, 2 General, 3 Showcase -- for a grammar to read whether or not the city declares the field. 0 on
	 *  any other lot. Written by zoning. */
	inline const FName Advertising = TEXT("advertising");
}

/** The tags of FDreamCityLotEdge::Tags that more than one part of DreamCity writes or reads. */
namespace DreamCity::LotEdgeTags
{
	/** An edge that faces open public ground: a plaza, a park, a landmark's setback ground or a waterfront. Written by the
	 *  layout, together with the tag of the kind of ground. */
	inline const FName Open = TEXT("open");

	/** Paved open ground: a landmark's setback ground, a reserved plaza or square. */
	inline const FName Plaza = TEXT("plaza");

	/** Green open ground: a reserved park. */
	inline const FName Park = TEXT("park");

	/** A river's or a lake's bank. */
	inline const FName Water = TEXT("water");

	/** An edge along a gap between lots (EDreamCityOpenLandWhy::Gap): no one walks there and nothing faces it, so its
	 *  building builds a wall of its own along it, with no door or window. Written by the layout. */
	inline const FName Gap = TEXT("gap");
}
