// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityNavReach.h"
#include "Subsystems/WorldSubsystem.h"

#include "DreamCityReachSubsystem.generated.h"

class ANavigationData;
class ARecastNavMesh;
struct FNavAgentProperties;
struct FPathFindingQuery;
struct FPathFindingResult;

namespace DreamCity::Navigation
{
	/** Works out what of a Recast mesh joins what into Pieces, as UDreamCityReachSubsystem does a frame: at most Budget tiles
	 *  flooded, Sweep looked at (all, under 0). Whether it knows the whole mesh now. Any world's -- an editor's, a probe's. */
	DREAMCITYINTERACTION_API bool WorkOutReach(const ARecastNavMesh& Mesh, FDreamCityNavReach& Pieces, int32 Budget, int32 Sweep = -1);

	/** Of a Recast mesh Pieces was worked out over: false only where both polygons' pieces are known and differ. */
	DREAMCITYINTERACTION_API bool MayReach(const ARecastNavMesh& Mesh, const FDreamCityNavReach& Pieces, NavNodeRef From, NavNodeRef To);
}

/**
 * What of a world's navigation meshes joins what (Navigation.md, What reaches what): for each of its Recast meshes, which piece
 * each polygon is of (FDreamCityNavReach), worked out a few tiles a frame as the mesh changes. A search between two pieces no
 * way joins fails at once -- the engine's own, a game's character's as the crowd's, every node it might open unopened -- where
 * it must reach its end: one that may end partway, the engine's default for a character moving, that wants the nearest it can
 * come, is made as ever. Any map's mesh, as it is: nothing set on it, nothing saved.
 *
 * What it knows it never says no of wrongly: until it has worked out the mesh as it is -- the navigation building, a level
 * streamed in or out, an area made dirty, a tile found made again -- it says nothing, and a search is made as ever.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityReachSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDreamCityReachSubsystem* Get(const UObject* Context);

	/** How many tiles a mesh floods a frame at most; how many it looks at a frame for a change no one told of; and how many,
	 *  told of a change it does not know the place of, until it has looked at all -- saying nothing meanwhile, rather than
	 *  look at a city's every tile in one frame. */
	static constexpr int32 TilesPerFrame = 256;
	static constexpr int32 SweepPerFrame = 4096;
	static constexpr int32 CatchUpPerFrame = 65536;

	/** False only where both places lie on the world's default navigation mesh, on pieces of it known, and no way joins them. */
	bool MayReach(const FVector& From, const FVector& To) const;

	/** Of a mesh: false only where both polygons' pieces are known and differ. */
	bool MayReach(const ANavigationData& Mesh, NavNodeRef From, NavNodeRef To) const;

	/** A polygon's piece of a mesh, INDEX_NONE where not known. */
	int32 PieceOf(const ANavigationData& Mesh, NavNodeRef Poly) const;

	/** Whether it knows a mesh whole as it is now. */
	bool IsWhole(const ANavigationData& Mesh) const;

	/** How many searches it has failed at once. */
	int64 NumFailedAtOnce() const { return FailedAtOnce; }

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** The engine's search, failed at once where it must reach its end and the two ends are of pieces no way joins. */
	static FPathFindingResult FindPathReached(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query);
	static bool TestPathReached(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query, int32* NumVisitedNodes);

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FMesh
	{
		TWeakObjectPtr<ARecastNavMesh> Mesh;
		FDreamCityNavReach Reach;
	};

	const FMesh* Find(const ANavigationData& Mesh) const;
	/** Whether a query's two ends lie on pieces no way joins, where it must reach its end. */
	bool NoWay(const ANavigationData& Mesh, const FPathFindingQuery& Query) const;
	/** Every mesh told it changed. */
	void Changed();

	/** A mesh made: told it changed, however soon it was done. */
	UFUNCTION()
	void GenerationFinished(ANavigationData* Data);

	TArray<TUniquePtr<FMesh>> Meshes;
	mutable int64 FailedAtOnce = 0;
	TWeakObjectPtr<class UNavigationSystemV1> Heard;
	FDelegateHandle LevelAddedHandle, LevelRemovedHandle;
};
