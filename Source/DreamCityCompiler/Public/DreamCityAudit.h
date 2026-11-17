// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class UDreamCityData;

// What a baked city holds, counted, and what of it no one can see (Project.md, Auditing a city): read from its asset as the bake
// left it -- every piece of the lots, the dressing and the lots let go of, every triangle of its surfaces -- so the counts are the
// bake's own.

/** Where a piece comes from. */
enum class EDreamCityAuditSource : uint8
{
	/** A lot's building. */
	Building,
	/** What the street, corner, gore, bridge and stop profiles laid along the roads. */
	Street,
	/** What dressed ground of its own laid: a plaza's, a park's, a yard's. */
	Ground,
	/** A lot let go of, as it was last grown. */
	Detached,
};

/** Why a piece cannot be seen. */
enum class EDreamCityAuditHiding : uint8
{
	/** Wholly inside a building: no part of it reaches what the outside does. */
	InBuilding,
	/** Wholly under the ground it stands on. */
	UnderGround,
};

/** How many pieces and how many triangles. */
struct FDreamCityAuditCount
{
	int64 Pieces = 0;
	int64 Triangles = 0;

	void Add(const int64 InTriangles)
	{
		++Pieces;
		Triangles += InTriangles;
	}
};

/** One piece no one can see. */
struct FDreamCityAuditHidden
{
	EDreamCityAuditHiding Why = EDreamCityAuditHiding::InBuilding;
	EDreamCityAuditSource Source = EDreamCityAuditSource::Building;
	FDreamCityId Instance;
	FDreamCityId Lot;
	FString Mesh;
	FVector Location = FVector::ZeroVector;
};

struct FDreamCityAuditOptions
{
	/** The square cells pieces are counted in, cm: a city grown at run time's far cells are 128 m. */
	double CellSize = 12800.0;

	/** How finely what stands in a lot is looked into to find what no part of reaches the outside, cm. */
	double Voxel = 25.0;

	/** Whether to look for hidden pieces at all; counting alone is quick. */
	bool bHidden = true;
};

/** What a city holds, and what of it is hidden. */
struct DREAMCITYCOMPILER_API FDreamCityAudit
{
	FString City;
	double CellSize = 0.0;

	/** Every piece of every source, and the triangles of every piece's mesh -- a piece with none the engine's cube, 12. */
	FDreamCityAuditCount Pieces;

	/** The triangles of the city's surfaces -- its streets, ground, buildings' polygons, the pieces the bake made of triangles. */
	int64 SurfaceTriangles = 0;

	/** By mesh ("" for the engine's cube); by kit slot ("Tower.Window"), from the kits the city keeps for its lots -- a piece
	 *  of the dressing, whose kit it does not keep, by its mesh's name, "SM_Lamp", and the engine's cube as "box"; by source,
	 *  by surface kind and by cell. */
	TMap<FString, FDreamCityAuditCount> ByMesh;
	TMap<FString, FDreamCityAuditCount> BySlot;
	TMap<EDreamCityAuditSource, FDreamCityAuditCount> BySource;
	TMap<FString, int64> SurfacesByKind;
	TMap<FIntPoint, FDreamCityAuditCount> ByCell;

	/** What no one can see, in the asset's order: the lots' pieces lot by lot, then the dressing's. */
	TArray<FDreamCityAuditHidden> Hidden;

	/** Each piece looked into for hiding, and how long it all took. */
	int64 Looked = 0;
	double Seconds = 0.0;

	/** The report as JSON. */
	FString ToJson() const;

	/** The report for a person: totals, the heaviest meshes, slots and cells, and what is hidden, Top of each. */
	FString Summary(int32 Top = 15) const;
};

namespace DreamCity::Project
{
	/**
	 * Counts what the city's asset holds and looks for what no one can see in it (FDreamCityAudit). Reads meshes' sources, so
	 * it runs where they are, in the editor and its commandlets. What is hidden:
	 *
	 * - In a building: for each lot, what stands about it -- every piece of every source and the surfaces there -- is laid into
	 *   voxels Voxel cm across, and the outside flooded in from round them; a piece of the lot, or one standing on its ground,
	 *   none of whose voxels touches the outside is hidden. A building's glass is as closed as its walls.
	 * - Under the ground: a lot's piece whose top lies under the lot's base, a piece of the dressing whose top lies under the
	 *   surface nearest it at its foot -- by 2 cm or more.
	 */
	DREAMCITYCOMPILER_API FDreamCityAudit AuditCity(const UDreamCityData& Data, const FDreamCityAuditOptions& Options = FDreamCityAuditOptions());

	/** The source's name, as the report writes it. */
	DREAMCITYCOMPILER_API const TCHAR* AuditSourceName(EDreamCityAuditSource Source);
}
