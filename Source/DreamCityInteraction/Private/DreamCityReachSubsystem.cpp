// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityReachSubsystem.h"

#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
#include "DreamCityNavigation.h"
#include "Engine/World.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavMesh/RecastQueryFilter.h"
#include "NavigationSystem.h"

namespace DreamCityReachSubsystemPrivate
{
	/** No area of a mesh's: the mesh knows of no blockade area. */
	constexpr uint8 NoArea = 0xFF;

	/** The area a Recast mesh marks a blockade shut with (UDreamCityNavAreaBlockade); NoArea where it has none. */
	uint8 BlockadeAreaOf(const ARecastNavMesh& Mesh)
	{
		const int32 Area = Mesh.GetAreaID(UDreamCityNavAreaBlockade::StaticClass());
		return Area >= 0 && Area < NoArea ? static_cast<uint8>(Area) : NoArea;
	}

	/** A Detour mesh as FDreamCityNavReach reads it: a polygon of Shut, a blockade shut, joined to none. */
	class FDetourSource final : public IDreamCityNavReachSource
	{
	public:
		explicit FDetourSource(const dtNavMesh& InMesh, const uint8 InShut = NoArea) : Mesh(InMesh), Shut(InShut) {}

		FDetourSource(const ARecastNavMesh& Of, const dtNavMesh& InMesh) : FDetourSource(InMesh, BlockadeAreaOf(Of)) {}

		virtual int32 MaxTiles() const override
		{
			return Mesh.getMaxTiles();
		}

		virtual bool TileAt(const int32 Tile, uint32& OutSalt, int32& OutPolys) const override
		{
			const dtMeshTile* At = Tile >= 0 && Tile < Mesh.getMaxTiles() ? Mesh.getTile(Tile) : nullptr;
			if (!At || !At->header)
			{
				return false;
			}
			OutSalt = At->salt;
			OutPolys = At->header->polyCount;
			return true;
		}

		virtual void LinksOf(const int32 Tile, const int32 Poly, TArray<FDreamCityNavReachLink>& Out) const override
		{
			const dtMeshTile* At = Mesh.getTile(Tile);
			if (!At || !At->header || Poly < 0 || Poly >= At->header->polyCount || IsShut(At->polys[Poly]))
			{
				return;
			}
			// Through the mesh's own accessor: a tile's links past its first maxLinkCount are kept apart, made as links are
			// added to it after it was built (a lift's, a neighbour's).
			for (unsigned int Link = At->polys[Poly].firstLink; Link != DT_NULL_LINK; Link = Mesh.getLink(At, Link).next)
			{
				const dtPolyRef Ref = Mesh.getLink(At, Link).ref;
				if (Ref == 0)
				{
					continue;
				}
				if (Shut != NoArea)
				{
					const dtMeshTile* OtherAt = nullptr;
					const dtPoly* Other = nullptr;
					Mesh.getTileAndPolyByRefUnsafe(Ref, &OtherAt, &Other);
					if (Other && IsShut(*Other))
					{
						continue;
					}
				}
				unsigned int Salt = 0;
				unsigned int OtherTile = 0;
				unsigned int OtherPoly = 0;
				Mesh.decodePolyId(Ref, Salt, OtherTile, OtherPoly);
				Out.Add({ static_cast<int32>(OtherTile), static_cast<uint32>(Salt), static_cast<int32>(OtherPoly) });
			}
		}

		virtual bool Decode(const NavNodeRef Ref, int32& OutTile, int32& OutPoly, uint32& OutSalt) const override
		{
			if (Ref == INVALID_NAVNODEREF)
			{
				return false;
			}
			unsigned int Salt = 0;
			unsigned int Tile = 0;
			unsigned int Poly = 0;
			Mesh.decodePolyId(static_cast<dtPolyRef>(Ref), Salt, Tile, Poly);
			OutSalt = Salt;
			OutTile = static_cast<int32>(Tile);
			OutPoly = static_cast<int32>(Poly);
			return true;
		}

	private:
		bool IsShut(const dtPoly& Poly) const
		{
			return Shut != NoArea && Poly.getArea() == Shut;
		}

		const dtNavMesh& Mesh;
		uint8 Shut = NoArea;
	};

	/** What a navigation's search is made by, which it keeps to itself and those made from it: reached through one made from it,
	 *  as members of the navigation's own -- so that any map's mesh, of the engine's own class, searches through the world's
	 *  pieces first. Never made. */
	struct FSearchOf : public ANavigationData
	{
		static FFindPathPtr ANavigationData::*FindPath() { return &FSearchOf::FindPathImplementation; }
		static FFindPathPtr ANavigationData::*FindHierarchicalPath() { return &FSearchOf::FindHierarchicalPathImplementation; }
		static FTestPathPtr ANavigationData::*TestPath() { return &FSearchOf::TestPathImplementation; }
	};
}

namespace DreamCity::Navigation
{
	bool WorkOutReach(const ARecastNavMesh& Mesh, FDreamCityNavReach& Pieces, const int32 Budget, const int32 Sweep)
	{
		const dtNavMesh* Detour = Mesh.GetRecastMesh();
		return Detour && Pieces.Update(DreamCityReachSubsystemPrivate::FDetourSource(Mesh, *Detour), Budget, Sweep);
	}

	bool MayReach(const ARecastNavMesh& Mesh, const FDreamCityNavReach& Pieces, const NavNodeRef From, const NavNodeRef To)
	{
		const dtNavMesh* Detour = Mesh.GetRecastMesh();
		return !Detour || Pieces.MayReach(DreamCityReachSubsystemPrivate::FDetourSource(Mesh, *Detour), From, To);
	}
}

UDreamCityReachSubsystem* UDreamCityReachSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityReachSubsystem>() : nullptr;
}

bool UDreamCityReachSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityReachSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Whatever may change the meshes: a level streamed in or out with its chunks of them; and, heard as the navigation is
	// found (Tick), a mesh made again -- what the game marks as it runs, a door's, an obstacle's -- however soon it was done.
	LevelAddedHandle = FWorldDelegates::LevelAddedToWorld.AddWeakLambda(this, [this](ULevel*, UWorld* InWorld)
	{
		if (InWorld == GetWorld())
		{
			Changed();
		}
	});
	LevelRemovedHandle = FWorldDelegates::LevelRemovedFromWorld.AddWeakLambda(this, [this](ULevel*, UWorld* InWorld)
	{
		if (InWorld == GetWorld())
		{
			Changed();
		}
	});
}

void UDreamCityReachSubsystem::Deinitialize()
{
	if (UNavigationSystemV1* Navigation = Heard.Get())
	{
		Navigation->OnNavigationGenerationFinishedDelegate.RemoveDynamic(this, &UDreamCityReachSubsystem::GenerationFinished);
	}
	FWorldDelegates::LevelAddedToWorld.Remove(LevelAddedHandle);
	FWorldDelegates::LevelRemovedFromWorld.Remove(LevelRemovedHandle);
	// The meshes' searches as they were.
	using namespace DreamCityReachSubsystemPrivate;
	for (const TUniquePtr<FMesh>& Each : Meshes)
	{
		if (ARecastNavMesh* Mesh = Each->Mesh.Get())
		{
			if (Mesh->*FSearchOf::FindPath() == &UDreamCityReachSubsystem::FindPathReached)
			{
				Mesh->*FSearchOf::FindPath() = &ARecastNavMesh::FindPath;
				Mesh->*FSearchOf::FindHierarchicalPath() = &ARecastNavMesh::FindPath;
			}
			if (Mesh->*FSearchOf::TestPath() == &UDreamCityReachSubsystem::TestPathReached)
			{
				Mesh->*FSearchOf::TestPath() = &ARecastNavMesh::TestPath;
			}
		}
	}
	Meshes.Reset();
	Super::Deinitialize();
}

TStatId UDreamCityReachSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityReachSubsystem, STATGROUP_Tickables);
}

void UDreamCityReachSubsystem::Changed()
{
	for (const TUniquePtr<FMesh>& Each : Meshes)
	{
		Each->Reach.Changed();
	}
}

void UDreamCityReachSubsystem::GenerationFinished(ANavigationData* Data)
{
	Changed();
}

void UDreamCityReachSubsystem::Tick(const float DeltaTime)
{
	using namespace DreamCityReachSubsystemPrivate;
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Navigation)
	{
		return;
	}
	if (Heard.Get() != Navigation)
	{
		if (UNavigationSystemV1* Was = Heard.Get())
		{
			Was->OnNavigationGenerationFinishedDelegate.RemoveDynamic(this, &UDreamCityReachSubsystem::GenerationFinished);
		}
		Navigation->OnNavigationGenerationFinishedDelegate.AddUniqueDynamic(this, &UDreamCityReachSubsystem::GenerationFinished);
		Heard = Navigation;
	}
	Meshes.RemoveAll([](const TUniquePtr<FMesh>& Each) { return !Each->Mesh.IsValid(); });
	// Each Recast mesh of the world's, its search made through its pieces first -- where it searches as the engine's does,
	// not as a game's own class of it might.
	for (ANavigationData* Data : Navigation->NavDataSet)
	{
		ARecastNavMesh* Mesh = Cast<ARecastNavMesh>(Data);
		if (!Mesh || Meshes.ContainsByPredicate([Mesh](const TUniquePtr<FMesh>& Each) { return Each->Mesh.Get() == Mesh; }))
		{
			continue;
		}
		FMesh& Added = *Meshes.Add_GetRef(MakeUnique<FMesh>());
		Added.Mesh = Mesh;
		if (Mesh->*FSearchOf::FindPath() == &ARecastNavMesh::FindPath)
		{
			Mesh->*FSearchOf::FindPath() = &UDreamCityReachSubsystem::FindPathReached;
			Mesh->*FSearchOf::FindHierarchicalPath() = &UDreamCityReachSubsystem::FindPathReached;
		}
		if (Mesh->*FSearchOf::TestPath() == &ARecastNavMesh::TestPath)
		{
			Mesh->*FSearchOf::TestPath() = &UDreamCityReachSubsystem::TestPathReached;
		}
	}
	// While the navigation builds, what it makes is not known yet: nothing said until it is done.
	const bool bBuilding = Navigation->IsNavigationBuildInProgress();
	for (const TUniquePtr<FMesh>& Each : Meshes)
	{
		const dtNavMesh* Detour = Each->Mesh.IsValid() ? Each->Mesh->GetRecastMesh() : nullptr;
		if (bBuilding || !Detour)
		{
			Each->Reach.Changed();
			continue;
		}
		Each->Reach.Update(FDetourSource(*Each->Mesh, *Detour), TilesPerFrame, SweepPerFrame, CatchUpPerFrame);
	}
}

const UDreamCityReachSubsystem::FMesh* UDreamCityReachSubsystem::Find(const ANavigationData& Mesh) const
{
	const TUniquePtr<FMesh>* Found = Meshes.FindByPredicate([&Mesh](const TUniquePtr<FMesh>& Each) { return Each->Mesh.Get() == &Mesh; });
	return Found ? Found->Get() : nullptr;
}

int32 UDreamCityReachSubsystem::PieceOf(const ANavigationData& Mesh, const NavNodeRef Poly) const
{
	const FMesh* Of = Find(Mesh);
	const dtNavMesh* Detour = Of && Of->Mesh.IsValid() ? Of->Mesh->GetRecastMesh() : nullptr;
	return Detour ? Of->Reach.PieceOf(DreamCityReachSubsystemPrivate::FDetourSource(*Of->Mesh, *Detour), Poly) : INDEX_NONE;
}

bool UDreamCityReachSubsystem::MayReach(const ANavigationData& Mesh, const NavNodeRef From, const NavNodeRef To) const
{
	const FMesh* Of = Find(Mesh);
	const dtNavMesh* Detour = Of && Of->Mesh.IsValid() ? Of->Mesh->GetRecastMesh() : nullptr;
	return !Detour || Of->Reach.MayReach(DreamCityReachSubsystemPrivate::FDetourSource(*Of->Mesh, *Detour), From, To);
}

bool UDreamCityReachSubsystem::IsWhole(const ANavigationData& Mesh) const
{
	const FMesh* Of = Find(Mesh);
	return Of && Of->Reach.IsWhole();
}

bool UDreamCityReachSubsystem::MayReach(const FVector& From, const FVector& To) const
{
	const UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ARecastNavMesh* Mesh = Navigation ? Cast<const ARecastNavMesh>(Navigation->GetDefaultNavDataInstance()) : nullptr;
	if (!Mesh || !IsWhole(*Mesh))
	{
		return true;
	}
	const FVector Extent = Mesh->GetDefaultQueryExtent();
	const NavNodeRef A = Mesh->FindNearestPoly(From, Extent);
	const NavNodeRef B = Mesh->FindNearestPoly(To, Extent);
	return A == INVALID_NAVNODEREF || B == INVALID_NAVNODEREF || MayReach(*Mesh, A, B);
}

bool UDreamCityReachSubsystem::NoWay(const ANavigationData& Data, const FPathFindingQuery& Query) const
{
	const ARecastNavMesh* Mesh = Cast<const ARecastNavMesh>(&Data);
	if (Query.bAllowPartialPaths || !Mesh || !IsWhole(*Mesh))
	{
		return false;
	}
	// The pieces are of a mesh cut at its blockades: of one asked with a filter that goes over them, nothing is said.
	const uint8 Blockade = DreamCityReachSubsystemPrivate::BlockadeAreaOf(*Mesh);
	const FSharedConstNavQueryFilter& Filter = Query.QueryFilter.IsValid() ? Query.QueryFilter : Mesh->GetDefaultQueryFilter();
	const FRecastQueryFilter* Costs = Filter.IsValid() ? static_cast<const FRecastQueryFilter*>(Filter->GetImplementation()) : nullptr;
	if (Blockade != DreamCityReachSubsystemPrivate::NoArea && Costs && Costs->getAreaCost(Blockade) < DT_UNWALKABLE_POLY_COST)
	{
		return false;
	}
	const FVector Extent = Mesh->GetDefaultQueryExtent();
	const NavNodeRef From = Mesh->FindNearestPoly(Query.StartLocation, Extent, Query.QueryFilter);
	const NavNodeRef To = Mesh->FindNearestPoly(Query.EndLocation, Extent, Query.QueryFilter);
	const bool bNoWay = From != INVALID_NAVNODEREF && To != INVALID_NAVNODEREF && !MayReach(*Mesh, From, To);
	FailedAtOnce += bNoWay ? 1 : 0;
	return bNoWay;
}

FPathFindingResult UDreamCityReachSubsystem::FindPathReached(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query)
{
	const ANavigationData* Data = Query.NavData.Get();
	const UDreamCityReachSubsystem* Self = Data ? Get(Data) : nullptr;
	if (Self && Self->NoWay(*Data, Query))
	{
		return FPathFindingResult(ENavigationQueryResult::Fail);
	}
	return ARecastNavMesh::FindPath(AgentProperties, Query);
}

bool UDreamCityReachSubsystem::TestPathReached(const FNavAgentProperties& AgentProperties, const FPathFindingQuery& Query, int32* NumVisitedNodes)
{
	const ANavigationData* Data = Query.NavData.Get();
	const UDreamCityReachSubsystem* Self = Data ? Get(Data) : nullptr;
	if (Self && Self->NoWay(*Data, Query))
	{
		if (NumVisitedNodes)
		{
			*NumVisitedNodes = 0;
		}
		return false;
	}
	return ARecastNavMesh::TestPath(AgentProperties, Query, NumVisitedNodes);
}
