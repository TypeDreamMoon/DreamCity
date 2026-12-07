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

	/** The longest way over a road away from its crossings, cm; and the most its ends may differ in height. */
	constexpr double JaywalkReach = 6000.0;
	constexpr double JaywalkRise = 150.0;

	/** A way over a road steps off a kerb this far from its edge and onto the road this far beyond it, cm. */
	constexpr double KerbStep = 20.0;

	/** The nearest point of a polyline to Point: how far along it, and how far from it. */
	double NearestOn(const TArray<FVector>& Points, const TArray<double>& Distances, const FVector& Point, double* OutGap)
	{
		double Along = 0.0;
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector Span = Points[Index + 1] - Points[Index];
			const double Squared = Span.SizeSquared();
			const double T = Squared > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Point - Points[Index], Span) / Squared, 0.0, 1.0) : 0.0;
			const double Gap = FVector::Dist(Point, Points[Index] + Span * T);
			if (Gap < Best)
			{
				Best = Gap;
				Along = FMath::Lerp(Distances[Index], Distances[Index + 1], T);
			}
		}
		if (OutGap)
		{
			*OutGap = Best;
		}
		return Along;
	}

	/** Whether a point is inside a polygon, by the crossings of a ray from it. */
	bool Inside(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Polygon.Num() - 1; Index < Polygon.Num(); Previous = Index++)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** How far a point is from the nearest edge of a polygon. */
	double Clearance(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D A = Polygon[Index];
			const FVector2D Span = Polygon[(Index + 1) % Polygon.Num()] - A;
			const double T = Span.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Point - A, Span) / Span.SizeSquared(), 0.0, 1.0) : 0.0;
			Least = FMath::Min(Least, FVector2D::Distance(Point, A + Span * T));
		}
		return Least;
	}

	/** The point of a polygon furthest from its edges, near enough: its middle where that is well inside, else the best of a
	 *  grid over it. Its clearance. */
	double InsideMost(const TArray<FVector2D>& Polygon, FVector2D& Out)
	{
		FVector2D Middle = FVector2D::ZeroVector;
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Polygon)
		{
			Middle += Point / Polygon.Num();
			Box += Point;
		}
		double Best = Inside(Polygon, Middle) ? Clearance(Polygon, Middle) : -1.0;
		Out = Middle;
		if (Best >= FMath::Min(Box.GetSize().X, Box.GetSize().Y) * 0.35)
		{
			return Best;
		}
		constexpr int32 Steps = 24;
		for (int32 Y = 1; Y < Steps; ++Y)
		{
			for (int32 X = 1; X < Steps; ++X)
			{
				const FVector2D Point = Box.Min + Box.GetSize() * FVector2D(double(X) / Steps, double(Y) / Steps);
				const double Clear = Inside(Polygon, Point) ? Clearance(Polygon, Point) : -1.0;
				if (Clear > Best)
				{
					Best = Clear;
					Out = Point;
				}
			}
		}
		return Best;
	}

	/** Where two segments cross on the ground, how far along the first; false where they do not. */
	bool SegmentsCross(const FVector2D& A0, const FVector2D& A1, const FVector2D& B0, const FVector2D& B1, double& OutAlong)
	{
		const FVector2D R = A1 - A0;
		const FVector2D S = B1 - B0;
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		const FVector2D QP = B0 - A0;
		OutAlong = FVector2D::CrossProduct(QP, S) / Denominator;
		const double Other = FVector2D::CrossProduct(QP, R) / Denominator;
		return OutAlong >= 0.0 && OutAlong <= 1.0 && Other >= 0.0 && Other <= 1.0;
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

TArray<int32> FDreamCityLaneGraph::FindRoute(const int32 From, const int32 To, const TBitArray<>* const Closed) const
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
	TBitArray<> Done(false, Tracks.Num());
	const auto IsClosed = [Closed](const int32 Track) { return Closed && Closed->IsValidIndex(Track) && (*Closed)[Track]; };
	TArray<FOpen> Open;
	Cost[From] = Tracks[From].Length;
	Open.HeapPush({ Cost[From] + Remaining(From), From }, FOpenOrder());
	while (!Open.IsEmpty())
	{
		FOpen Top;
		Open.HeapPop(Top, FOpenOrder());
		if (Done[Top.Item])
		{
			continue;
		}
		Done[Top.Item] = true;
		if (Top.Item == To)
		{
			break;
		}
		for (const int32 Onward : NextOf(Top.Item))
		{
			const double Reached = Cost[Top.Item] + Tracks[Onward].Length;
			if (!Done[Onward] && !IsClosed(Onward) && Reached < Cost[Onward])
			{
				Cost[Onward] = Reached;
				Came[Onward] = Top.Item;
				Open.HeapPush({ Reached + Remaining(Onward), Onward }, FOpenOrder());
			}
		}
	}
	if (!Done[To])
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

FDreamCityWalkGraph::FDreamCityWalkGraph(const FDreamCityTraffic& Traffic, const TConstArrayView<FVector> Barriers, const TConstArrayView<FDreamCityOpenLot> OpenGround)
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
		Edge.Moving = Walkway.Moving;
		bMoving |= Walkway.Moving != 0.0f || Walkway.Kind == EDreamCityWalkwayKind::Lift;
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
	AddOpenGround(OpenGround, Lists);
	Flatten(Lists, Around, FirstAround);
	AddJaywalks(Traffic, Barriers);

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

	// A lift's shaft is nobody's nearest way: it is stepped into at its door, off the sidewalk.
	for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
	{
		if (Edges[Edge].Start != INDEX_NONE && Edges[Edge].Kind != EDreamCityWalkwayKind::Lift)
		{
			Index.Add(Edge, Edges[Edge].Points, Edges[Edge].Distances);
		}
	}
}

void FDreamCityWalkGraph::AddJaywalks(const FDreamCityTraffic& Traffic, const TConstArrayView<FVector> Barriers)
{
	using namespace DreamCityLaneGraphPrivate;
	const int32 NumWalkways = Traffic.Walkways.Num();
	// The barriers by the cell of the ground they stand in, BarrierReach across.
	TMap<FIntPoint, TArray<FVector2D>> BarrierCells;
	const auto CellOf = [](const FVector2D& At) { return FIntPoint(FMath::FloorToInt32(At.X / BarrierReach), FMath::FloorToInt32(At.Y / BarrierReach)); };
	for (const FVector& Barrier : Barriers)
	{
		BarrierCells.FindOrAdd(CellOf(FVector2D(Barrier))).Add(FVector2D(Barrier));
	}
	// Whether a way's line passes within reach of one.
	const auto Barred = [&](const TArray<FVector>& Points)
	{
		for (int32 Point = 0; !BarrierCells.IsEmpty() && Point + 1 < Points.Num(); ++Point)
		{
			const FVector2D A(Points[Point]);
			const FVector2D B(Points[Point + 1]);
			const FIntPoint Low = CellOf(FVector2D(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y)) - FVector2D(BarrierReach));
			const FIntPoint High = CellOf(FVector2D(FMath::Max(A.X, B.X), FMath::Max(A.Y, B.Y)) + FVector2D(BarrierReach));
			for (int32 Y = Low.Y; Y <= High.Y; ++Y)
			{
				for (int32 X = Low.X; X <= High.X; ++X)
				{
					for (const FVector2D& Barrier : BarrierCells.FindRef(FIntPoint(X, Y)))
					{
						const FVector2D Span = B - A;
						const double T = Span.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Barrier - A, Span) / Span.SizeSquared(), 0.0, 1.0) : 0.0;
						if (FVector2D::Distance(Barrier, A + Span * T) < BarrierReach)
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	};
	// The roads with lanes, and the two sidewalks of each.
	TMap<FDreamCityId, TArray<int32>> LanesOf;
	for (int32 Lane = 0; Lane < Traffic.Lanes.Num(); ++Lane)
	{
		if (Traffic.Lanes[Lane].Points.Num() >= 2)
		{
			LanesOf.FindOrAdd(Traffic.Lanes[Lane].SubEdge).Add(Lane);
		}
	}
	TMap<FDreamCityId, TArray<int32>> SidewalksOf;
	for (int32 Edge = 0; Edge < NumWalkways; ++Edge)
	{
		if (Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Start != INDEX_NONE && LanesOf.Contains(Traffic.Walkways[Edge].SubEdge))
		{
			SidewalksOf.FindOrAdd(Traffic.Walkways[Edge].SubEdge).Add(Edge);
		}
	}
	TArray<TArray<int32>> Lists;
	Lists.SetNum(NumWalkways);
	// Road by road, in the order of their first sidewalks: the same ways every time.
	for (int32 Near = 0; Near < NumWalkways; ++Near)
	{
		const TArray<int32>* Pair = Edges[Near].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Near].Start != INDEX_NONE
			? SidewalksOf.Find(Traffic.Walkways[Near].SubEdge) : nullptr;
		if (!Pair || Pair->Num() != 2 || (*Pair)[0] != Near)
		{
			continue;
		}
		const int32 Far = (*Pair)[1];
		const double NearLength = Edges[Near].Length;
		const double FarLength = Edges[Far].Length;
		if (NearLength < 2.0 * JaywalkFromEnd || FarLength < 2.0 * JaywalkFromEnd)
		{
			continue;
		}
		const TArray<int32>& Lanes = LanesOf[Traffic.Walkways[Near].SubEdge];
		const int32 Count = FMath::FloorToInt32((NearLength - 2.0 * JaywalkFromEnd) / JaywalkSpacing) + 1;
		for (int32 Station = 0; Station < Count; ++Station)
		{
			const double FromDistance = Count > 1 ? FMath::Lerp(JaywalkFromEnd, NearLength - JaywalkFromEnd, double(Station) / (Count - 1)) : NearLength * 0.5;
			FVector Along;
			const FVector From = PointAt(Near, FromDistance, &Along);
			const double ToDistance = NearestAlong(Far, From);
			if (ToDistance < JaywalkFromEnd || ToDistance > FarLength - JaywalkFromEnd)
			{
				continue;
			}
			const FVector To = PointAt(Far, ToDistance);
			const FVector Over = To - From;
			const FVector Across = Over.GetSafeNormal2D();
			// Straight over the road, not along it.
			if (Over.Size2D() > JaywalkReach || FMath::Abs(Over.Z) > JaywalkRise || FMath::Abs(FVector::DotProduct(Across, Along.GetSafeNormal2D())) > 0.5)
			{
				continue;
			}
			// Off the kerb at the near sidewalk's edge, over the road at its height, up onto the far one at its edge.
			const double NearKerb = Edges[Near].Width * 0.5;
			const double FarKerb = Over.Size2D() - Edges[Far].Width * 0.5;
			if (FarKerb - NearKerb < 2.0 * KerbStep + 100.0)
			{
				continue;
			}
			const FVector Middle = From + Across * (NearKerb + FarKerb) * 0.5;
			double RoadZ = (From.Z + To.Z) * 0.5;
			double Nearest = TNumericLimits<double>::Max();
			for (const int32 Lane : Lanes)
			{
				const TArray<FVector>& Points = Traffic.Lanes[Lane].Points;
				for (int32 Point = 0; Point + 1 < Points.Num(); ++Point)
				{
					const FVector2D A(Points[Point]);
					const FVector2D Span = FVector2D(Points[Point + 1]) - A;
					const double T = Span.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(FVector2D(Middle) - A, Span) / Span.SizeSquared(), 0.0, 1.0) : 0.0;
					const double Gap = FVector2D::Distance(FVector2D(Middle), A + Span * T);
					if (Gap < Nearest)
					{
						Nearest = Gap;
						RoadZ = FMath::Lerp(Points[Point].Z, Points[Point + 1].Z, T);
					}
				}
			}
			const auto OnRoad = [&](const double Out) { return FVector(FVector2D(From + Across * Out), RoadZ); };
			TArray<FVector> Points = { From, From + Across * (NearKerb - KerbStep), OnRoad(NearKerb + KerbStep), OnRoad(FarKerb - KerbStep),
				FVector(FVector2D(From + Across * (FarKerb + KerbStep)), To.Z), To };
			if (Barred(Points))
			{
				continue;
			}
			FDreamCityWalkEdge& Edge = Edges.AddDefaulted_GetRef();
			Edge.Kind = EDreamCityWalkwayKind::Jaywalk;
			Edge.Width = JaywalkWidth;
			Edge.Points = MoveTemp(Points);
			Edge.Distances = DistancesAlong(Edge.Points);
			Edge.Length = Edge.Distances.Last();
			FDreamCityJaywalk& Way = Jaywalks.AddDefaulted_GetRef();
			Way.Edge = Edges.Num() - 1;
			Way.From = Near;
			Way.FromDistance = FromDistance;
			Way.To = Far;
			Way.ToDistance = ToDistance;
			Lists[Near].Add(Jaywalks.Num() - 1);
			Lists[Far].Add(Jaywalks.Num() - 1);
		}
	}
	FirstFrom.Reset(NumWalkways + 1);
	FromSidewalk.Reset();
	for (int32 Edge = 0; Edge < NumWalkways; ++Edge)
	{
		Lists[Edge].StableSort([&](const int32 A, const int32 B) { return Jaywalks[A].DistanceOn(Edge) < Jaywalks[B].DistanceOn(Edge); });
		FirstFrom.Add(FromSidewalk.Num());
		FromSidewalk.Append(Lists[Edge]);
	}
	FirstFrom.Add(FromSidewalk.Num());
}

void FDreamCityWalkGraph::AddOpenGround(const TConstArrayView<FDreamCityOpenLot> OpenGround, TArray<TArray<int32>>& Lists)
{
	using namespace DreamCityLaneGraphPrivate;
	if (OpenGround.IsEmpty())
	{
		return;
	}
	// The walk nodes of the sidewalks and corners, by the cell of the ground they stand in, OpenGateReach across.
	const auto CellOf = [](const FVector2D& At) { return FIntPoint(FMath::FloorToInt32(At.X / OpenGateReach), FMath::FloorToInt32(At.Y / OpenGateReach)); };
	TMap<FIntPoint, TArray<int32>> NodeCells;
	for (int32 Node = 0; Node < Lists.Num(); ++Node)
	{
		const bool bStreet = Lists[Node].ContainsByPredicate([this](const int32 Edge)
		{
			return Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk || Edges[Edge].Kind == EDreamCityWalkwayKind::Corner;
		});
		if (bStreet)
		{
			NodeCells.FindOrAdd(CellOf(FVector2D(Nodes[Node]))).Add(Node);
		}
	}
	for (const FDreamCityOpenLot& Ground : OpenGround)
	{
		const TArray<FVector2D>& Polygon = Ground.Polygon;
		const int32 Count = Polygon.Num();
		FVector2D Middle;
		if (Count < 3 || InsideMost(Polygon, Middle) < OpenInset)
		{
			continue;
		}
		// Its corners -- where its outline turns -- and the walk node nearest each, within reach; once each.
		TArray<int32> Gates;
		for (int32 Corner = 0; Corner < Count; ++Corner)
		{
			const FVector2D In = (Polygon[Corner] - Polygon[(Corner + Count - 1) % Count]).GetSafeNormal();
			const FVector2D Out = (Polygon[(Corner + 1) % Count] - Polygon[Corner]).GetSafeNormal();
			if (FVector2D::DotProduct(In, Out) > FMath::Cos(FMath::DegreesToRadians(20.0)))
			{
				continue;
			}
			const FIntPoint Cell = CellOf(Polygon[Corner]);
			int32 Nearest = INDEX_NONE;
			double Least = OpenGateReach;
			for (int32 Y = Cell.Y - 1; Y <= Cell.Y + 1; ++Y)
			{
				for (int32 X = Cell.X - 1; X <= Cell.X + 1; ++X)
				{
					for (const int32 Node : NodeCells.FindRef(FIntPoint(X, Y)))
					{
						const double Gap = FVector2D::Distance(FVector2D(Nodes[Node]), Polygon[Corner]);
						if (Gap < Least || (Gap == Least && Node < Nearest))
						{
							Least = Gap;
							Nearest = Node;
						}
					}
				}
			}
			if (Nearest != INDEX_NONE)
			{
				Gates.AddUnique(Nearest);
			}
		}
		// From each gate straight to the middle, where that crosses the outline once: in at the crossing, over its ground.
		struct FWay
		{
			int32 Gate = INDEX_NONE;
			FVector2D Entered;
		};
		TArray<FWay> Ways;
		for (const int32 Gate : Gates)
		{
			const FVector2D From(Nodes[Gate]);
			int32 Crossings = 0;
			double Along = 0.0;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				double At = 0.0;
				if (SegmentsCross(From, Middle, Polygon[Edge], Polygon[(Edge + 1) % Count], At))
				{
					++Crossings;
					Along = At;
				}
			}
			if (Crossings <= 1)
			{
				Ways.Add({ Gate, Crossings == 1 ? FMath::Lerp(From, Middle, Along) : From });
			}
		}
		if (Ways.IsEmpty())
		{
			continue;
		}
		const int32 Hub = Nodes.Add(FVector(Middle, Ground.Z));
		Lists.AddDefaulted();
		for (const FWay& Way : Ways)
		{
			FDreamCityWalkEdge& Edge = Edges.AddDefaulted_GetRef();
			Edge.Kind = EDreamCityWalkwayKind::Open;
			Edge.Width = OpenWidth;
			Edge.Start = Way.Gate;
			Edge.End = Hub;
			Edge.Points = { Nodes[Way.Gate] };
			if (FVector2D::Distance(Way.Entered, FVector2D(Nodes[Way.Gate])) > 1.0)
			{
				Edge.Points.Add(FVector(Way.Entered, Ground.Z));
			}
			Edge.Points.Add(Nodes[Hub]);
			Edge.Distances = DistancesAlong(Edge.Points);
			Edge.Length = Edge.Distances.Last();
			Lists[Way.Gate].Add(Edges.Num() - 1);
			Lists[Hub].Add(Edges.Num() - 1);
		}
	}
}

TConstArrayView<int32> FDreamCityWalkGraph::JaywalksFrom(const int32 Edge) const
{
	return Edge >= 0 && Edge + 1 < FirstFrom.Num() ? TConstArrayView<int32>(FromSidewalk.GetData() + FirstFrom[Edge], FirstFrom[Edge + 1] - FirstFrom[Edge]) : TConstArrayView<int32>();
}

const FDreamCityJaywalk* FDreamCityWalkGraph::JaywalkOf(const int32 Edge) const
{
	// After the walkways, in their order.
	const int32 Which = Jaywalks.IsEmpty() ? INDEX_NONE : Edge - Jaywalks[0].Edge;
	return Jaywalks.IsValidIndex(Which) ? &Jaywalks[Which] : nullptr;
}

double FDreamCityWalkGraph::NearestAlong(const int32 Edge, const FVector& Point, double* OutGap) const
{
	return DreamCityLaneGraphPrivate::NearestOn(Edges[Edge].Points, Edges[Edge].Distances, Point, OutGap);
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

namespace DreamCityLaneGraphPrivate
{
	/** The ends of a line across the ways, Width wide through Location, square to Across. */
	void LineAcross(const FVector& Location, const FVector& Across, const double Width, FVector2D& OutA, FVector2D& OutB)
	{
		const FVector2D Outward = FVector2D(Across).GetSafeNormal();
		const FVector2D Along = Outward.IsNearlyZero() ? FVector2D(0.0, 1.0) : FVector2D(-Outward.Y, Outward.X);
		OutA = FVector2D(Location) - Along * (Width * 0.5);
		OutB = FVector2D(Location) + Along * (Width * 0.5);
	}

	/** How far along a polyline it first crosses the line from A to B, between MinZ and MaxZ; under 0 where it does not. */
	double FirstAcross(const TArray<FVector>& Points, const TArray<double>& Distances, const FVector2D& A, const FVector2D& B, const double MinZ, const double MaxZ)
	{
		for (int32 Point = 0; Point + 1 < Points.Num(); ++Point)
		{
			const FVector& P = Points[Point];
			const FVector& Q = Points[Point + 1];
			if (FMath::Max(P.Z, Q.Z) < MinZ || FMath::Min(P.Z, Q.Z) > MaxZ)
			{
				continue;
			}
			// Where the segment meets the line, as a share of each.
			const FVector2D R = FVector2D(Q) - FVector2D(P);
			const FVector2D S = B - A;
			const double Denominator = FVector2D::CrossProduct(R, S);
			if (FMath::IsNearlyZero(Denominator))
			{
				continue;
			}
			const FVector2D PA = A - FVector2D(P);
			const double T = FVector2D::CrossProduct(PA, S) / Denominator;
			const double U = FVector2D::CrossProduct(PA, R) / Denominator;
			if (T < 0.0 || T > 1.0 || U < 0.0 || U > 1.0)
			{
				continue;
			}
			const double From = Distances.IsValidIndex(Point) ? Distances[Point] : 0.0;
			const double To = Distances.IsValidIndex(Point + 1) ? Distances[Point + 1] : From;
			return From + (To - From) * T;
		}
		return -1.0;
	}
}

TArray<int32> FDreamCityLaneGraph::TracksAcross(const FVector& Location, const FVector& Across, const double Width, const double MinZ, const double MaxZ) const
{
	using namespace DreamCityLaneGraphPrivate;
	FVector2D A;
	FVector2D B;
	LineAcross(Location, Across, Width, A, B);
	TArray<int32> Out;
	for (const int32 Track : TracksNear(Location, Width * 0.5 + 100.0))
	{
		if (Tracks.IsValidIndex(Track) && FirstAcross(Tracks[Track].Points, Tracks[Track].Distances, A, B, MinZ, MaxZ) >= 0.0)
		{
			Out.Add(Track);
		}
	}
	Out.Sort();
	return Out;
}

TArray<FDreamCityShutEdge> FDreamCityWalkGraph::EdgesAcross(const FVector& Location, const FVector& Across, const double Width, const double MinZ,
	const double MaxZ) const
{
	using namespace DreamCityLaneGraphPrivate;
	FVector2D A;
	FVector2D B;
	LineAcross(Location, Across, Width, A, B);
	TSet<int32> Candidates;
	Candidates.Append(EdgesNear(Location, Width * 0.5 + 100.0));
	for (const FDreamCityJaywalk& Jaywalk : Jaywalks)
	{
		Candidates.Add(Jaywalk.Edge);
	}
	TArray<FDreamCityShutEdge> Out;
	for (const int32 Edge : Candidates)
	{
		if (!Edges.IsValidIndex(Edge) || Edges[Edge].Kind == EDreamCityWalkwayKind::Lift)
		{
			continue;
		}
		const FDreamCityWalkEdge& Of = Edges[Edge];
		if (const double At = FirstAcross(Of.Points, Of.Distances, A, B, MinZ, MaxZ); At >= 0.0)
		{
			Out.Add({ Edge, At });
		}
	}
	Out.Sort([](const FDreamCityShutEdge& X, const FDreamCityShutEdge& Y) { return X.Edge < Y.Edge; });
	return Out;
}

TArray<int32> FDreamCityWalkGraph::FindRoute(const int32 From, const int32 To, const TBitArray<>* const Shut) const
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
	// What is left guessed no dearer than it could be: all of it ridden, where there are escalators.
	const double Guess = bMoving ? EscalatorCost : 1.0;
	Open.HeapPush({ Guess * FVector::Dist(Nodes[From], Nodes[To]), From }, FOpenOrder());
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
			// An escalator only the way it moves, and taken before the stairs beside it; none shut.
			if (!Edges[Edge].LeavesFrom(Top.Item) || IsShut(Shut, Edge))
			{
				continue;
			}
			const int32 Other = OtherEnd(Edge, Top.Item);
			const double Reached = Cost[Top.Item] + Edges[Edge].Length * (Edges[Edge].IsRidden() ? EscalatorCost : 1.0)
				+ (Edges[Edge].Kind == EDreamCityWalkwayKind::Lift ? LiftWait : 0.0);
			if (!Closed[Other] && Reached < Cost[Other])
			{
				Cost[Other] = Reached;
				CameBy[Other] = Edge;
				Open.HeapPush({ Reached + Guess * FVector::Dist(Nodes[Other], Nodes[To]), Other }, FOpenOrder());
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
