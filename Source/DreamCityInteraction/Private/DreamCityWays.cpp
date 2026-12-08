// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWays.h"

#include "DreamCityBlocks.h"
#include "DreamCityData.h"
#include "DreamCityRegions.h"

namespace DreamCityWaysPrivate
{
	/** A node waiting to be settled, nearest first. */
	struct FWaiting
	{
		double Distance = 0.0;
		int32 Node = INDEX_NONE;

		bool operator<(const FWaiting& Other) const
		{
			return Distance < Other.Distance;
		}
	};

	/** Whether an edge joins two walk nodes: a way over the road away from its crossings joins none, and is no way found. */
	bool HasNodes(const FDreamCityWalkEdge& Edge)
	{
		return Edge.Start != INDEX_NONE && Edge.End != INDEX_NONE;
	}

	/** The lamps, trees, signals, rails, seats and stop signs of a city, on the ground, by squares Cell wide. */
	struct FObstacles
	{
		static constexpr double Cell = 800.0;

		TMap<FIntPoint, TArray<FVector2D>> In;

		explicit FObstacles(const UDreamCityData& City)
		{
			static const FName Tags[] = { DreamCity::PointTags::Light, DreamCity::PointTags::Tree, DreamCity::PointTags::Signal, DreamCity::PointTags::Barrier,
				DreamCity::PointTags::Seat, DreamCity::PointTags::Stop };
			for (const FDreamCityPoint& Point : City.Points)
			{
				for (const FName Tag : Tags)
				{
					if (Point.HasTag(Tag))
					{
						In.FindOrAdd(SquareOf(FVector2D(Point.Location))).Add(FVector2D(Point.Location));
						break;
					}
				}
			}
		}

		static FIntPoint SquareOf(const FVector2D& Point)
		{
			return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
		}

		/** How far the nearest is from Point, up to Within. */
		double Nearest(const FVector2D& Point, const double Within) const
		{
			double Best = Within;
			const FIntPoint Low = SquareOf(Point - FVector2D(Within));
			const FIntPoint High = SquareOf(Point + FVector2D(Within));
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				for (int32 Y = Low.Y; Y <= High.Y; ++Y)
				{
					if (const TArray<FVector2D>* Here = In.Find(FIntPoint(X, Y)))
					{
						for (const FVector2D& Each : *Here)
						{
							Best = FMath::Min(Best, FVector2D::Distance(Each, Point));
						}
					}
				}
			}
			return Best;
		}
	};

	/** How far from the node at either end of a road its points stay off: as far as the widest road meeting there reaches from
	 *  its middle, sidewalk and all. */
	double NodeReach(const FDreamCityNetwork& Network, const int32 Node)
	{
		double Reach = 0.0;
		if (Network.Nodes.IsValidIndex(Node))
		{
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (Network.SubEdges.IsValidIndex(Link.SubEdge))
				{
					const FDreamCitySubEdge& Road = Network.SubEdges[Link.SubEdge];
					Reach = FMath::Max(Reach, Road.Width * 0.5 + Road.Sidewalk);
				}
			}
		}
		return Reach;
	}

	/** How low the lowest way over Point is above it, cm -- of the ways on foot a little wider than they are, over its ground --
	 *  up to Within. */
	double Headroom(const FDreamCityWalkGraph& Walks, const FVector& Point, const double Within)
	{
		double Lowest = Within;
		for (const int32 Edge : Walks.EdgesNear(Point, 300.0))
		{
			double Gap = 0.0;
			const FVector Over = Walks.PointAt(Edge, Walks.NearestAlong(Edge, Point + FVector(0.0, 0.0, Within * 0.5), &Gap));
			const double Rise = Over.Z - Point.Z;
			if (Rise > 50.0 && FVector2D::Distance(FVector2D(Over), FVector2D(Point)) <= Walks.GetEdges()[Edge].Width * 0.5 + 50.0)
			{
				Lowest = FMath::Min(Lowest, Rise);
			}
		}
		return Lowest;
	}

	/** Points along a polyline, Across to its right (negative, its left), every Spacing from Start to End along it, half a
	 *  spacing in from each; with the way it runs at each. */
	void Along(const TArray<FVector>& Points, const double Across, const double Start, const double End, const double Spacing,
		TFunctionRef<void(const FVector&, const FVector&)> Visit)
	{
		if (End - Start < Spacing * 0.5 || Points.Num() < 2)
		{
			return;
		}
		const int32 Count = FMath::Max(1, FMath::RoundToInt32((End - Start) / Spacing));
		const double Step = (End - Start) / Count;
		int32 Segment = 0;
		double SegmentStart = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double At = Start + Step * (Index + 0.5);
			while (Segment + 2 < Points.Num() && SegmentStart + FVector::Dist2D(Points[Segment], Points[Segment + 1]) < At)
			{
				SegmentStart += FVector::Dist2D(Points[Segment], Points[Segment + 1]);
				++Segment;
			}
			const FVector A = Points[Segment];
			const FVector B = Points[Segment + 1];
			const double Length = FVector::Dist2D(A, B);
			const double T = Length > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp((At - SegmentStart) / Length, 0.0, 1.0) : 0.0;
			const FVector Direction = FVector(FVector2D(B - A).GetSafeNormal(), 0.0);
			// +Y is on the right of a road running along +X.
			const FVector Right(-Direction.Y, Direction.X, 0.0);
			Visit(FMath::Lerp(A, B, T) + Right * Across, Direction);
		}
	}

	double LengthOf(const TArray<FVector>& Points)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Points[Index], Points[Index + 1]);
		}
		return Length;
	}
}

FDreamCityWalkPoint FDreamCityWalkField::NearestOpen(const FDreamCityWalkGraph& Walks, const FVector& Point, const TBitArray<>* Shut, const double MaxGap)
{
	using namespace DreamCityWaysPrivate;
	FDreamCityWalkPoint Best;
	double BestGap = MaxGap;
	for (const int32 Edge : Walks.EdgesNear(Point, MaxGap))
	{
		const FDreamCityWalkEdge& Of = Walks.GetEdges()[Edge];
		if (!HasNodes(Of) || FDreamCityWalkGraph::IsShut(Shut, Edge))
		{
			continue;
		}
		double Gap = 0.0;
		const double Along = Walks.NearestAlong(Edge, Point, &Gap);
		if (Gap < BestGap || (Gap == BestGap && !Best.IsValid()))
		{
			BestGap = Gap;
			Best.Edge = Edge;
			Best.Distance = Along;
			Best.Location = Walks.PointAt(Edge, Along);
			Best.Gap = Gap;
		}
	}
	return Best;
}

FDreamCityWalkField::FDreamCityWalkField(const FDreamCityWalkGraph& InWalks, const FVector& From, const TBitArray<>* InShut, const double MaxGap)
	: FDreamCityWalkField(InWalks, TConstArrayView<FVector>(&From, 1), InShut, MaxGap)
{
}

FDreamCityWalkField::FDreamCityWalkField(const FDreamCityWalkGraph& InWalks, const TConstArrayView<FVector> From, const TBitArray<>* InShut, const double MaxGap)
	: Walks(&InWalks)
{
	using namespace DreamCityWaysPrivate;
	if (InShut)
	{
		Shut = *InShut;
	}
	for (const FVector& Place : From)
	{
		const FDreamCityWalkPoint Start = NearestOpen(InWalks, Place, &Shut, MaxGap);
		if (Start.IsValid())
		{
			Starts.Add(Start);
		}
	}
	if (Starts.IsEmpty())
	{
		return;
	}
	const TArray<FDreamCityWalkEdge>& Edges = InWalks.GetEdges();
	NodeDistance.Init(TNumericLimits<double>::Max(), InWalks.GetNodes().Num());
	TArray<FWaiting> Heap;
	const auto Reach = [&Heap, this](const int32 Node, const double Distance)
	{
		if (Distance < NodeDistance[Node])
		{
			NodeDistance[Node] = Distance;
			Heap.HeapPush({ Distance, Node });
		}
	};
	// Each place's gap to its way counted from the first.
	for (const FDreamCityWalkPoint& Start : Starts)
	{
		const FDreamCityWalkEdge& First = Edges[Start.Edge];
		Reach(First.Start, Start.Gap + Start.Distance);
		Reach(First.End, Start.Gap + First.Length - Start.Distance);
	}
	while (!Heap.IsEmpty())
	{
		FWaiting Next;
		Heap.HeapPop(Next, EAllowShrinking::No);
		if (Next.Distance > NodeDistance[Next.Node])
		{
			continue;
		}
		for (const int32 Edge : InWalks.EdgesAt(Next.Node))
		{
			const FDreamCityWalkEdge& Of = Edges[Edge];
			if (HasNodes(Of) && !FDreamCityWalkGraph::IsShut(&Shut, Edge))
			{
				Reach(InWalks.OtherEnd(Edge, Next.Node), Next.Distance + Of.Length);
			}
		}
	}
}

double FDreamCityWalkField::DistanceTo(const FVector& Point, const double MaxGap) const
{
	if (!IsValid())
	{
		return -1.0;
	}
	const FDreamCityWalkPoint To = NearestOpen(*Walks, Point, &Shut, MaxGap);
	if (!To.IsValid())
	{
		return -1.0;
	}
	const FDreamCityWalkEdge& Edge = Walks->GetEdges()[To.Edge];
	double Best = TNumericLimits<double>::Max();
	for (const FDreamCityWalkPoint& Start : Starts)
	{
		if (To.Edge == Start.Edge)
		{
			Best = FMath::Min(Best, Start.Gap + FMath::Abs(To.Distance - Start.Distance));
		}
	}
	if (NodeDistance[Edge.Start] < TNumericLimits<double>::Max())
	{
		Best = FMath::Min(Best, NodeDistance[Edge.Start] + To.Distance);
	}
	if (NodeDistance[Edge.End] < TNumericLimits<double>::Max())
	{
		Best = FMath::Min(Best, NodeDistance[Edge.End] + Edge.Length - To.Distance);
	}
	return Best < TNumericLimits<double>::Max() ? Best + To.Gap : -1.0;
}

namespace DreamCity::Ways
{
	TBitArray<> ShutBy(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, const TFunctionRef<bool(const FDreamCityBlockade&)> IsClosed)
	{
		TBitArray<> Shut(false, Walks.GetEdges().Num());
		for (const FDreamCityBlockade& Blockade : City.Blockades)
		{
			if (IsClosed(Blockade))
			{
				for (const FDreamCityShutEdge& Edge : Walks.EdgesAcross(Blockade.Location, FVector(Blockade.Across, 0.0), Blockade.Width, Blockade.MinZ, Blockade.MaxZ))
				{
					if (Shut.IsValidIndex(Edge.Edge))
					{
						Shut[Edge.Edge] = true;
					}
				}
			}
		}
		return Shut;
	}

	TSet<FName> RegionsOpenBy(const UDreamCityData& City, const int32 Round)
	{
		TSet<FName> Open;
		for (const FDreamCityRegion& Region : City.Regions)
		{
			if (Region.Opens != INDEX_NONE && Region.Opens <= Round)
			{
				Open.Add(Region.Id);
			}
		}
		return Open;
	}

	bool IsClosedWith(const FDreamCityBlockade& Blockade, const TSet<FName>& Open)
	{
		const auto IsOpen = [&Open](const FName Region) { return Region.IsNone() || Open.Contains(Region); };
		return !(IsOpen(Blockade.Inside) && IsOpen(Blockade.Outside));
	}

	TArray<FDreamCitySweepPoint> SweepPointsOf(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, const double Spacing, const int32 MainRank,
		const double LargeClear, const double LargeHeadroom)
	{
		using namespace DreamCityWaysPrivate;
		TArray<FDreamCitySweepPoint> Out;
		const FDreamCityNetwork& Network = City.Network;
		const FObstacles Obstacles(City);
		const double Step = FMath::Max(Spacing, 100.0);
		for (const FDreamCityBlock& Block : City.Blocks)
		{
			const FString BlockText = Block.Id.ToString();
			// Its sides, then the dead ends inside it, either side of each.
			TArray<TPair<int32, bool>> Sides;
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				Sides.Emplace(Side.SubEdge, Side.bRight);
			}
			for (const int32 Spike : Block.Spikes)
			{
				Sides.Emplace(Spike, true);
				Sides.Emplace(Spike, false);
			}
			for (const TPair<int32, bool>& Side : Sides)
			{
				if (!Network.SubEdges.IsValidIndex(Side.Key))
				{
					continue;
				}
				const FDreamCitySubEdge& Road = Network.SubEdges[Side.Key];
				const bool bStreet = !Network.ParentEdges.IsValidIndex(Road.ParentIndex) || Network.ParentEdges[Road.ParentIndex].Kind == EDreamCityRoadKind::Road;
				if (!bStreet || Road.Layer != 0 || Road.Points.Num() < 2 || Road.Width <= 0.0)
				{
					continue;
				}
				const FDreamCityBakedRoadClass* Class = City.FindRoadClass(Road.Class);
				const bool bMain = Class && Class->Rank >= MainRank;
				const FName* RoadRegion = City.RoadRegions.Find(Road.Id);
				const FName Region = RoadRegion && !RoadRegion->IsNone() ? *RoadRegion : Block.Region;
				const double Length = LengthOf(Road.Points);
				const double From = NodeReach(Network, Road.StartNode);
				const double To = Length - NodeReach(Network, Road.EndNode);
				const double Sign = Side.Value ? 1.0 : -1.0;
				const double Median = FMath::Max(0.0, Road.Median >= 0.0 ? Road.Median : (Class ? Class->Median : 0.0));
				const double HalfLane = FMath::Max(0.0, (Road.Width - Median) * 0.25);

				// Strips of the street on the block's side: its sidewalk, its half of the carriageway; a way with no sidewalk, its middle.
				struct FStrip
				{
					double Across;
					double HalfWidth;
					bool bCarriageway;
				};
				TArray<FStrip, TInlineAllocator<2>> Strips;
				if (Road.Sidewalk > 0.0)
				{
					Strips.Add({ Sign * (Road.Width * 0.5 + Road.Sidewalk * 0.5), Road.Sidewalk * 0.5, false });
					Strips.Add({ Sign * (Median * 0.5 + HalfLane), HalfLane, true });
				}
				else if (Side.Value)
				{
					// Down the middle, once: with the block on its right.
					Strips.Add({ 0.0, Road.Width * 0.5, false });
				}
				for (const FStrip& Strip : Strips)
				{
					Along(Road.Points, Strip.Across, From, To, Step, [&](const FVector& At, const FVector& Direction)
					{
						FDreamCitySweepPoint& Point = Out.AddDefaulted_GetRef();
						Point.Location = At;
						Point.Along = Direction;
						Point.Block = BlockText;
						Point.BlockId = Block.Id;
						Point.Road = Road.Id;
						Point.Region = Region;
						Point.bCarriageway = Strip.bCarriageway;
						Point.bMainRoad = bMain;
						// The carriageway's lamps and trees stand on the sidewalk, past its kerb.
						const double Clear = Strip.bCarriageway ? Strip.HalfWidth : Obstacles.Nearest(FVector2D(At), Strip.HalfWidth);
						Point.Clearance = static_cast<float>(Clear);
						Point.bLarge = Clear >= LargeClear && Headroom(Walks, At, LargeHeadroom) >= LargeHeadroom;
					});
				}
			}
		}
		return Out;
	}
}
