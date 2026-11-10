// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DreamCityId.h"

/**
 * What baking a city again can take from the bakes before, so that a city baked again and again -- while a spline is
 * dragged -- makes again only what a change reaches: the lots whose buildings, kits or overrides are not as they were,
 * the junctions whose faces moved, and the land of the blocks whose roads moved. Each is kept under a fingerprint of everything making it reads, so that what is
 * taken is what making it again would make, to the bit; and under the identity of the lot or node, so that a change
 * replaces what it changes and the rest stays where it is. Whatever a bake does not use is forgotten when it ends. Read
 * and written on the thread that bakes.
 */
struct DREAMCITYELEMENTS_API FDreamCityBakeCache
{
	/** Begins a bake: EndBake then forgets every lot, junction and block it did not use, and the counts start again. */
	void BeginBake();
	void EndBake();

	/** Of the lots and junctions the bake since BeginBake made, how many it took from the cache, and how many it made. */
	int32 LotsKept = 0;
	int32 LotsMade = 0;
	int32 JunctionsKept = 0;
	int32 JunctionsMade = 0;
	int32 LandsKept = 0;
	int32 LandsMade = 0;
	int32 PaintKept = 0;
	int32 PaintMade = 0;

	/** What one lot adds to a bake: its polygons and pieces gathered by a target of its own, as the bake's target gathers
	 *  them (FDreamCityBuildingTarget::Append). */
	struct FLot
	{
		uint64 Fingerprint = 0;
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Groups;

		/** Every mesh placing its pieces asked about, and whether it was there; and every mesh a polygon of the lot is drawn
		 *  in the first material of, and what that material was: the lot is taken only while they still are. */
		TArray<TPair<FString, bool>> Meshes;
		TArray<TPair<FString, FString>> FirstMaterials;

		/** Its pieces it made of the triangles of their meshes, bent or cut (UDreamCityData::MadePieces), and what each mesh
		 *  they were made of was as it read it: the lot is taken only while every one still is. */
		TArray<FDreamCityMadePiece> Made;
		TArray<TPair<FString, FString>> Sources;

		uint32 Bake = 0;
	};

	/** By the lot's identity. */
	TMap<FDreamCityId, FLot> Lots;

	/** What one junction adds to the carriageway and the sidewalks. */
	struct FJunction
	{
		uint64 Fingerprint = 0;
		FDreamCitySurfaceMesh Carriageway;
		FDreamCitySurfaceMesh Sidewalk;
		uint32 Bake = 0;
	};

	/** By the node's identity. */
	TMap<FDreamCityId, FJunction> Junctions;

	/** What one block's land adds to the ground, in a city on flat ground: on ground of its own the land is fitted to the
	 *  streets of the whole city, and is drawn again every bake. */
	struct FLand
	{
		uint64 Fingerprint = 0;
		FDreamCitySurfaceMesh Ground;
		uint32 Bake = 0;
	};

	/** By the block's identity. */
	TMap<FDreamCityId, FLand> Lands;

	/** What laying the paint made of the paint whose triangles' middles lie in one square of the world's grid
	 *  (DreamCity::RoadPaint::Lay): of each surface of paint, its triangles laid, the surface named by a key of its kind and
	 *  material. */
	struct FPaint
	{
		uint64 Fingerprint = 0;
		TArray<FDreamCitySurfaceMesh> Laid;
		uint32 Bake = 0;
	};

	/** By the square. */
	TMap<FIntPoint, FPaint> Paint;

	/** How many pieces each group of the city's pieces gathered in the bake before, by the key the target finds it under
	 *  (FDreamCityBuildingTarget::PiecesPerGroup). */
	TMap<FString, int32> PiecesPerGroup;

	uint32 Bake = 0;
};
