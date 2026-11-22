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

	/** The HLOD layer every cell actor is given and goes into. None, the default, keeps the cells out of HLODs: a grid's
	 *  default layer would copy every piece's instance into its HLOD, and a city draws its own far view (Runtime.md,
	 *  Far cells). */
	UHLODLayer* HLODLayer = nullptr;

	/** Bake over hand edits in the cells, losing them; otherwise a city whose cells were edited by hand is not baked. */
	bool bDiscardHandEdits = false;
};

/** What a bake did, and the actors it keeps loaded until the world is saved. */
struct FDreamCityBakeResult
{
	int32 Cells = 0;
	int32 Added = 0;
	int32 Removed = 0;

	/** Cells already as the bake would make them, left be: nothing of them written again, nothing to save. */
	int32 Unchanged = 0;

	/** Lot actors made for lots let go of. */
	int32 LetGo = 0;

	/** Hand edits found in the cells; when there are any and they are not to be discarded, nothing was baked. */
	int32 HandEdits = 0;
	/** The bodies of the lots' merged pieces in all the city's cells (Runtime.md, A lot's collision). */
	int32 LotBodies = 0;
	/** Cells baked before their lots' pieces were merged, merged now (DCF1003, said once for the bake). */
	int32 FirstMerged = 0;
	/** The marks on the city's navigation mesh in all its cells (Navigation.md, What each part is), and the cells baked
	 *  before they marked it, marked now (DCF1004, said once for the bake). */
	int32 NavMarks = 0;
	int32 FirstNavigation = 0;
	/** The elements of the cells' navigation -- a kind of mark of a cell each -- of more marks than the budget, the most of
	 *  any and the first cell of one (DCF1006, said once for the bake). */
	int32 OverBudget = 0;
	int32 MostMarks = 0;
	FIntPoint FirstOverBudget = FIntPoint::ZeroValue;

	TArray<FWorldPartitionReference> Loaded;
};

namespace DreamCityEditor
{
	/** Stops listening for undo and redo, which a bake that retires a mesh starts: for the module's shutdown, so the
	 *  editor does not call into code that is gone. Retiring a mesh again listens again. */
	void ShutdownCellBake();

	/** Whether a bake is listening for undo and redo, to give a retired mesh back its flags. */
	bool IsListeningForUndo();

	/** A preview cannot coexist with this city's baked cells: the commandlet's -Preview and the Details panel's bPreview
	 *  are refused for it (DreamCityPreviewGuard.h). Checks unloaded partition cells too, without
	 *  changing the city, its cells or their hand edits; a cell that cannot be inspected prevents the transition. A
	 *  cell's descriptor names its city, so only cells saved before descriptors did are loaded to be read. */
	bool CanPreviewCity(UWorld& World, const FString& CityPath, FString& OutError);

	/**
	 * Bakes Data into World as one ADreamCityCellActor per cell: each cell's surfaces into a static mesh asset of its
	 * own under <asset>_Worlds/<map>_<hash of the map package and its GUID>/Cells/SM_Cell_<x>_<y>, its pieces into an
	 * instanced mesh per mesh -- the lots' and what the street profiles placed apart -- every piece's identity kept in
	 * order.
	 * The cell actors an earlier bake of the same asset made are updated in place, so their packages keep their names;
	 * those of cells now empty are removed
	 * in memory, their actor and mesh packages left dirty for the normal editor save path to delete on disk; undoing a
	 * bake that removed one makes its mesh an asset again. A lot let
	 * go of gets an ADreamCityLotActor of its own (Lots/SM_Lot_<id> under the same root) the first
	 * time, and is left alone after. In a partitioned world the city's cell and lot actors are loaded first, and stay
	 * loaded while Result lives; other cities' stay unloaded unless their descriptors predate naming their city.
	 * Legacy <asset>_Cells and <asset>_Lots meshes are never retired or overwritten while another map may still use them.
	 * Rebaking updates existing cells to the new paths; existing detached lot actors stay untouched.
	 * Saving a map under a new path also leaves its previous mesh namespace intact for maps that still reference it.
	 * Once no map uses one of those meshes -- no package refers to it, nothing has it loaded -- a bake removes it
	 * (DreamCityUnusedMeshes.h).
	 */
	void BakeCells(UWorld& World, UDreamCityData& Data, const FDreamCityBakeOptions& Options, FDreamCityBakeResult& Result);

}
