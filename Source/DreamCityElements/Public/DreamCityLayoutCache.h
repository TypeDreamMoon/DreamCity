// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBlocks.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"

class FDreamCityPCGRunner;
struct FDreamCityLayoutInput;

/**
 * What laying a city out makes from its roads and the settings of its stages alone, before its blocks are cut into lots:
 * the road network once the pipeline has refined it and near junctions are merged, its blocks, its shaped streets, and
 * what the stages said and made on the way.
 */
struct DREAMCITYELEMENTS_API FDreamCityLayoutPrefix
{
	FDreamCityNetwork Network;
	TArray<FDreamCityBlock> Blocks;
	FDreamCityStreets Streets;

	/** In the order the stages said them. */
	TArray<FDreamCityDiagnostic> Diagnostics;

	/** In the order the stages made them, less the city's own, which a layout records first. */
	TArray<FDreamCityIdentityRecord> Identities;
};

/**
 * What laying a city out again can take from the layouts before. Fusing the roads into a network, refining it, merging
 * its junctions, finding its blocks and shaping its streets read nothing but the roads and the settings of those stages,
 * so a network or a layout begun from the bytes they were begun from before comes out as it did, to the bit, without
 * being made again. Nothing is kept under a hash alone: an entry holds the bytes it was made from and is taken only when
 * they are the same. A change to a road makes the whole city's network again -- fusing a level is the level's, not a
 * road's -- but for the levels it is not on (Levels), so this saves what a change that leaves the roads alone would make
 * again: a rule, a height, the paint, a grammar. An entry the build since BeginBuild did not use is forgotten by
 * EndBuild.
 */
struct DREAMCITYELEMENTS_API FDreamCityLayoutCache
{
	/** Begins a build: EndBuild then forgets every entry it did not use, and the counts start from here. */
	void BeginBuild();
	void EndBuild();

	/** Of the road networks the build since BeginBuild asked for, how many it took from the cache and how many it fused. */
	int32 NetworksKept = 0;
	int32 NetworksMade = 0;

	/** The same for the layouts it began. */
	int32 LayoutsKept = 0;
	int32 LayoutsMade = 0;

	/** A network not taken whole is fused level by level, and a level whose lines are as they were in a build before is
	 *  taken as it was (FDreamCityLevelCache): a road moved fuses only its own level again. */
	FDreamCityLevelCache Levels;

	/** How many entries the cache holds. */
	int32 Num() const;

	/** BuildRoadNetwork, taking a network fused from these roads and settings before from the cache. A network that did
	 *  not complete is not kept. */
	FDreamCityNetworkResult RoadNetwork(TConstArrayView<FDreamCityRoad> Roads, const FDreamCityNetworkSettings& Settings, FDreamCityPCGRunner* Runner);

	/** The bytes of everything a layout makes before its lots from: the roads, and the settings of the stages. */
	static TArray<uint8> LayoutKey(const FDreamCityLayoutInput& Input);

	/** What a layout begun from these bytes made, or null. */
	const FDreamCityLayoutPrefix* FindLayout(const TArray<uint8>& Key);

	/** Keeps what a layout begun from these bytes made. */
	void KeepLayout(TArray<uint8>&& Key, FDreamCityLayoutPrefix&& Prefix);

	/** How many properties FDreamCityRoad has that the keys write. A road that gains one fails the test that compares it
	 *  with the road's reflection: the key must write it too, or two roads that differ in it would be taken for one. */
	static constexpr int32 KeyedRoadProperties = 17;

private:
	template <typename T>
	struct TEntry
	{
		/** Everything the entry was made from. */
		TArray<uint8> Key;
		T Value;
		uint32 Build = 0;
	};

	/** By a hash of the bytes. */
	TMap<uint64, TEntry<FDreamCityNetworkResult>> Networks;
	TMap<uint64, TEntry<FDreamCityLayoutPrefix>> Layouts;
	uint32 Build = 0;
};
