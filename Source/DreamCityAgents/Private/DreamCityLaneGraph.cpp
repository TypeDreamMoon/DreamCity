// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLaneGraph.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"

namespace DreamCityLaneGraphPrivate
{
	/** How far along a polyline each of its points is. */
	TArray<double> DistancesAlong(const TArray<FVector>& Points)
	{
		TArray<double> Out;
		Out.Reserve(Points.Num());
		double Walked = 0;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (Index > 0)
			{
				Walked += FVector::Dist(Points[Index - 1], Points[Index]);
			}
			Out.Add(Walked);
		}
		return Out;
	}

	/** The point Distance along a polyline, held to its ends, and the way it runs there. */
	FVector PointAlong(const TArray<FVector>& Points, const TArray<double>& Distances, const double Distance, FVector* OutDirection)
	{
		if (Points.IsEmpty())
		{
			if (OutDirection)
			{
				*OutDirection = FVector::ForwardVector;
			}
			return FVector::ZeroVector;
		}
		if (Points.Num() == 1)
		{
			if (OutDirection)
			{
				*OutDirection = FVector::ForwardVector;
			}
			return Points[0];
		}
		// The segment the distance falls in: the last point at or before it, held to the last segment.
		const int32 Segment = FMath::Clamp(int32(Algo::UpperBound(Distances, Distance)) - 1, 0, Points.Num() - 2);
		const double From = Distances[Segment];
		const double Span = Distances[Segment + 1] - From;
		const double T = Span > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp((Distance - From) / Span, 0.0, 1.0) : 0.0;
		if (OutDirection)
		{
			*OutDirection = (Points[Segment + 1] - Points[Segment]).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
		}
		return FMath::Lerp(Points[Segment], Points[Segment + 1], T);
	}

	/** Lists of neighbours, flattened: Out[First[I] .. First[I + 1]) are I's, ascending. */
	void Flatten(TArray<TArray<int32>>& Lists, TArray<int32>& Out, TArray<int32>& First)
	{
		First.Reset(Lists.Num() + 1);
		Out.Reset();
		for (TArray<int32>& List : Lists)
		{
			List.Sort();
			First.Add(Out.Num());
			Out.Append(List);
		}
		First.Add(Out.Num());
	}

	/** An entry of a search's open list: what reaching it costs at best, and which. Ties go to the smaller. */
	struct FOpen
	{
		double Estimate = 0;
		int32 Item = INDEX_NONE;
	};

	struct FOpenOrder
	{
		bool operator()(const FOpen& A, const FOpen& B) const
		{
			return A.Estimate != B.Estimate ? A.Estimate < B.Estimate : A.Item < B.Item;
		}
	};
}

FDreamCityLaneGraph::FDreamCityLaneGraph(const FDreamCityTraffic& Traffic)
{
	using namespace DreamCityLaneGraphPrivate;
	LaneCount = Traffic.Lanes.Num();
	Tracks.Reserve(LaneCount + Traffic.Movements.Num());
	TArray<TArray<int32>> Nexts;
	Nexts.SetNum(LaneCount + Traffic.Movements.Num());

	for (int32 LaneIndex = 0; LaneIndex < LaneCount; ++LaneIndex)
	{
		const FDreamCityLane& Lane = Traffic.Lanes[LaneIndex];
		FDreamCityTrack& Track = Tracks.AddDefaulted_GetRef();
		Track.Lane = LaneIndex;
		Track.Points = Lane.Points;
		Track.Distances = DistancesAlong(Track.Points);
		Track.Length = Track.Distances.IsEmpty() ? 0.0 : Track.Distances.Last();
		Track.Width = Lane.Width;
		Track.Layer = Lane.Layer;
		Track.StopAt = Lane.StopBack >= 0.0f ? FMath::Max(0.0, Track.Length - Lane.StopBack) : -1.0;
		Track.Node = Lane.ToNode;
		Track.FromNode = Lane.FromNode;
		Track.Left = Lane.Left;
		Track.Right = Lane.Right;
		Track.bEnters = Lane.bFromBoundary;
		Track.bLeaves = Lane.bToBoundary && Lane.NumMovements == 0;
		Track.bBus = Lane.bBus;
		for (int32 Movement = Lane.FirstMovement; Movement < Lane.FirstMovement + Lane.NumMovements; ++Movement)
		{
			if (Traffic.Movements.IsValidIndex(Movement))
			{
				Nexts[LaneIndex].Add(LaneCount + Movement);
			}
		}
	}

	for (int32 MovementIndex = 0; MovementIndex < Traffic.Movements.Num(); ++MovementIndex)
	{
		const FDreamCityMovement& Movement = Traffic.Movements[MovementIndex];
		FDreamCityTrack& Track = Tracks.AddDefaulted_GetRef();
		Track.Movement = MovementIndex;
		Track.Node = Movement.Node;
		Track.Turn = Movement.Turn;
		if (Traffic.Lanes.IsValidIndex(Movement.From) && Traffic.Lanes.IsValidIndex(Movement.To))
		{
			const FDreamCityLane& From = Traffic.Lanes[Movement.From];
			const FDreamCityLane& To = Traffic.Lanes[Movement.To];
			// About a point every metre and a half of the way across, as the curve bends.
			const double Chord = From.Points.IsEmpty() || To.Points.IsEmpty() ? 0.0 : FVector::Dist(From.Points.Last(), To.Points[0]);
			const double Reach = Movement.Turn == EDreamCityTurn::UTurn ? 2.5 : 1.3;
			Track.Points = Traffic.PathOf(Movement, FMath::Clamp(FMath::RoundToInt32(Chord * Reach / 150.0) + 1, 5, 33));
			Track.Width = From.Width;
			Track.Layer = From.Layer;
			Nexts[LaneCount + MovementIndex].Add(Movement.To);
		}
		Track.Distances = DistancesAlong(Track.Points);
		Track.Length = Track.Distances.IsEmpty() ? 0.0 : Track.Distances.Last();
	}

	TArray<TArray<int32>> Previouses;
	Previouses.SetNum(Tracks.Num());
	for (int32 Track = 0; Track < Nexts.Num(); ++Track)
	{
		for (const int32 To : Nexts[Track])
		{
			Previouses[To].Add(Track);
		}
	}
	Flatten(Nexts, Next, FirstNext);
	Flatten(Previouses, Previous, FirstPrevious);

	for (int32 Track = 0; Track < Tracks.Num(); ++Track)
	{
		Index.Add(Track, Tracks[Track].Points, Tracks[Track].Distances);
	}
}

TConstArrayView<int32> FDreamCityLaneGraph::NextOf(const int32 Track) const
{
	return TConstArrayView<int32>(Next.GetData() + FirstNext[Track], FirstNext[Track + 1] - FirstNext[Track]);
}

TConstArrayView<int32> FDreamCityLaneGraph::PreviousOf(const int32 Track) const
{
	return TConstArrayView<int32>(Previous.GetData() + FirstPrevious[Track], FirstPrevious[Track + 1] - FirstPrevious[Track]);
}

FVector FDreamCityLaneGraph::PointAt(const int32 Track, const double Distance, FVector* OutDirection) const
{
	return DreamCityLaneGraphPrivate::PointAlong(Tracks[Track].Points, Tracks[Track].Distances, Distance, OutDirection);
}

FDreamCityTrackPoint FDreamCityLaneGraph::FindNearest(const FVector& Point, const double MaxGap, const bool bLanesOnly, const bool bForCars) const
{
	const FDreamCityPolylinePoint Found = Index.FindNearest(Point, MaxGap, [this, bLanesOnly, bForCars](const int32 Track)
	{
		return (!bLanesOnly || Tracks[Track].IsLane()) && !(bForCars && Tracks[Track].bBus);
	});
	FDreamCityTrackPoint Out;
	if (Found.IsValid())
	{
		Out.Track = Found.Polyline;
		Out.Distance = Found.Distance;
		Out.Location = Found.Location;
		Out.Gap = Found.Gap;
	}
	return Out;
}

TArray<int32> FDreamCityLaneGraph::TracksNear(const FVector& Center, const double Radius) const
{
	return Index.Near(Center, Radius);
}

TArray<int32> FDreamCityLaneGraph::FindRoute(const int32 From, const int32 To) const
{
	using namespace DreamCityLaneGraphPrivate;
	if (!Tracks.IsValidIndex(From) || !Tracks.IsValidIndex(To))
	{
		return {};
	}
	if (From == To)
	{
		return { From };
	}
	const auto EndOf = [this](const int32 Track) { return Tracks[Track].Points.IsEmpty() ? FVector::ZeroVector : Tracks[Track].Points.Last(); };
	const FVector Goal = Tracks[To].Points.IsEmpty() ? FVector::ZeroVector : Tracks[To].Points[0];
	// Never more than the way left: as the crow flies from where a track ends to where To starts, and To itself.
	const auto Remaining = [&](const int32 Track) { return Track == To ? 0.0 : FVector::Dist(EndOf(Track), Goal) + Tracks[To].Length; };

	TArray<double> Cost;
	Cost.Init(TNumericLimits<double>::Max(), Tracks.Num());
	TArray<int32> Came;
	Came.Init(INDEX_NONE, Tracks.Num());
	TBitArray<> Closed(false, Tracks.Num());
	TArray<FOpen> Open;
	Cost[From] = Tracks[From].Length;
	Open.HeapPush({ Cost[From] + Remaining(From), From }, FOpenOrder());
	while (!Open.IsEmpty())
	{
		FOpen Top;
		Open.HeapPop(Top, FOpenOrder());
		if (Closed[Top.Item])
		{
			continue;
		}
		Closed[Top.Item] = true;
		if (Top.Item == To)
		{
			break;
		}
		for (const int32 Onward : NextOf(Top.Item))
		{
			const double Reached = Cost[Top.Item] + Tracks[Onward].Length;
			if (!Closed[Onward] && Reached < Cost[Onward])
			{
				Cost[Onward] = Reached;
				Came[Onward] = Top.Item;
				Open.HeapPush({ Reached + Remaining(Onward), Onward }, FOpenOrder());
			}
		}
	}
	if (!Closed[To])
	{
		return {};
	}
	TArray<int32> Route;
	for (int32 Track = To; Track != INDEX_NONE; Track = Came[Track])
	{
		Route.Add(Track);
	}
	Algo::Reverse(Route);
	return Route;
}

FDreamCityWalkGraph::FDreamCityWalkGraph(const FDreamCityTraffic& Traffic)
{
	using namespace DreamCityLaneGraphPrivate;
	Nodes = Traffic.WalkNodes;
	TArray<TArray<int32>> Lists;
	Lists.SetNum(Nodes.Num());
	Edges.Reserve(Traffic.Walkways.Num());
	for (int32 WalkwayIndex = 0; WalkwayIndex < Traffic.Walkways.Num(); ++WalkwayIndex)
	{
		const FDreamCityWalkway& Walkway = Traffic.Walkways[WalkwayIndex];
		FDreamCityWalkEdge& Edge = Edges.AddDefaulted_GetRef();
		Edge.Walkway = WalkwayIndex;
		Edge.Kind = Walkway.Kind;
		Edge.Width = Walkway.Width;
		if (!Nodes.IsValidIndex(Walkway.Start) || !Nodes.IsValidIndex(Walkway.End))
		{
			continue;
		}
		Edge.Start = Walkway.Start;
		Edge.End = Walkway.End;
		Edge.Points = Walkway.Points.Num() >= 2 ? Walkway.Points : TArray<FVector>{ Nodes[Walkway.Start], Nodes[Walkway.End] };
		Edge.Distances = DistancesAlong(Edge.Points);
		Edge.Length = Edge.Distances.Last();
		Lists[Edge.Start].AddUnique(WalkwayIndex);
		Lists[Edge.End].AddUnique(WalkwayIndex);
	}
	Flatten(Lists, Around, FirstAround);

	// The pieces, each numbered by the first node met, in node order.
	Pieces.Init(INDEX_NONE, Nodes.Num());
	for (int32 Seed = 0; Seed < Nodes.Num(); ++Seed)
	{
		if (Pieces[Seed] != INDEX_NONE)
		{
			continue;
		}
		const int32 Piece = PieceCount++;
		TArray<int32> Stack = { Seed };
		Pieces[Seed] = Piece;
		while (!Stack.IsEmpty())
		{
			const int32 Node = Stack.Pop(EAllowShrinking::No);
			for (const int32 Edge : EdgesAt(Node))
			{
				const int32 Other = OtherEnd(Edge, Node);
				if (Pieces[Other] == INDEX_NONE)
				{
					Pieces[Other] = Piece;
					Stack.Add(Other);
				}
			}
		}
	}

	for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
	{
		if (Edges[Edge].Start != INDEX_NONE)
		{
			Index.Add(Edge, Edges[Edge].Points, Edges[Edge].Distances);
		}
	}
}

TConstArrayView<int32> FDreamCityWalkGraph::EdgesAt(const int32 Node) const
{
	return TConstArrayView<int32>(Around.GetData() + FirstAround[Node], FirstAround[Node + 1] - FirstAround[Node]);
}

int32 FDreamCityWalkGraph::OtherEnd(const int32 Edge, const int32 Node) const
{
	return Edges[Edge].Start == Node ? Edges[Edge].End : Edges[Edge].Start;
}

FVector FDreamCityWalkGraph::PointAt(const int32 Edge, const double Distance, FVector* OutDirection) const
{
	return DreamCityLaneGraphPrivate::PointAlong(Edges[Edge].Points, Edges[Edge].Distances, Distance, OutDirection);
}

FDreamCityWalkPoint FDreamCityWalkGraph::FindNearest(const FVector& Point, const double MaxGap) const
{
	const FDreamCityPolylinePoint Found = Index.FindNearest(Point, MaxGap);
	FDreamCityWalkPoint Out;
	if (Found.IsValid())
	{
		Out.Edge = Found.Polyline;
		Out.Distance = Found.Distance;
		Out.Location = Found.Location;
		Out.Gap = Found.Gap;
	}
	return Out;
}

TArray<int32> FDreamCityWalkGraph::EdgesNear(const FVector& Center, const double Radius) const
{
	return Index.Near(Center, Radius);
}

TArray<int32> FDreamCityWalkGraph::FindRoute(const int32 From, const int32 To) const
{
	using namespace DreamCityLaneGraphPrivate;
	if (!Nodes.IsValidIndex(From) || !Nodes.IsValidIndex(To) || From == To || Pieces[From] != Pieces[To])
	{
		return {};
	}
	TArray<double> Cost;
	Cost.Init(TNumericLimits<double>::Max(), Nodes.Num());
	TArray<int32> CameBy;
	CameBy.Init(INDEX_NONE, Nodes.Num());
	TBitArray<> Closed(false, Nodes.Num());
	TArray<FOpen> Open;
	Cost[From] = 0;
	Open.HeapPush({ FVector::Dist(Nodes[From], Nodes[To]), From }, FOpenOrder());
	while (!Open.IsEmpty())
	{
		FOpen Top;
		Open.HeapPop(Top, FOpenOrder());
		if (Closed[Top.Item])
		{
			continue;
		}
		Closed[Top.Item] = true;
		if (Top.Item == To)
		{
			break;
		}
		for (const int32 Edge : EdgesAt(Top.Item))
		{
			const int32 Other = OtherEnd(Edge, Top.Item);
			const double Reached = Cost[Top.Item] + Edges[Edge].Length;
			if (!Closed[Other] && Reached < Cost[Other])
			{
				Cost[Other] = Reached;
				CameBy[Other] = Edge;
				Open.HeapPush({ Reached + FVector::Dist(Nodes[Other], Nodes[To]), Other }, FOpenOrder());
			}
		}
	}
	if (!Closed[To])
	{
		return {};
	}
	TArray<int32> Route;
	for (int32 Node = To; Node != From; Node = OtherEnd(CameBy[Node], Node))
	{
		Route.Add(CameBy[Node]);
	}
	Algo::Reverse(Route);
	return Route;
}
