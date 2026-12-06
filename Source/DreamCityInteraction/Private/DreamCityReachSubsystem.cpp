// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityReachSubsystem.h"

#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
#include "DreamCityData.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavLeaks.h"
#include "DreamCityWhereIndex.h"
#include "Engine/World.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "NavMesh/RecastHelpers.h"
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

	/** The bit of an area of a mesh's in a mask of areas; none for NoArea. */
	uint64 BitOf(const uint8 Area)
	{
		return Area < 64 ? (uint64(1) << Area) : 0;
	}

	/** A Detour mesh as FDreamCityNavReach reads it: a polygon of an area of Shut -- a blockade shut, a locked door -- joined to
	 *  none. */
	class FDetourSource final : public IDreamCityNavReachSource
	{
	public:
		explicit FDetourSource(const dtNavMesh& InMesh, const uint64 InShut = 0) : Mesh(InMesh), Shut(InShut) {}

		FDetourSource(const ARecastNavMesh& Of, const dtNavMesh& InMesh) : FDetourSource(InMesh, BitOf(BlockadeAreaOf(Of))) {}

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
				if (Shut != 0)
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

		bool IsShut(const dtPoly& Poly) const
		{
			return (Shut & BitOf(Poly.getArea())) != 0;
		}

	private:
		const dtNavMesh& Mesh;
		uint64 Shut = 0;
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

	TArray<FDreamCityNavLeak> FindLeaks(const ARecastNavMesh& Mesh, const UDreamCityData& City, const TFunctionRef<bool(FName Region)> IsOpen, const int32 Most)
	{
		using namespace DreamCityReachSubsystemPrivate;
		TArray<FDreamCityNavLeak> Out;
		const dtNavMesh* Detour = Mesh.GetRecastMesh();
		if (!Detour)
		{
			return Out;
		}
		// A blockade's and a locked door's polygons joined to none: what they stop is apart.
		const int32 Locked = Mesh.GetAreaID(UDreamCityNavAreaDoorLocked::StaticClass());
		const uint64 Shut = BitOf(BlockadeAreaOf(Mesh)) | (Locked >= 0 && Locked < NoArea ? BitOf(static_cast<uint8>(Locked)) : 0);
		const FDetourSource Source(*Detour, Shut);
		FDreamCityNavReach Pieces;
		for (int32 Pass = 0; Pass < 8 && !Pieces.Update(Source, TNumericLimits<int32>::Max(), -1, -1); ++Pass)
		{
		}

		// Each piece's first polygon on the ground of a lot of a region open, and of one shut.
		struct FSeen
		{
			FVector Open = FVector::ZeroVector;
			FVector Closed = FVector::ZeroVector;
			FName OpenRegion;
			FName ClosedRegion;
			bool bOpen = false;
			bool bClosed = false;
		};
		TMap<int32, FSeen> ByPiece;
		const FDreamCityWhereIndex Lots(City);
		for (int32 Tile = 0; Tile < Detour->getMaxTiles(); ++Tile)
		{
			const dtMeshTile* At = Detour->getTile(Tile);
			if (!At || !At->header)
			{
				continue;
			}
			const dtPolyRef Base = Detour->getPolyRefBase(At);
			for (int32 Poly = 0; Poly < At->header->polyCount; ++Poly)
			{
				const dtPoly& Of = At->polys[Poly];
				if (Of.getType() != DT_POLYTYPE_GROUND || Source.IsShut(Of) || Of.vertCount == 0)
				{
					continue;
				}
				FVector Middle = FVector::ZeroVector;
				for (int32 Vert = 0; Vert < Of.vertCount; ++Vert)
				{
					// A tile's vertices are kept from its corner.
					dtReal World[3];
					At->verts[Of.verts[Vert]].toWorld(At->header->bmin, World);
					Middle += Recast2UnrealPoint(FVector(World[0], World[1], World[2]));
				}
				Middle /= Of.vertCount;
				const int32 Lot = Lots.LotAt(Middle);
				const FName Region = Lot != INDEX_NONE ? City.Lots[Lot].Region : NAME_None;
				if (Region.IsNone())
				{
					continue;
				}
				const int32 Piece = Pieces.PieceOf(Source, static_cast<NavNodeRef>(Base | static_cast<dtPolyRef>(Poly)));
				if (Piece == INDEX_NONE)
				{
					continue;
				}
				FSeen& Seen = ByPiece.FindOrAdd(Piece);
				if (IsOpen(Region) && !Seen.bOpen)
				{
					Seen.bOpen = true;
					Seen.Open = Middle;
					Seen.OpenRegion = Region;
				}
				else if (!IsOpen(Region) && !Seen.bClosed)
				{
					Seen.bClosed = true;
					Seen.Closed = Middle;
					Seen.ClosedRegion = Region;
				}
			}
		}

		// Of each piece joining both, the way between them, as the public goes: by no locked door, no blockade.
		const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(Mesh, nullptr, UDreamCityNavFilterPublic::StaticClass());
		for (const TPair<int32, FSeen>& Each : ByPiece)
		{
			const FSeen& Seen = Each.Value;
			if (!Seen.bOpen || !Seen.bClosed || Out.Num() >= Most)
			{
				continue;
			}
			FDreamCityNavLeak& Leak = Out.AddDefaulted_GetRef();
			Leak.From = Seen.Open;
			Leak.To = Seen.Closed;
			Leak.FromRegion = Seen.OpenRegion;
			Leak.ToRegion = Seen.ClosedRegion;
			FPathFindingQuery Query(nullptr, Mesh, Seen.Open, Seen.Closed, Filter);
			Query.SetAllowPartialPaths(false);
			const FPathFindingResult Found = ARecastNavMesh::FindPath(Mesh.GetConfig(), Query);
			if (Found.IsSuccessful() && Found.Path.IsValid())
			{
				for (const FNavPathPoint& Point : Found.Path->GetPathPoints())
				{
					Leak.Way.Add(Point.Location);
				}
			}
			// Where the way first comes onto a lot of a region shut: through the gap, the street before it no lot's.
			Leak.Gap = Leak.To;
			for (const FVector& Point : Leak.Way)
			{
				const int32 Lot = Lots.LotAt(Point);
				if (Lot != INDEX_NONE && !City.Lots[Lot].Region.IsNone() && !IsOpen(City.Lots[Lot].Region))
				{
					Leak.Gap = Point;
					break;
				}
			}
		}
		return Out;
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
