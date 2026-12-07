// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAddresses.h"
#include "DreamCityBlocks.h"
#include "DreamCityConnections.h"
#include "DreamCityDecks.h"
#include "DreamCityDoors.h"
#include "DreamCityId.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLayoutCache.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityLot.h"
#include "DreamCityLots.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityPipeline.h"
#include "DreamCityRegions.h"
#include "DreamCitySkybridges.h"
#include "DreamCityRoadEdits.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
#include "DreamCityTraffic.h"
#include "DreamCityTransit.h"
#include "DreamCityYards.h"
#include "DreamCityLayout.generated.h"

class FDreamCityPCGRunner;

/** Everything the layout is made from, until `.dct` says it. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLayoutInput
{
	GENERATED_BODY()

	/** The city's name: H(City, name) roots every seed. */
	UPROPERTY()
	FString City;

	/** The city seed. It feeds the lots' building seeds and nothing in the layout's shape or identities. */
	UPROPERTY()
	int64 Seed = 0;

	UPROPERTY()
	TArray<FDreamCityRoad> Roads;

	UPROPERTY()
	FDreamCityLotRules Lots;

	/** Shape the junctions and roads, and cut lots to their street lines; otherwise lots keep each road's
	 *  centreline grown by its half width and sidewalk off. */
	UPROPERTY()
	bool bShapeStreets = true;

	/** Merge junctions too near each other to be shaped apart before shaping them. */
	UPROPERTY()
	bool bMergeJunctions = true;

	/** What each road class adds to the widths the roads carry. */
	FDreamCityStreetSettings Streets;

	/** Refinements run on the network once it is fused, before its junctions are merged and its blocks found. */
	FDreamCityPipeline Pipeline;

	/** What a hand moved (DreamCityRoadEdits.h): its junctions are moved once the network is fused, before the pipeline runs;
	 *  the roads a hand bent come bent, and held, in Roads. */
	FDreamCityRoadEdits Edits;

	/** Road ends closer than this fuse, and a road end this close to another road joins it, cm. */
	UPROPERTY()
	double FuseTolerance = 50.0;

	/** Raised floors for people on foot, walked round with the streets. */
	UPROPERTY()
	TArray<FDreamCityDeck> Decks;

	/** The platforms of the stations whose stairs the roads lay, walked along as decks are, drawn as their lines draw them
	 *  (DreamCityStationStairs.h). */
	UPROPERTY()
	TArray<FDreamCityDeck> Platforms;

	/** The lifts beside the stations' stairs, between the sidewalks and the ways the roads lay to them (DreamCityStationStairs.h). */
	UPROPERTY()
	TArray<FDreamCityLift> Lifts;

	/** Record readable recipes for the identity sidecar. */
	UPROPERTY()
	bool bRecordRecipes = false;

	/** Blocks cut before, taken again where they are the same; none cuts every block. */
	FDreamCityLotCache* LotCache = nullptr;

	/** The network and the streets laid out before, taken again where the roads and the settings are the same; none lays
	 *  them out every time. */
	FDreamCityLayoutCache* LayoutCache = nullptr;
};

/** What of a town wall stands inside the boundary, less the openings at its gates. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityWallPiece
{
	GENERATED_BODY()

	UPROPERTY()
	FName Wall;

	UPROPERTY()
	FDreamCityArea Area;

	/** The ground at its foot, cm. */
	UPROPERTY()
	double BaseZ = 0;

	/** How high the bake stands it, cm: the wall's height, or 0 where its grammar builds it and the bake lays only the
	 *  ground under it. */
	UPROPERTY()
	double Height = 0;
};

/** Open public ground inside a block, drawn as a surface of its own over the block's ground. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityOpenArea
{
	GENERATED_BODY()

	/** The block it lies in, whose ground it is drawn at the height of. */
	UPROPERTY()
	FDreamCityId Block;

	UPROPERTY()
	FDreamCityArea Area;
};

/** Where a road drawn by hand passes through a town wall. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityGate
{
	GENERATED_BODY()

	/** H(Lot, city, "gate", wall source, road's parent edge, k): see DreamCity::GateId. */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FName Wall;

	/** The road's parent edge, and which of its passages through this wall the gate is, counted along it. */
	UPROPERTY()
	FDreamCityId Road;

	UPROPERTY()
	int32 Ordinal = 0;

	/** Where the road crosses the wall's middle, cm, its height the road's. */
	UPROPERTY()
	FVector Position = FVector::ZeroVector;

	/** Out of the town, across the wall: away from what a closed wall encloses, to a driver's right along an open one. */
	UPROPERTY()
	FVector2D Outward = FVector2D(1, 0);

	/** The road's width and sidewalks: how wide the gateway is, cm. */
	UPROPERTY()
	double Opening = 0;

	/** Where a gatehouse stands: the wall's width deep, the opening and a tower of half again the wall's width either
	 *  side of it long, counter-clockwise from the start of its outer face. */
	UPROPERTY()
	TArray<FVector2D> Footprint;
};

/**
 * The height of the ground over a city, sampled on a square grid: what a city whose ground is an expression (Ground =
 * Height(...)) is set on, its land drawn over and its piers and cuttings measured from.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityGroundGrid
{
	GENERATED_BODY()

	/** The sample at the grid's smallest X and Y, and how far apart the samples are, cm. */
	UPROPERTY()
	FVector2D Origin = FVector2D::ZeroVector;

	UPROPERTY()
	double Cell = 0.0;

	/** How many samples there are along X and along Y; their heights row by row, X fastest, cm. */
	UPROPERTY()
	int32 Columns = 0;

	UPROPERTY()
	int32 Rows = 0;

	UPROPERTY()
	TArray<float> Heights;

	bool IsSet() const
	{
		return Columns >= 2 && Rows >= 2 && Cell > 0.0 && Heights.Num() == Columns * Rows;
	}

	/** The height at a point, between the four samples round it; beyond the grid, the nearest edge's. */
	double At(const FVector2D& Point) const
	{
		const double U = FMath::Clamp((Point.X - Origin.X) / Cell, 0.0, double(Columns - 1));
		const double V = FMath::Clamp((Point.Y - Origin.Y) / Cell, 0.0, double(Rows - 1));
		const int32 C = FMath::Min(FMath::FloorToInt32(U), Columns - 2);
		const int32 R = FMath::Min(FMath::FloorToInt32(V), Rows - 2);
		const double S = U - C;
		const double T = V - R;
		const double Low = FMath::Lerp<double>(Heights[R * Columns + C], Heights[R * Columns + C + 1], S);
		const double High = FMath::Lerp<double>(Heights[(R + 1) * Columns + C], Heights[(R + 1) * Columns + C + 1], S);
		return FMath::Lerp(Low, High, T);
	}
};

/** Roads in, identified blocks and lots out. Every array is sorted by identity. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLayout
{
	GENERATED_BODY()

	/** False when a stage could not run; Diagnostics say which. */
	UPROPERTY()
	bool bCompleted = false;

	UPROPERTY()
	FDreamCityId City;

	UPROPERTY()
	uint64 SeedRoot = 0;

	UPROPERTY()
	FDreamCityNetwork Network;

	UPROPERTY()
	TArray<FDreamCityBlock> Blocks;

	UPROPERTY()
	TArray<FDreamCityLot> Lots;

	/** Its regions, the region of each ground road's sub-edge, and the blockades between them (DreamCity::Regions; City.md,
	 *  Regions): what the bake keeps (UDreamCityData::Regions, RoadRegions, Blockades). */
	UPROPERTY()
	TArray<FDreamCityRegion> Regions;

	UPROPERTY()
	TMap<FDreamCityId, FName> RoadRegions;

	UPROPERTY()
	TArray<FDreamCityBlockade> Blockades;

	/** The round the ground of no region opens in, with the earliest of the regions beside it (DreamCity::Regions::Blockades):
	 *  what the bake keeps (UDreamCityData::NoneOpens). INDEX_NONE where no region with a round is beside it. */
	UPROPERTY()
	int32 NoneOpens = INDEX_NONE;

	/** Each block's land no lot holds, as its lots were cut (FDreamCityOpenLand): what its courtyards and spare land are laid on.
	 *  Not kept in the asset. */
	TArray<FDreamCityOpenLand> OpenLand;

	/** Each block inside its street lines, as its lots were cut from it (FDreamCityBlockLand), less the footprints of the
	 *  landmarks standing in it: what open public ground in it is dressed on. Not kept in the asset. */
	TArray<FDreamCityBlockLand> BlockLand;

	/** The ground round the buildings, once they have grown, where their districts dress it (DreamCityYards.h): each lot's yards
	 *  and ways out, and the courtyards and spare land of its blocks, sorted by identity. */
	UPROPERTY()
	TArray<FDreamCityYard> Yards;

	/** The junctions and road surfaces, when the input asked for them. */
	FDreamCityStreets Streets;

	/** The streets names belong to, sorted by identity (DreamCityNamedStreets.h; Layout.md, Named streets): made from the
	 *  network once everything else is laid out, read by nothing in the layout but the addresses; kept in the asset as its
	 *  Streets. */
	TArray<FDreamCityNamedStreet> NamedStreets;

	/** The lanes, the movements through the junctions and the walkways of the streets, when they were shaped. */
	UPROPERTY()
	FDreamCityTraffic Traffic;

	/** Rivers and lakes inside the boundary: their water, and the banks kept clear along it. */
	UPROPERTY()
	TArray<FDreamCityArea> Water;

	UPROPERTY()
	TArray<FDreamCityArea> Banks;

	/** The back alleys grids leave through their cells: paving between the rows of lots, which no lot takes. */
	UPROPERTY()
	TArray<FDreamCityArea> Alleys;

	/** Open public ground the lots round it face: paved, where a landmark's setback keeps ground clear and in blocks reserved as
	 *  plazas or squares, and green, in blocks reserved as parks. In the order of the blocks they lie in. */
	UPROPERTY()
	TArray<FDreamCityOpenArea> Plazas;

	UPROPERTY()
	TArray<FDreamCityOpenArea> Parks;

	/** Town walls inside the boundary, and the gates roads pass through them at, by identity. */
	UPROPERTY()
	TArray<FDreamCityWallPiece> Walls;

	/** The ground the city stands on, where its .dct gives it as an expression (Ground = Height(...)): its land is drawn over
	 *  it, and its piers and cuttings measured from it. Empty for flat ground, and for ground a level actor gives. */
	UPROPERTY()
	FDreamCityGroundGrid Ground;

	/** How far out round its boundary its ground is drawn, cm (FDreamCityDefinition::Outskirts); 0 for none. */
	UPROPERTY()
	double Outskirts = 0;

	/** The piers of its raised roads and rail lines carry panels of light (FDreamCityDefinition::bPierLights). */
	UPROPERTY()
	bool bPierLights = false;

	/** On ground of its own, how high each terrace of a park on a slope stands above the next, cm (DreamCity::Parks); 0 for
	 *  parks that follow the ground. */
	UPROPERTY()
	double ParkTerraces = 0;

	/** Raised floors for people on foot, as the input gave them. */
	UPROPERTY()
	TArray<FDreamCityDeck> Decks;

	/** The platforms walked along, as the input gave them. */
	UPROPERTY()
	TArray<FDreamCityDeck> Platforms;

	/** The lifts, as the input gave them. */
	UPROPERTY()
	TArray<FDreamCityLift> Lifts;

	/** The bridges between buildings across their streets, as their districts asked (DreamCitySkybridges.h). */
	UPROPERTY()
	TArray<FDreamCitySkybridge> Skybridges;

	/** The junctions the .dct runs as it says, over their roads' classes, by node (DreamCity::ResolveJunctionControls). */
	UPROPERTY()
	TMap<int32, EDreamCityControl> JunctionControls;

	UPROPERTY()
	TArray<FDreamCityGate> Gates;

	/** The rail lines and their stations: a network of their own, raised over the streets. */
	UPROPERTY()
	FDreamCityTransit Transit;

	/** The buildings' ways out and where they meet the streets, once the buildings have grown (DreamCityConnections.h): a
	 *  driveway the bake drops the kerb for and paves, a path it paves. */
	UPROPERTY()
	TArray<FDreamCityConnection> Connections;

	/** How many of them open onto each side of each road on the ground, by what they open into (DreamCityDoors.h): what the
	 *  street profiles read as road.doors and the rest. */
	UPROPERTY()
	TArray<FDreamCityStreetDoors> StreetDoors;

	/** The doors' addresses, and those of the lots with no door meeting a street, once the doors are met to their streets
	 *  (DreamCityAddresses.h): sorted by street -- an index into NamedStreets -- then number, then sub. */
	UPROPERTY()
	TArray<FDreamCityAddress> Addresses;

	/** What the fills laid, as it would be kept (DreamCityKeptStreets.h): each small road, and each block filled -- or that
	 *  took its kept roads -- with its patches. What keeping a city's small roads keeps. */
	UPROPERTY()
	TArray<FDreamCityKeptStreet> Filled;

	UPROPERTY()
	TArray<FDreamCityKeptArea> FilledAreas;

	UPROPERTY()
	TArray<FDreamCityDiagnostic> Diagnostics;

	/** Every identity the layout made, by kind then value: what the identity sidecar records. */
	UPROPERTY()
	TArray<FDreamCityIdentityRecord> Identities;

	int32 FindBlock(const FDreamCityId& Id) const;
	int32 FindLot(const FDreamCityId& Id) const;
	bool HasErrors() const;
};

namespace DreamCity
{
	/** H(City, name). */
	DREAMCITYELEMENTS_API FDreamCityId CityId(FStringView Name);

	/**
	 * The whole layout: the road network, its blocks, their lots, and the clearance elevated roads leave over
	 * the lots below. Deterministic to the bit for the same input. Runs on the game thread; Runner is created
	 * for the call when none is given.
	 */
	DREAMCITYELEMENTS_API FDreamCityLayout BuildLayout(const FDreamCityLayoutInput& Input, FDreamCityPCGRunner* Runner = nullptr);

	/** The same, each block cut with rules of its own: RulesFor is given the layout once its blocks are found and
	 *  answers one set of rules per block, in the blocks' order. Zoning chooses them. */
	DREAMCITYELEMENTS_API FDreamCityLayout BuildLayout(const FDreamCityLayoutInput& Input, TFunctionRef<TArray<FDreamCityLotRules>(const FDreamCityLayout& Layout)> RulesFor,
		FDreamCityPCGRunner* Runner = nullptr);
}
