// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldPartition/WorldPartitionBuilder.h"
#include "DreamCityNavigationBuilder.generated.h"

class ADreamCityActor;
class ARecastNavMesh;

// A city's navigation built a chunk a cell, only where its cells changed (Navigation.md, Building it).
namespace DreamCityEditor::Navigation
{
	/** A cell of a city as a build of its navigation knows it, from its actor's descriptor: where the actor stands, and what of
	 *  the cell its navigation is built from (ADreamCityCellActor::NavigationFrom). */
	struct FCellRecord
	{
		FVector2D Location = FVector2D::ZeroVector;
		uint64 Fingerprint = 0;
	};

	/** What a navigation mesh shapes its tiles by -- its voxels, tiles and agent, how its regions and polygons are made, what
	 *  it filters, and how it is made again at run time -- as one number; not how fast it builds, nor its bounds, nor what it
	 *  works out from these, which an editor and a builder each set its own way. */
	uint64 SettingsFingerprint(const ARecastNavMesh& Mesh);

	/** The chunk of a grid of GridSize, cm, a point in plan stands in. */
	FIntPoint ChunkAt(const FVector2D& Point, double GridSize);

	/**
	 * Each chunk of a city's navigation that holds a cell -- the cell's actor stands in it -- and its fingerprint: each cell in
	 * it and in the eight chunks round it, where it stands and its own fingerprint. So a cell changed changes its own chunk's
	 * and its eight neighbours', whose tiles reach into its geometry, and no other's.
	 */
	TMap<FIntPoint, uint64> ChunkFingerprints(TConstArrayView<FCellRecord> Cells, double GridSize);

	/** The tag a chunk actor keeps its fingerprint in; and the fingerprint a chunk actor's tags keep, unset where none does. */
	FName ChunkTag(uint64 Fingerprint);
	TOptional<uint64> ChunkFingerprintOf(TConstArrayView<FName> Tags);

	/** The tag a chunk actor keeps the settings it was built by in (SettingsFingerprint); and those a chunk actor's tags keep. */
	FName SettingsTag(uint64 Settings);
	TOptional<uint64> SettingsOf(TConstArrayView<FName> Tags);

	/** What a chunk actor was built from: its chunk's fingerprint then, and the mesh's settings. */
	struct FChunkBuilt
	{
		uint64 Fingerprint = 0;
		uint64 Settings = 0;
	};

	/** The chunks of Wanted to build: those of no actor yet, of another fingerprint, or built by other Settings than these where
	 *  they are given; all of them with bAll. */
	TArray<FIntPoint> ChunksToBuild(const TMap<FIntPoint, uint64>& Wanted, const TMap<FIntPoint, FChunkBuilt>& Had, TOptional<uint64> Settings, bool bAll);

	/** How many of World's navigation chunks a build would build again or let go of for its cells -- older than the cells they
	 *  hold, missing, or holding no cell -- read from the cells as they are in memory where loaded, from their descriptors where
	 *  not, and from the chunk actors' descriptors; 0 where World is not set for a city's navigation. The mesh's settings are
	 *  not weighed: only a navigation system sets them as a build has them. */
	int32 StaleChunks(UWorld& World);

	/** From the editor (the city actor's Build Navigation): Actor's map set for its city's navigation (Furnish), saved, and
	 *  its navigation built by UDreamCityNavigationBuilder in a process of its own, the map loaded again after. */
	void BuildFromEditor(ADreamCityActor& Actor);
}

/**
 * Builds a city map's navigation a chunk a cell (Navigation.md, Building it): a chunk actor for each chunk that holds a cell
 * of a city, its tiles those in the chunk shrunk 1 cm, and its fingerprint in its tags (DreamCityEditor::Navigation::
 * ChunkFingerprints). Only a chunk whose fingerprint changed, or that has no actor yet, is built again -- a few chunks at a
 * time, only they and what stands round them loaded -- and a chunk actor that holds no city's cell any more is let go of.
 * Wants the map set by -NavMesh first (DreamCityEditor::Navigation::Furnish); what is not a city's cell -- a landscape, an
 * actor placed by hand -- changes no fingerprint: -All builds every chunk again.
 *
 *   UnrealEditor-Cmd <project> <map> -run=WorldPartitionBuilderCommandlet -Builder=DreamCityNavigationBuilder [-All]
 */
UCLASS()
class UDreamCityNavigationBuilder : public UWorldPartitionBuilder
{
	GENERATED_UCLASS_BODY()

protected:
	virtual bool RequiresCommandletRendering() const override { return false; }
	virtual ELoadingMode GetLoadingMode() const override { return ELoadingMode::Custom; }
	virtual bool RunInternal(UWorld* World, const FCellInfo& InCellInfo, FPackageSourceControlHelper& PackageHelper) override;
};
