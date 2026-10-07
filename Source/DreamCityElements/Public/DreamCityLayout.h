// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBlocks.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityLot.h"
#include "DreamCityLots.h"
#include "DreamCityPipeline.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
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

	/** Road ends closer than this fuse, and a road end this close to another road joins it, cm. */
	UPROPERTY()
	double FuseTolerance = 50.0;

	/** Record readable recipes for the identity sidecar. */
	UPROPERTY()
	bool bRecordRecipes = false;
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

	/** The junctions and road surfaces, when the input asked for them. */
	FDreamCityStreets Streets;

	/** Rivers and lakes inside the boundary: their water, and the banks kept clear along it. */
	UPROPERTY()
	TArray<FDreamCityArea> Water;

	UPROPERTY()
	TArray<FDreamCityArea> Banks;

	/** The back alleys grids leave through their cells: paving between the rows of lots, which no lot takes. */
	UPROPERTY()
	TArray<FDreamCityArea> Alleys;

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
