// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityReachSubsystem.h"

#include "Detour/DetourNavMesh.h"
#include "Detour/DetourNavMeshQuery.h"
#include "DreamCityData.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavLeaks.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityRegions.h"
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

	/** How far apart two gaps into one region are to be two leaks, cm: of one gap, the polygons it opens on. */
	constexpr double LeaksApart = 2000.0;

	/**
	 * Whose ground a point is, as a city's leaks are judged (Navigation.md, Leaks): a lot's region's; on a road -- between its
	 * street lines -- the road's (UDreamCityData::RoadRegions), any road of a region open there making it open; near enough a
	 * road of a region open that a blockade across a road turning off it may yet be ahead -- RoadBlockadeIn past its street line
	 * and the blockade's depth -- or on a road's way in where a blockade standing stops it up -- its region before open, its
	 * region beyond shut -- up to past the nearest such to that end, no one's to say; else its block's. A lot or block of no
	 * region, no one's.
	 */
	class FGroundRegions
	{
	public:
		enum class EIs : uint8
		{
			Unsaid,
			Open,
			Shut,
		};

		explicit FGroundRegions(const UDreamCityData& InCity) : City(InCity), Places(InCity)
		{
			const FDreamCityNetwork& Network = City.Network;
			const auto RegionOf = [this, &Network](const int32 SubEdge)
			{
				const FName* Region = Network.SubEdges.IsValidIndex(SubEdge) ? City.RoadRegions.Find(Network.SubEdges[SubEdge].Id) : nullptr;
				return Region ? *Region : NAME_None;
			};
			// How many sides of blocks of a region each road is, as the regions' blockades are stood by: a spike two, a shore or
			// a wall's face two. A road of none runs out past the city's edge, the ground of no region, whatever its own; a
			// road of one is on it.
			TMap<int32, int32> Held;
			for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const int32 Parent = Network.SubEdges[SubEdge].ParentIndex;
				const EDreamCityRoadKind Kind = Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Kind : EDreamCityRoadKind::Road;
				if (Kind == EDreamCityRoadKind::Water || Kind == EDreamCityRoadKind::Wall)
				{
					Held.Add(SubEdge, 2);
				}
			}
			for (const FDreamCityBlock& Block : City.Blocks)
			{
				if (Block.Region.IsNone())
				{
					continue;
				}
				for (const FDreamCityBlockSide& Side : Block.Sides)
				{
					++Held.FindOrAdd(Side.SubEdge);
				}
				for (const int32 Spike : Block.Spikes)
				{
					Held.FindOrAdd(Spike) += 2;
				}
			}
			// At a node on the ground of no region, a road's way in up to past where its blockade stands -- beyond the street
			// lines of the roads on it -- is too near the ground of no region to say.
			const auto FreeAt = [&Network, &Held, &RegionOf](const int32 NodeIndex)
			{
				if (!Network.Nodes.IsValidIndex(NodeIndex) || Network.Nodes[NodeIndex].Layer != 0)
				{
					return 0.0;
				}
				bool bOnNone = false;
				double Reach = 0.0;
				for (const FDreamCityNodeLink& Link : Network.Nodes[NodeIndex].Links)
				{
					if (Network.SubEdges.IsValidIndex(Link.SubEdge) && (RegionOf(Link.SubEdge).IsNone() || Held.FindRef(Link.SubEdge) < 2))
					{
						const FDreamCitySubEdge& Road = Network.SubEdges[Link.SubEdge];
						bOnNone = true;
						Reach = RegionOf(Link.SubEdge).IsNone() ? Reach : FMath::Max(Reach, Road.Width * 0.5 + Road.Sidewalk);
					}
				}
				return bOnNone ? Reach + Margin : 0.0;
			};
			for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const FDreamCitySubEdge& Road = Network.SubEdges[SubEdge];
				const FName Region = RegionOf(SubEdge);
				if (Region.IsNone() || Road.Points.Num() < 2 || Held.FindRef(SubEdge) == 0)
				{
					continue;
				}
				FRoad& Of = Roads.AddDefaulted_GetRef();
				Of.Region = Region;
				Of.Half = Road.Width * 0.5 + Road.Sidewalk;
				for (const FVector& Point : Road.Points)
				{
					Of.Points.Add(FVector2D(Point));
				}
				for (int32 At = 0; At + 1 < Of.Points.Num(); ++At)
				{
					Of.Length += FVector2D::Distance(Of.Points[At], Of.Points[At + 1]);
				}
				Of.FreeStart = FreeAt(Road.StartNode);
				Of.FreeEnd = FreeAt(Road.EndNode);
				const FBox2D Box = FBox2D(Of.Points).ExpandBy(Of.Half + Margin);
				for (int32 X = CellOf(Box.Min.X); X <= CellOf(Box.Max.X); ++X)
				{
					for (int32 Y = CellOf(Box.Min.Y); Y <= CellOf(Box.Max.Y); ++Y)
					{
						Cells.FindOrAdd(FIntPoint(X, Y)).Add(Roads.Num() - 1);
					}
				}
				IndexOf.Add(Road.Id, Roads.Num() - 1);
			}
			// Every road's blockades, each from the end it faces away from: while one stands, the road's way in up to past it --
			// past the street lines of the roads there, round a corner's or a junction's far side -- too near the roads open to say.
			for (const FDreamCityBlockade& Blockade : City.Blockades)
			{
				const int32* Index = Blockade.Kind == EDreamCityBlockadeKind::Road ? IndexOf.Find(Blockade.Way) : nullptr;
				if (!Index)
				{
					continue;
				}
				FRoad& Of = Roads[*Index];
				double Least = TNumericLimits<double>::Max();
				double Along = 0.0;
				double Gone = 0.0;
				bool bFromStart = true;
				for (int32 At = 0; At + 1 < Of.Points.Num(); ++At)
				{
					const FVector2D On = FMath::ClosestPointOnSegment2D(FVector2D(Blockade.Location), Of.Points[At], Of.Points[At + 1]);
					const double Distance = FVector2D::Distance(On, FVector2D(Blockade.Location));
					if (Distance < Least)
					{
						Least = Distance;
						Along = Gone + FVector2D::Distance(Of.Points[At], On);
						bFromStart = FVector2D::DotProduct(FVector2D(Blockade.Across), Of.Points[At + 1] - Of.Points[At]) >= 0.0;
					}
					Gone += FVector2D::Distance(Of.Points[At], Of.Points[At + 1]);
				}
				// From the end it faces away from -- past the middle, a road stopped up at that end alone.
				Of.Stops.Add({ bFromStart ? Along + DreamCity::Navigation::BlockadeDepth : Of.Length - Along + DreamCity::Navigation::BlockadeDepth,
					bFromStart, Blockade.Inside, Blockade.Outside });
			}
		}

		EIs Judge(const FVector& Point, const TFunctionRef<bool(FName)> IsOpen, FName& OutRegion) const
		{
			OutRegion = NAME_None;
			const int32 Lot = Places.LotAt(Point);
			if (Lot != INDEX_NONE)
			{
				return Say(City.Lots[Lot].Region, IsOpen, OutRegion);
			}
			bool bTooNear = false;
			FName ShutRoad;
			if (const TArray<int32>* Near = Cells.Find(FIntPoint(CellOf(Point.X), CellOf(Point.Y))))
			{
				for (const int32 Index : *Near)
				{
					const FRoad& Road = Roads[Index];
					double Least = TNumericLimits<double>::Max();
					double Along = 0.0;
					double Gone = 0.0;
					for (int32 At = 0; At + 1 < Road.Points.Num(); ++At)
					{
						const FVector2D On = FMath::ClosestPointOnSegment2D(FVector2D(Point), Road.Points[At], Road.Points[At + 1]);
						const double Distance = FVector2D::Distance(On, FVector2D(Point));
						if (Distance < Least)
						{
							Least = Distance;
							Along = Gone + FVector2D::Distance(Road.Points[At], On);
						}
						Gone += FVector2D::Distance(Road.Points[At], Road.Points[At + 1]);
					}
					if (IsOpen(Road.Region))
					{
						if (Least <= Road.Half)
						{
							OutRegion = Road.Region;
							return EIs::Open;
						}
						bTooNear |= Least <= Road.Half + Margin;
					}
					else if (Least <= Road.Half)
					{
						// Its way in from the ground of no region, and its end round past it, or to a blockade standing, too near to
						// say: the nearest standing to each end, a stretch past it of the region beyond, shut.
						double FreeStart = Road.FreeStart;
						double FreeEnd = Road.FreeEnd;
						double StopStart = TNumericLimits<double>::Max();
						double StopEnd = TNumericLimits<double>::Max();
						for (const FStop& Stop : Road.Stops)
						{
							if (IsOpen(Stop.Inside) && !IsOpen(Stop.Outside))
							{
								double& Nearest = Stop.bFromStart ? StopStart : StopEnd;
								Nearest = FMath::Min(Nearest, Stop.In);
							}
						}
						FreeStart = StopStart < TNumericLimits<double>::Max() ? FMath::Max(FreeStart, StopStart) : FreeStart;
						FreeEnd = StopEnd < TNumericLimits<double>::Max() ? FMath::Max(FreeEnd, StopEnd) : FreeEnd;
						if (Along < FreeStart || Along > Road.Length - FreeEnd)
						{
							bTooNear = true;
						}
						else if (ShutRoad.IsNone())
						{
							ShutRoad = Road.Region;
						}
					}
				}
			}
			if (bTooNear)
			{
				return EIs::Unsaid;
			}
			if (!ShutRoad.IsNone())
			{
				OutRegion = ShutRoad;
				return EIs::Shut;
			}
			const int32 Block = Places.BlockAt(FVector2D(Point));
			return Block != INDEX_NONE ? Say(City.Blocks[Block].Region, IsOpen, OutRegion) : EIs::Unsaid;
		}

	private:
		/** A blockade on a road: how far in from the end it faces away from to past it, and the regions either side. */
		struct FStop
		{
			double In = 0.0;
			bool bFromStart = true;
			FName Inside;
			FName Outside;
		};

		struct FRoad
		{
			TArray<FVector2D> Points;
			double Half = 0.0;
			double Length = 0.0;
			// How far in from each end is too near the ground of no region to say.
			double FreeStart = 0.0;
			double FreeEnd = 0.0;
			TArray<FStop> Stops;
			FName Region;
		};

		static constexpr double Margin = DreamCity::Regions::RoadBlockadeIn + DreamCity::Navigation::BlockadeDepth;
		static constexpr double CellSize = 5000.0;

		static int32 CellOf(const double Coordinate)
		{
			return FMath::FloorToInt32(Coordinate / CellSize);
		}

		static EIs Say(const FName Region, const TFunctionRef<bool(FName)> IsOpen, FName& OutRegion)
		{
			OutRegion = Region;
			return Region.IsNone() ? EIs::Unsaid : IsOpen(Region) ? EIs::Open : EIs::Shut;
		}

		const UDreamCityData& City;
		const FDreamCityWhereIndex Places;
		TArray<FRoad> Roads;
		TMap<FDreamCityId, int32> IndexOf;
		TMap<FIntPoint, TArray<int32>> Cells;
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
		if (!Detour || City.Regions.IsEmpty() || Most <= 0)
		{
			return Out;
		}
		// A blockade's and a locked door's polygons gone through by none.
		const int32 Locked = Mesh.GetAreaID(UDreamCityNavAreaDoorLocked::StaticClass());
		const FDetourSource Source(*Detour, BitOf(BlockadeAreaOf(Mesh)) | (Locked >= 0 && Locked < NoArea ? BitOf(static_cast<uint8>(Locked)) : 0));
		const FGroundRegions Ground(City);

		// Each polygon by a number of its own: its tile's first and its place in it.
		const int32 MaxTiles = Detour->getMaxTiles();
		TArray<int32> First;
		First.SetNumZeroed(MaxTiles + 1);
		for (int32 Tile = 0; Tile < MaxTiles; ++Tile)
		{
			const dtMeshTile* At = Detour->getTile(Tile);
			First[Tile + 1] = First[Tile] + (At && At->header ? At->header->polyCount : 0);
		}
		const auto NumberOf = [Detour, &First](const dtPolyRef Ref)
		{
			unsigned int Salt = 0;
			unsigned int Tile = 0;
			unsigned int Poly = 0;
			Detour->decodePolyId(Ref, Salt, Tile, Poly);
			return int32(Tile) < First.Num() - 1 ? First[Tile] + int32(Poly) : INDEX_NONE;
		};
		const auto MiddleOf = [](const dtMeshTile& At, const dtPoly& Poly)
		{
			FVector Middle = FVector::ZeroVector;
			for (int32 Vert = 0; Vert < Poly.vertCount; ++Vert)
			{
				// A tile's vertices are kept from its corner.
				dtReal World[3];
				At.verts[Poly.verts[Vert]].toWorld(At.header->bmin, World);
				Middle += Recast2UnrealPoint(FVector(World[0], World[1], World[2]));
			}
			return Poly.vertCount > 0 ? Middle / Poly.vertCount : Middle;
		};

		// From every polygon on ground open, out over the mesh -- by no blockade, no locked door, through ground of no region or
		// too near to say -- to the first of each way on ground shut: where it comes on it, a gap.
		TBitArray<> Seen(false, First.Last());
		TArray<dtPolyRef> CameFrom;
		CameFrom.SetNumZeroed(First.Last());
		TArray<dtPolyRef> Frontier;
		for (int32 Tile = 0; Tile < MaxTiles; ++Tile)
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
				FName Region;
				if (Of.getType() == DT_POLYTYPE_GROUND && Of.vertCount > 0 && !Source.IsShut(Of)
					&& Ground.Judge(MiddleOf(*At, Of), IsOpen, Region) == FGroundRegions::EIs::Open)
				{
					Seen[First[Tile] + Poly] = true;
					Frontier.Add(Base | static_cast<dtPolyRef>(Poly));
				}
			}
		}
		struct FFound
		{
			dtPolyRef From = 0;
			FVector To = FVector::ZeroVector;
			FVector Gap = FVector::ZeroVector;
			FName Region;
		};
		TArray<FFound> Found;
		for (int32 Next = 0; Next < Frontier.Num() && Found.Num() < Most; ++Next)
		{
			const dtPolyRef Ref = Frontier[Next];
			const dtMeshTile* At = nullptr;
			const dtPoly* Of = nullptr;
			Detour->getTileAndPolyByRefUnsafe(Ref, &At, &Of);
			// Through the mesh's own accessor: links added after a tile was built are kept apart.
			for (unsigned int Link = Of->firstLink; Link != DT_NULL_LINK && Found.Num() < Most; Link = Detour->getLink(At, Link).next)
			{
				const dtLink& Joined = Detour->getLink(At, Link);
				const int32 Number = Joined.ref ? NumberOf(Joined.ref) : INDEX_NONE;
				if (Number == INDEX_NONE || Seen[Number])
				{
					continue;
				}
				const dtMeshTile* OtherAt = nullptr;
				const dtPoly* Other = nullptr;
				Detour->getTileAndPolyByRefUnsafe(Joined.ref, &OtherAt, &Other);
				if (!Other || Source.IsShut(*Other))
				{
					continue;
				}
				Seen[Number] = true;
				CameFrom[Number] = Ref;
				FName Region;
				const FVector Middle = MiddleOf(*OtherAt, *Other);
				if (Other->getType() != DT_POLYTYPE_GROUND || Ground.Judge(Middle, IsOpen, Region) != FGroundRegions::EIs::Shut)
				{
					Frontier.Add(Joined.ref);
					continue;
				}
				// The edge it was come on by; one gap however many polygons it opens on.
				FVector Gap = Middle;
				if (Joined.edge < Of->vertCount && Of->getType() == DT_POLYTYPE_GROUND)
				{
					dtReal A[3];
					dtReal B[3];
					At->verts[Of->verts[Joined.edge]].toWorld(At->header->bmin, A);
					At->verts[Of->verts[(Joined.edge + 1) % Of->vertCount]].toWorld(At->header->bmin, B);
					Gap = (Recast2UnrealPoint(FVector(A[0], A[1], A[2])) + Recast2UnrealPoint(FVector(B[0], B[1], B[2]))) * 0.5;
				}
				if (Found.ContainsByPredicate([&](const FFound& Each) { return Each.Region == Region && FVector::Dist2D(Each.Gap, Gap) < LeaksApart; }))
				{
					continue;
				}
				dtPolyRef Root = Ref;
				for (int32 Back = NumberOf(Root); Back != INDEX_NONE && CameFrom[Back] != 0; Back = NumberOf(Root))
				{
					Root = CameFrom[Back];
				}
				Found.Add({ Root, Middle, Gap, Region });
			}
		}

		// Each a way from where it set out, as the public goes: by no locked door, no blockade.
		const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(Mesh, nullptr, UDreamCityNavFilterPublic::StaticClass());
		for (const FFound& Each : Found)
		{
			const dtMeshTile* At = nullptr;
			const dtPoly* Of = nullptr;
			Detour->getTileAndPolyByRefUnsafe(Each.From, &At, &Of);
			FDreamCityNavLeak& Leak = Out.AddDefaulted_GetRef();
			Leak.From = MiddleOf(*At, *Of);
			Ground.Judge(Leak.From, IsOpen, Leak.FromRegion);
			Leak.To = Each.To;
			Leak.ToRegion = Each.Region;
			Leak.Gap = Each.Gap;
			FPathFindingQuery Query(nullptr, Mesh, Leak.From, Leak.To, Filter);
			Query.SetAllowPartialPaths(false);
			const FPathFindingResult Path = ARecastNavMesh::FindPath(Mesh.GetConfig(), Query);
			if (Path.IsSuccessful() && Path.Path.IsValid())
			{
				for (const FNavPathPoint& Point : Path.Path->GetPathPoints())
				{
					Leak.Way.Add(Point.Location);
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
