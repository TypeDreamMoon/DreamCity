// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldPartition/WorldPartitionHandle.h"

class UDreamCityData;
class UHLODLayer;
class UWorld;

struct FDreamCityBakeOptions
{
	/** The cells' side, cm: the default runtime grid's cell, so a cell actor streams with the cell it stands in. */
	double CellSize = 12800.0;

	/** The HLOD layer every cell actor is given; none leaves them to the HLOD setup of the grid they stream in, which a
	 *  project requiring explicit HLOD layer assignment per partition needs. */
	UHLODLayer* HLODLayer = nullptr;
};

/** What a bake did, and the actors it keeps loaded until the world is saved. */
struct FDreamCityBakeResult
{
	int32 Cells = 0;
	int32 Added = 0;
	int32 Removed = 0;
	TArray<FWorldPartitionReference> Loaded;
};

namespace DreamCityEditor
{
	/**
	 * Bakes Data into World as one ADreamCityCellActor per cell: each cell's surfaces into a static mesh asset of its
	 * own beside Data (<asset>_Cells/SM_Cell_<x>_<y>), its pieces into an instanced mesh per mesh, every piece's
	 * identity kept in order. The cell actors an earlier bake of the same asset made are updated in place, so their
	 * packages keep their names; those of cells now empty are deleted, with their meshes. In a partitioned world the
	 * city's cell actors are loaded first, and stay loaded while Result lives.
	 */
	void BakeCells(UWorld& World, UDreamCityData& Data, const FDreamCityBakeOptions& Options, FDreamCityBakeResult& Result);

}
