// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityBuildings.h"
#include "DreamCityCellActor.h"
#include "DreamCityLotCollision.h"
#include "Tasks/Task.h"
#include "DreamCityRuntimeComponent.generated.h"

class UDreamCityData;
class UDynamicMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
struct FStreamableHandle;

/** One cell a city grown at run time has in range: its streets and what stands along them, and its lots' buildings as
 *  they are placed. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityRuntimeCell
{
	GENERATED_BODY()

	UPROPERTY()
	FIntPoint Cell = FIntPoint::ZeroValue;

	/** Its lots' pieces, an instanced mesh per mesh, every piece's identity, lot and transform kept in order as a baked
	 *  cell keeps them. */
	UPROPERTY()
	TArray<FDreamCityCellPieces> Pieces;

	/** What the street profiles placed in it, drawn with its streets from the asset and kept as Pieces are; each
	 *  piece's lot is its road's sub-edge. */
	UPROPERTY()
	TArray<FDreamCityCellPieces> StreetPieces;

	/** Its pieces that are used, and where it draws each, as a baked cell keeps them (ADreamCityCellActor::Items): once it is
	 *  grown. */
	UPROPERTY()
	TArray<FDreamCityCellItem> Items;

	/** Its streets and ground once drawn, then a mesh for each update's worth of its lots' polygons; the decals of each --
	 *  the streets' paint -- a mesh of their own, drawn as decals are. */
	UPROPERTY()
	TArray<TObjectPtr<UDynamicMeshComponent>> Surfaces;

	/** Its lots, as indices into the city's, and how many of them are placed. */
	TArray<int32> Lots;
	int32 Placed = 0;

	bool bStreets = false;

	/** The triangles of its surfaces drawn so far, as the asset has them. */
	int32 Triangles = 0;

	/** It has been told drawn (DreamCity::Drawn), grown and its pieces all in its instanced meshes. */
	bool bTold = false;

	/** The bodies of its lots' merged pieces, as a baked cell's (ADreamCityCellActor::LotCollision): made once it is grown and
	 *  its pieces are all in its instanced meshes, before it is told drawn. */
	UPROPERTY()
	TArray<TObjectPtr<UDreamCityLotCollisionComponent>> LotCollision;
	bool bMerged = false;

	bool IsGrown() const
	{
		return Placed == Lots.Num();
	}
};

/** What one update spent where, seconds: dropping the cells out of range, queueing those coming in, drawing a cell's
 *  streets, making or dropping proxies, setting lots growing, and placing the grown ones. */
struct FDreamCityRuntimePhases
{
	double Drop = 0;
	double Queue = 0;
	double Streets = 0;
	double Proxies = 0;
	double Grow = 0;
	double Place = 0;
	double Add = 0;
	double Remove = 0;

	/** Of Place: gathering the lots' pieces and polygons, queueing the pieces for their instanced meshes (made for meshes
	 *  a cell had none of), and making the meshes of their polygons; how many instanced meshes the update made. Add is
	 *  adding queued pieces to the instanced meshes, Remove taking dropped cells' pieces out of theirs, and how many
	 *  each did. */
	double Gather = 0;
	double Pieces = 0;
	double Surfaces = 0;
	int32 NewComponents = 0;
	int32 Added = 0;
	int32 Removed = 0;
};

/** What growing has cost the game thread, update by update. */
struct FDreamCityRuntimeStats
{
	int32 Updates = 0;
	int32 LotsPlaced = 0;
	double TotalSeconds = 0;

	/** Updates that placed lots, added pieces to instanced meshes or took them out, drew a cell's streets and what stands
	 *  along them, or made a cell's proxy: the frames a cell streaming in or out is felt in. */
	int32 Busy = 0;

	/** Cells' proxies made. */
	int32 Proxies = 0;

	/** The dearest update: what it cost, how many lots it placed, whether it drew a cell's streets, and where the time
	 *  went. */
	double PeakSeconds = 0;
	int32 PeakLots = 0;
	bool bPeakStreets = false;
	FDreamCityRuntimePhases PeakPhases;

	/** The most lots one update placed, and the most pieces one added to instanced meshes or took out of them. */
	int32 MostLots = 0;
	int32 MostPieces = 0;
};

/**
 * A baked city grown at run time, cell by cell, from its asset alone: the second way a compiled city is consumed, beside
 * baking it into the level's cells.
 *
 * The ground is cut into square cells of CellSize, the bake's; a lot belongs to the cell its corners' centre lies in. A
 * cell within LoadingRange of a streaming source is wanted -- the world partition's sources, the players' views without
 * one, or points given by SetSources -- and dropped once it is further than LoadingRange and half a cell. A wanted cell
 * has its streets and ground, and what the street profiles placed along them, drawn from the asset, and its lots queued
 * by identity, each once. Queued lots grow on
 * worker threads with DreamCity::GrowBuilding, the baked buildings to the bit; each update places at most LotsPerFrame
 * of those finished, in the order they were queued, and draws at most one cell's streets, so a cell streaming in costs
 * the game thread a bounded amount per frame. A placed lot's pieces are added to their instanced meshes at most
 * PiecesPerFrame an update, in order -- each piece is a body in the physics scene as well, and adding them is what
 * placing lots costs -- so a heavy building appears over a few frames rather than stalling one. A dropped cell is hidden
 * at once, and its pieces taken out of their instanced meshes on the same budget, last first, before the meshes go. A lot let go of grows nothing. The meshes and materials the city names
 * are loaded ahead, asynchronously, and nothing is drawn or placed until they are in.
 */
UCLASS(ClassGroup = DreamCity, meta = (BlueprintSpawnableComponent))
class DREAMCITYELEMENTS_API UDreamCityRuntimeComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityRuntimeComponent();

	/** The city to grow; none takes the owning city actor's. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The cells' side, cm: the bake's by default, the default runtime grid's cell. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = 100))
	double CellSize = 12800.0;

	/** How near a streaming source a cell must come to be grown, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = 0))
	double LoadingRange = 25600.0;

	/** Out to this far from a streaming source, cm, a cell with lots that is not grown is drawn as a proxy -- each lot's
	 *  footprint raised to its height, one mesh a cell, of the boxes' muted material, without collision -- until the
	 *  cell is grown, or is further than this and half a cell. One cell's proxy is made per update, nearest first. 0
	 *  draws none. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = 0))
	double FarRange = 0.0;

	/** At most this many lots are placed per update; the rest wait their turn. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = 1))
	int32 LotsPerFrame = 4;

	/** And at most this many pieces added to the instanced meshes an update, or taken out of a dropped cell's, in the
	 *  order the lots were placed: a lot is placed once the pieces still waiting and its own fit in one update's, or
	 *  alone when none wait, its pieces then added over as many updates as they need -- so a heavy building is spread
	 *  over frames as many light ones are. Adding a piece makes its body in the physics scene too, and taking it out
	 *  destroys it: a thousand cost a few milliseconds. 0 adds and removes everything at once. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (ClampMin = 0))
	int32 PiecesPerFrame = 1000;

	/** Draw each cell's streets and ground, and what the street profiles placed along them, from the asset too, not
	 *  only its buildings. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bStreets = true;

	/** Grow around these points instead of the world's streaming sources; ClearSources goes back to them. */
	void SetSources(TArray<FVector> Points);
	void ClearSources();

	/** What a tick does: brings the cells in range up to date, starts queued lots growing and places those finished. */
	void Update();

	/** Nothing queued, growing or waiting to be drawn. */
	bool IsSettled() const;

	/** Blocks until what the city names is loaded; a game never needs to, a test does. */
	void WaitForAssets();

	const TMap<FIntPoint, FDreamCityRuntimeCell>& GetCells() const
	{
		return Cells;
	}

	const FDreamCityRuntimeStats& GetStats() const
	{
		return Stats;
	}

	/** The cells drawn as proxies, each its mesh; none for a cell whose lots have no height. */
	const TMap<FIntPoint, TObjectPtr<UDynamicMeshComponent>>& GetProxies() const
	{
		return Proxies;
	}

	void ResetStats()
	{
		Stats = FDreamCityRuntimeStats();
	}

	/** Lots queued, growing or waiting to be placed. */
	int32 NumQueued() const
	{
		return Queue.Num();
	}

	/** The cell a lot belongs to: the one its corners' centre lies in. */
	static FIntPoint CellOfLot(const FDreamCityLot& Lot, double CellSize);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnUnregister() override;

private:
	/** A lot waiting its turn, or growing. */
	struct FQueued
	{
		int32 Lot = INDEX_NONE;
		FIntPoint Cell = FIntPoint::ZeroValue;
		UE::Tasks::TTask<FDreamCityBuilding> Task;
	};

	/** The city's lots by cell and its streets split into cells, and its assets on their way in. */
	bool Prepare();
	void Release();
	TArray<FVector> Sources() const;
	void DropCell(const FIntPoint& Cell);
	/** False when the cell has no streets to draw. */
	bool DrawStreets(FDreamCityRuntimeCell& Cell);
	/** An instanced mesh for a group's mesh and materials, the box's material on a slot drawn as a box -- of pieces that move,
	 *  bMoves, drawn as they are (DreamCity::Drawn::ApplyMoving), colliding as Mode says (DreamCity::Collision::ApplyMode); null
	 *  when its mesh does not load. */
	UInstancedStaticMeshComponent* NewPieces(const FDreamCityInstanceGroup& Group, bool bMoves, EDreamCityCollision Mode);

	/** How a group of pieces it draws collides (DreamCity::Collision::FinalModeOf). */
	EDreamCityCollision ModeOf(const FDreamCityInstanceGroup& Group, bool bStreet, bool bMoves);

	/** What of each mesh its cells' merged collision reads, once. */
	DreamCity::Collision::FMeshShapesCache CollisionShapes;

	/** Each cell grown whose pieces are all in its instanced meshes told drawn (DreamCity::Drawn), once. */
	void TellDrawn();
	void Place(TArray<TPair<FIntPoint, FDreamCityBuilding>>& Finished, FDreamCityRuntimePhases& Phases);

	/** Adds up to Budget of the queued pieces to their instanced meshes, in order; how many it added. */
	int32 AddPending(int32 Budget);

	/** Pieces placed and not yet added to their instanced mesh, in the order they were placed. */
	struct FPendingPieces
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		TArray<FTransform> Transforms;
		TArray<FVector3f> Tints;
		TArray<FVector2f> Grimes;
		TArray<FVector3f> Lights;
		int32 Next = 0;
	};
	TArray<FPendingPieces> Pending;
	int32 PendingCount = 0;

	/** Instanced meshes of dropped cells, hidden, their pieces still to take out; and taking up to Budget of them out,
	 *  last first, each mesh destroyed once empty; how many it took out. */
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Doomed;
	int32 RemoveDoomed(int32 Budget);
	/** Drops the proxies of cells grown or out of FarRange and makes the nearest one missing; true when it made one. */
	bool UpdateProxies(const TArray<FVector>& Points);
	UDynamicMeshComponent* NewProxy(const FIntPoint& Cell);
	void DropProxies();
	UStaticMesh* MeshFor(const FString& Mesh);
	UMaterialInterface* MaterialFor(uint8 Kind, const FString& Material);

	UPROPERTY(Transient)
	TMap<FIntPoint, FDreamCityRuntimeCell> Cells;

	UPROPERTY(Transient)
	TMap<FIntPoint, TObjectPtr<UDynamicMeshComponent>> Proxies;

	/** The mutable asset, and the revision copied before any workers were started. */
	UPROPERTY(Transient)
	TObjectPtr<UDreamCityData> PreparedSource;

	int32 PreparedRevision = INDEX_NONE;

	/** The CellSize the prepared city is cut by: another is a city to prepare again. */
	double PreparedCellSize = 0.0;

	/** An immutable value snapshot, held until every task using it has finished. Editor and PIE share the source asset. */
	UPROPERTY(Transient)
	TObjectPtr<UDreamCityData> Prepared;

	/** What Prepared's lots grow with: the source's expansion at PreparedRevision, shared with whatever else grows
	 *  from that revision. Prepared keeps none of its own. */
	TSharedPtr<const struct FDreamCityExpansion> PreparedExpansion;

	/** Prepared's source's items by their pieces' identities, for each cell grown to keep where it draws its own; and those of
	 *  them that move, drawn apart. */
	TMap<FDreamCityId, int32> PreparedItems;
	TSet<FDreamCityId> PreparedMoving;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMesh>> Meshes;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UMaterialInterface>> Materials;

	/** The city's streets and ground split into cells, each a mesh ready to draw, made on a worker thread. */
	struct FStreets;

	TOptional<TArray<FVector>> GivenSources;
	TMap<FIntPoint, TArray<int32>> LotsByCell;
	TArray<FQueued> Queue;
	TSet<FDreamCityId> Queued;
	TArray<UE::Tasks::TTask<FDreamCityBuilding>> Abandoned;
	TSharedPtr<FStreets> Streets;
	TSharedPtr<FStreamableHandle> Loading;
	FDreamCityRuntimeStats Stats;
};
