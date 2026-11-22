// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoadEdits.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "DreamCityFills.h"
#include "DreamCityGeometry.h"
#include "DreamCityPipeline.h"
#include "DreamCityRoadNetwork.h"

namespace DreamCityRoadEditsPrivate
{
	using EState = FDreamCityRoadEditsReport::EState;

	/** Points this near each other are one place, cm. */
	constexpr double SamePlace = 1.0;

	FDreamCityDiagnostic Said(const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FDreamCitySourcePosition& Position, const FString& Message,
		TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = Code;
		Diagnostic.Severity = Severity;
		Diagnostic.Message = Message;
		Diagnostic.Line = Position.Line;
		Diagnostic.Column = Position.Column;
		Diagnostic.Ids = MoveTemp(Ids);
		return Diagnostic;
	}

	FString Metres(const FVector2D& Point)
	{
		return FString::Printf(TEXT("(%.1f m, %.1f m)"), Point.X / 100.0, Point.Y / 100.0);
	}

	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	FVector2D LeftOf(const FVector2D& Way)
	{
		return FVector2D(-Way.Y, Way.X);
	}

	/** Where segments A-B and C-D meet, their ends included; two lying along each other meet where the one begins along the
	 *  other. */
	bool Meet(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, FVector2D& OutPoint)
	{
		constexpr double Eps = 1e-9;
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const FVector2D AC = C - A;
		const double Denominator = Cross(R, S);
		const double LengthR = R.Size();
		if (FMath::Abs(Denominator) <= Eps * FMath::Max(LengthR * S.Size(), 1.0))
		{
			// Parallel: they meet only lying along one line, where their stretches overlap.
			if (LengthR <= Eps || FMath::Abs(Cross(AC, R)) / LengthR > 0.01)
			{
				return false;
			}
			const double LengthSquared = R.SizeSquared();
			const double T0 = FVector2D::DotProduct(C - A, R) / LengthSquared;
			const double T1 = FVector2D::DotProduct(D - A, R) / LengthSquared;
			const double Low = FMath::Max(FMath::Min(T0, T1), 0.0);
			const double High = FMath::Min(FMath::Max(T0, T1), 1.0);
			if (Low > High + Eps)
			{
				return false;
			}
			OutPoint = A + R * Low;
			return true;
		}
		const double T = Cross(AC, S) / Denominator;
		const double U = Cross(AC, R) / Denominator;
		if (T < -Eps || T > 1.0 + Eps || U < -Eps || U > 1.0 + Eps)
		{
			return false;
		}
		OutPoint = A + R * T;
		return true;
	}

	int32 SegmentsOf(const int32 Num, const bool bClosed)
	{
		return Num < 2 ? 0 : bClosed ? Num : Num - 1;
	}

	FBox2D BoxOf(TConstArrayView<FVector2D> Points)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Points)
		{
			Box += Point;
		}
		return Box;
	}

	/** How many places two polylines meet at, a centimetre apart at least. */
	int32 Contacts(TConstArrayView<FVector2D> A, const bool bClosedA, TConstArrayView<FVector2D> B, const bool bClosedB)
	{
		if (!BoxOf(A).ExpandBy(SamePlace).Intersect(BoxOf(B)))
		{
			return 0;
		}
		TArray<FVector2D> Places;
		const int32 SegmentsA = SegmentsOf(A.Num(), bClosedA);
		const int32 SegmentsB = SegmentsOf(B.Num(), bClosedB);
		for (int32 First = 0; First < SegmentsA; ++First)
		{
			const FVector2D& A0 = A[First];
			const FVector2D& A1 = A[(First + 1) % A.Num()];
			for (int32 Second = 0; Second < SegmentsB; ++Second)
			{
				FVector2D At;
				if (Meet(A0, A1, B[Second], B[(Second + 1) % B.Num()], At)
					&& !Places.ContainsByPredicate([&At](const FVector2D& Place) { return Place.Equals(At, SamePlace); }))
				{
					Places.Add(At);
				}
			}
		}
		return Places.Num();
	}

	/** Whether a polyline crosses or touches itself anywhere but where its neighbouring stretches meet. */
	bool CrossesItself(TConstArrayView<FVector2D> Points, const bool bClosed)
	{
		const int32 Num = Points.Num();
		const int32 Segments = SegmentsOf(Num, bClosed);
		for (int32 First = 0; First < Segments; ++First)
		{
			for (int32 Second = First + 2; Second < Segments; ++Second)
			{
				if (bClosed && First == 0 && Second == Segments - 1)
				{
					continue;
				}
				FVector2D At;
				if (Meet(Points[First], Points[(First + 1) % Num], Points[Second], Points[(Second + 1) % Num], At))
				{
					return true;
				}
			}
		}
		return false;
	}

	/** Whether a road a fill laid, bent so, keeps to its block as it did -- meeting its outline, its holes and what it keeps
	 *  clear of where it met them and nowhere else -- meets every other road of the fill where it met it, and nowhere else, and
	 *  does not cross itself. */
	bool Fits(const FDreamCityFillFrame& Frame, const TArray<FDreamCityFillRoad>& Roads, const int32 Index, TConstArrayView<FVector2D> Bent, FString& OutWhy)
	{
		const FDreamCityFillRoad& Road = Roads[Index];
		const auto Same = [&Road, Bent](TConstArrayView<FVector2D> Other, const bool bOtherClosed, int32& OutBefore, int32& OutAfter)
		{
			OutBefore = Contacts(Road.Points, Road.bClosed, Other, bOtherClosed);
			OutAfter = Contacts(Bent, Road.bClosed, Other, bOtherClosed);
			return OutBefore == OutAfter;
		};
		int32 Before = 0;
		int32 After = 0;
		if (!Same(Frame.Polygon, true, Before, After))
		{
			OutWhy = TEXT("it would leave its block");
			return false;
		}
		for (const TArray<FVector2D>& Hole : Frame.Holes)
		{
			if (!Same(Hole, true, Before, After))
			{
				OutWhy = TEXT("it would run into a hole of its block");
				return false;
			}
		}
		for (const FDreamCityFillObstacle& Obstacle : Frame.Obstacles)
		{
			if (!Same(Obstacle.Ring, true, Before, After))
			{
				OutWhy = TEXT("it would run onto ground its fill keeps clear of");
				return false;
			}
		}
		for (int32 Other = 0; Other < Roads.Num(); ++Other)
		{
			if (Other != Index && !Same(Roads[Other].Points, Roads[Other].bClosed, Before, After))
			{
				OutWhy = After > Before ? FString::Printf(TEXT("it would cross road %s"), *Roads[Other].ParentEdge.ToString())
					: FString::Printf(TEXT("it would no longer meet road %s"), *Roads[Other].ParentEdge.ToString());
				return false;
			}
		}
		if (CrossesItself(Bent, Road.bClosed))
		{
			OutWhy = TEXT("it would cross itself");
			return false;
		}
		return true;
	}

	/** How far along a road from its first point each place it meets another of its block's roads lies, in order, a
	 *  centimetre apart at least. */
	TArray<double> MeetingsAlong(const TArray<FDreamCityFillRoad>& Roads, const int32 Index)
	{
		const FDreamCityFillRoad& Road = Roads[Index];
		const int32 Num = Road.Points.Num();
		const int32 Segments = SegmentsOf(Num, Road.bClosed);
		TArray<double> Out;
		double Walked = 0;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const FVector2D& From = Road.Points[Segment];
			const FVector2D& To = Road.Points[(Segment + 1) % Num];
			const double Span = FVector2D::Distance(From, To);
			const FBox2D Box = FBox2D(ForceInit) + From + To;
			for (int32 Other = 0; Other < Roads.Num(); ++Other)
			{
				const TArray<FVector2D>& Line = Roads[Other].Points;
				if (Other == Index || !Box.ExpandBy(SamePlace).Intersect(BoxOf(Line)))
				{
					continue;
				}
				const int32 OtherSegments = SegmentsOf(Line.Num(), Roads[Other].bClosed);
				for (int32 Each = 0; Each < OtherSegments; ++Each)
				{
					FVector2D At;
					if (Meet(From, To, Line[Each], Line[(Each + 1) % Line.Num()], At))
					{
						Out.Add(Walked + (Span > 0 ? FVector2D::Distance(From, At) : 0.0));
					}
				}
			}
			Walked += Span;
		}
		Out.Sort();
		TArray<double> Apart;
		for (const double Along : Out)
		{
			if (Apart.IsEmpty() || Along - Apart.Last() >= SamePlace)
			{
				Apart.Add(Along);
			}
		}
		return Apart;
	}

	/** The bends of an edit, and where the road meets another either side of each, held where they are: a bend moves its road
	 *  only between the roads it meets either side of it. */
	TArray<FDreamCityRoadBend> Pinned(const TArray<FDreamCityFillRoad>& Roads, const int32 Index, TConstArrayView<FDreamCityRoadBend> Bends)
	{
		const TArray<double> Meetings = MeetingsAlong(Roads, Index);
		double Length = 0;
		const TArray<FVector2D>& Points = Roads[Index].Points;
		for (int32 Point = 1; Point < Points.Num(); ++Point)
		{
			Length += FVector2D::Distance(Points[Point - 1], Points[Point]);
		}
		TArray<FDreamCityRoadBend> Out(Bends.GetData(), Bends.Num());
		const auto Pin = [&Out, Length, &Roads, Index](const double Along)
		{
			// The road's ends are its junctions' to move; a bend there already holds it.
			if (Roads[Index].bClosed || Along < DreamCity::RoadEdits::LeastFromEnd || Along > Length - DreamCity::RoadEdits::LeastFromEnd
				|| Out.ContainsByPredicate([Along](const FDreamCityRoadBend& Each) { return FMath::Abs(Each.Along - Along) < SamePlace; }))
			{
				return;
			}
			Out.Add({ Along, 0.0 });
		};
		for (const FDreamCityRoadBend& Bend : Bends)
		{
			const int32 After = Algo::UpperBound(Meetings, Bend.Along + SamePlace);
			const int32 Before = Algo::LowerBound(Meetings, Bend.Along - SamePlace) - 1;
			if (Meetings.IsValidIndex(Before))
			{
				Pin(Meetings[Before]);
			}
			if (Meetings.IsValidIndex(After))
			{
				Pin(Meetings[After]);
			}
		}
		return Out;
	}

	/** Of a block's roads, the one an edit whose road is gone follows: of its fill, no edit's own, running within FollowNear
	 *  of where its road's middle stood and within FollowTurn of the way it ran, the nearest. */
	int32 FollowRoad(const FDreamCityRoadEdits& Edits, const FDreamCityRoadEdit& Edit, const TArray<FDreamCityFillRoad>& Roads, const TSet<FDreamCityId>& Named,
		const TSet<FDreamCityId>& Taken)
	{
		const FVector2D Way(FMath::Cos(Edit.Heading), FMath::Sin(Edit.Heading));
		const double LeastAlong = FMath::Cos(Edits.FollowTurn);
		int32 Best = INDEX_NONE;
		double BestDistance = Edits.FollowNear;
		for (int32 Index = 0; Index < Roads.Num(); ++Index)
		{
			const FDreamCityFillRoad& Road = Roads[Index];
			if (Road.bDrawn || Road.Points.Num() < 2 || Named.Contains(Road.ParentEdge) || Taken.Contains(Road.ParentEdge))
			{
				continue;
			}
			const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Edit.Near, Road.Points, Road.bClosed);
			if (Hit.Segment == INDEX_NONE || Hit.Distance > BestDistance || (Best != INDEX_NONE && Hit.Distance == BestDistance))
			{
				continue;
			}
			const FVector2D Runs = (Road.Points[(Hit.Segment + 1) % Road.Points.Num()] - Road.Points[Hit.Segment]).GetSafeNormal();
			if (FVector2D::DotProduct(Runs, Way) < LeastAlong)
			{
				continue;
			}
			Best = Index;
			BestDistance = Hit.Distance;
		}
		return Best;
	}

	/** Where each point of a polyline lies along it, a share of its length: 0 at its first, 1 at its last. */
	TArray<double> SharesAlong(const TArray<FVector>& Points)
	{
		TArray<double> Out;
		Out.Reserve(Points.Num());
		double Walked = 0;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (Index > 0)
			{
				Walked += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
			}
			Out.Add(Walked);
		}
		for (int32 Index = 0; Index < Out.Num(); ++Index)
		{
			Out[Index] = Walked > 0 ? Out[Index] / Walked : Out.Num() > 1 ? static_cast<double>(Index) / (Out.Num() - 1) : 0.0;
		}
		return Out;
	}

	double Length2D(const TArray<FVector>& Points)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
		}
		return Sum;
	}

	FBox2D BoxOf(const TArray<FVector>& Points)
	{
		FBox2D Box(ForceInit);
		for (const FVector& Point : Points)
		{
			Box += FVector2D(Point);
		}
		return Box;
	}

	/** A road drawn by hand, the boundary, a shore or a wall: what an edit never moves. */
	bool IsHand(const FDreamCityNetwork& Network, const FDreamCitySubEdge& Edge)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
		return Parent.Source.IsValid() || Parent.Kind != EDreamCityRoadKind::Road;
	}

	/**
	 * Moves a node by By, as MoveJunctions says: the roads a fill laid at it following, by the share of the move each point
	 * of them takes -- as it lay along its road when the network was fused (Shares, made the first time a road is moved) --
	 * and a road drawn by hand through it cut where the node slides to along it. Put back, with why, where it may not move or
	 * a road would come to cross another or run less than LeastRun; else the roads a fill laid at it are held.
	 */
	bool MoveNode(FDreamCityNetwork& Network, const int32 NodeIndex, const FVector2D& By, TMap<int32, TArray<double>>& Shares, TArray<FBox2D>& Boxes, TSet<int32>& OutParents,
		FString& OutWhy)
	{
		using DreamCity::RoadEdits::LeastRun;
		FDreamCityNode& Node = Network.Nodes[NodeIndex];
		const FVector2D Was(Node.Position);
		TArray<int32> Hand;
		TArray<int32> Laid;
		for (int32 Link = 0; Link < Node.Links.Num(); ++Link)
		{
			(IsHand(Network, Network.SubEdges[Node.Links[Link].SubEdge]) ? Hand : Laid).Add(Link);
		}
		if (Laid.IsEmpty())
		{
			OutWhy = TEXT("only roads drawn by hand meet there, and they move as they are drawn");
			return false;
		}
		FVector2D To = Was + By;

		// A road drawn by hand through it: the node slides along it, to where it comes nearest where By puts it.
		int32 Before = INDEX_NONE;
		int32 After = INDEX_NONE;
		bool bBeforeLeaves = false;
		bool bAfterLeaves = false;
		TArray<FVector> NewBefore;
		TArray<FVector> NewAfter;
		double Param = 0;
		if (!Hand.IsEmpty())
		{
			const FDreamCityNodeLink& First = Node.Links[Hand[0]];
			const FDreamCityNodeLink* Second = Hand.Num() == 2 ? &Node.Links[Hand[1]] : nullptr;
			const FDreamCitySubEdge& FirstEdge = Network.SubEdges[First.SubEdge];
			if (!Second || First.SubEdge == Second->SubEdge || FirstEdge.ParentIndex != Network.SubEdges[Second->SubEdge].ParentIndex
				|| Network.ParentEdges[FirstEdge.ParentIndex].Kind != EDreamCityRoadKind::Road)
			{
				OutWhy = TEXT("roads drawn by hand meet or end there, or the city's edge runs through it, and it moves only as they are drawn");
				return false;
			}
			const auto FromNode = [&Network](const FDreamCityNodeLink& Link)
			{
				TArray<FVector> Points = Network.SubEdges[Link.SubEdge].Points;
				if (!Link.bLeaves)
				{
					Algo::Reverse(Points);
				}
				return Points;
			};
			// From the far end of the one to the far end of the other, through the node.
			TArray<FVector> Through = FromNode(First);
			Algo::Reverse(Through);
			const TArray<FVector> Onward = FromNode(*Second);
			for (int32 Index = 1; Index < Onward.Num(); ++Index)
			{
				Through.Add(Onward[Index]);
			}
			TArray<double> At;
			At.Add(0.0);
			for (int32 Index = 1; Index < Through.Num(); ++Index)
			{
				At.Add(At.Last() + FVector2D::Distance(FVector2D(Through[Index - 1]), FVector2D(Through[Index])));
			}
			const double Total = At.Last();
			if (Total < 2.0 * LeastRun)
			{
				OutWhy = TEXT("the road drawn by hand through it is too short to slide it along");
				return false;
			}
			const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(To, Through, false);
			const double Along = FMath::Clamp(At[Hit.Segment] + (At[Hit.Segment + 1] - At[Hit.Segment]) * Hit.T, LeastRun, Total - LeastRun);
			int32 Segment = 0;
			while (Segment + 2 < Through.Num() && At[Segment + 1] < Along)
			{
				++Segment;
			}
			const double Span = At[Segment + 1] - At[Segment];
			const FVector Point = FMath::Lerp(Through[Segment], Through[Segment + 1], Span > 0 ? (Along - At[Segment]) / Span : 0.0);
			To = FVector2D(Point);
			TArray<FVector> ToPoint;
			TArray<FVector> FromPoint = { Point };
			for (int32 Index = 0; Index < Through.Num(); ++Index)
			{
				if (At[Index] < Along - SamePlace)
				{
					ToPoint.Add(Through[Index]);
				}
				else if (At[Index] > Along + SamePlace)
				{
					FromPoint.Add(Through[Index]);
				}
			}
			ToPoint.Add(Point);
			// Each back into its own sub-edge's direction.
			Before = First.SubEdge;
			bBeforeLeaves = First.bLeaves;
			NewBefore = ToPoint;
			if (bBeforeLeaves)
			{
				Algo::Reverse(NewBefore);
			}
			After = Second->SubEdge;
			bAfterLeaves = Second->bLeaves;
			NewAfter = FromPoint;
			if (!bAfterLeaves)
			{
				Algo::Reverse(NewAfter);
			}
			const FDreamCityParentEdge& Parent = Network.ParentEdges[FirstEdge.ParentIndex];
			Param = DreamCityGeometry::ClosestOnPolyline(To, Parent.Points, Parent.bClosed).Param();
		}
		const FVector2D Move = To - Was;
		if (Move.Size() < SamePlace)
		{
			return true;
		}

		// What was, to put back.
		TArray<int32> Changed;
		TArray<FDreamCitySubEdge> Saved;
		for (const FDreamCityNodeLink& Link : Node.Links)
		{
			if (!Changed.Contains(Link.SubEdge))
			{
				Changed.Add(Link.SubEdge);
				Saved.Add(Network.SubEdges[Link.SubEdge]);
			}
		}
		const FVector Position = Node.Position;

		// The roads a fill laid follow it: each point by the share of the move it lies near the node.
		for (const int32 Link : Laid)
		{
			const FDreamCityNodeLink& Linked = Node.Links[Link];
			FDreamCitySubEdge& Edge = Network.SubEdges[Linked.SubEdge];
			const TArray<double>* Share = Shares.Find(Linked.SubEdge);
			if (!Share)
			{
				Share = &Shares.Add(Linked.SubEdge, SharesAlong(Edge.Points));
			}
			for (int32 Index = 0; Index < Edge.Points.Num() && Index < Share->Num(); ++Index)
			{
				const double Weight = Linked.bLeaves ? 1.0 - (*Share)[Index] : (*Share)[Index];
				Edge.Points[Index].X += Move.X * Weight;
				Edge.Points[Index].Y += Move.Y * Weight;
			}
			FVector& End = Linked.bLeaves ? Edge.Points[0] : Edge.Points.Last();
			End.X = To.X;
			End.Y = To.Y;
		}
		if (Before != INDEX_NONE)
		{
			FDreamCitySubEdge& Arriving = Network.SubEdges[Before];
			Arriving.Points = MoveTemp(NewBefore);
			(bBeforeLeaves ? Arriving.StartParam : Arriving.EndParam) = Param;
			FDreamCitySubEdge& Leaving = Network.SubEdges[After];
			Leaving.Points = MoveTemp(NewAfter);
			(bAfterLeaves ? Leaving.StartParam : Leaving.EndParam) = Param;
		}
		Node.Position.X = To.X;
		Node.Position.Y = To.Y;

		const auto NameOf = [&Network](const int32 SubEdge) { return Network.SubEdges[SubEdge].Parent.ToString(); };
		FString Problem;
		for (const int32 Each : Changed)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Each];
			Boxes[Each] = BoxOf(Edge.Points);
			if (Edge.StartNode != Edge.EndNode && Length2D(Edge.Points) < LeastRun && Problem.IsEmpty())
			{
				Problem = FString::Printf(TEXT("road %s would run less than %.0f m to its next junction"), *NameOf(Each), LeastRun / 100.0);
			}
		}
		for (int32 Index = 0; Index < Changed.Num() && Problem.IsEmpty(); ++Index)
		{
			const int32 Each = Changed[Index];
			const FDreamCitySubEdge& Edge = Network.SubEdges[Each];
			for (int32 Other = 0; Other < Network.SubEdges.Num(); ++Other)
			{
				const int32 Found = Changed.IndexOfByKey(Other);
				if (Other == Each || (Found != INDEX_NONE && Found < Index) || Network.SubEdges[Other].Layer != Edge.Layer || !Boxes[Each].Intersect(Boxes[Other]))
				{
					continue;
				}
				if (DreamCity::SubEdgesCross(Edge, Network.SubEdges[Other]))
				{
					Problem = FString::Printf(TEXT("road %s would cross road %s"), *NameOf(Each), *NameOf(Other));
					break;
				}
			}
		}
		if (!Problem.IsEmpty())
		{
			for (int32 Index = 0; Index < Changed.Num(); ++Index)
			{
				Network.SubEdges[Changed[Index]] = MoveTemp(Saved[Index]);
				Boxes[Changed[Index]] = BoxOf(Network.SubEdges[Changed[Index]].Points);
			}
			Network.Nodes[NodeIndex].Position = Position;
			OutWhy = Problem;
			return false;
		}
		for (const int32 Link : Laid)
		{
			const int32 Parent = Network.SubEdges[Network.Nodes[NodeIndex].Links[Link].SubEdge].ParentIndex;
			Network.ParentEdges[Parent].bHeld = true;
			OutParents.Add(Parent);
		}
		return true;
	}

	/**
	 * MoveJunctions, and MoveJunctionsAndRoads: an edit Done holds is passed over; with Follow, an edit whose node the network
	 * does not hold follows one by place, else is said; without, it is passed over. Done gets the identity of each edit's node
	 * moved, that may not move, or -- with Follow -- followed or said, and Parents the parent edges of the roads a fill laid
	 * that moved.
	 */
	int32 Move(FDreamCityNetwork& Network, const FDreamCityRoadEdits& Edits, TArray<FDreamCityDiagnostic>* Out, const bool bFollow, TSet<FDreamCityId>& OutDone,
		TSet<int32>& OutParents)
	{
		if (Edits.Junctions.IsEmpty() || !Edits.Junctions.ContainsByPredicate([&OutDone](const FDreamCityJunctionEdit& Edit) { return !OutDone.Contains(Edit.Node); }))
		{
			return 0;
		}
		TArray<FBox2D> Boxes;
		Boxes.Reserve(Network.SubEdges.Num());
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			Boxes.Add(BoxOf(Edge.Points));
		}
		TMap<int32, TArray<double>> Shares;
		TSet<FDreamCityId> Named;
		for (const FDreamCityJunctionEdit& Edit : Edits.Junctions)
		{
			Named.Add(Edit.Node);
		}
		TSet<int32> Moved;
		int32 Count = 0;
		for (const FDreamCityJunctionEdit& Edit : Edits.Junctions)
		{
			if (OutDone.Contains(Edit.Node))
			{
				continue;
			}
			int32 Index = Network.FindNode(Edit.Node);
			if (Index == INDEX_NONE)
			{
				if (!bFollow)
				{
					continue;
				}
				OutDone.Add(Edit.Node);
				// Its junction gone: the nearest where it stood, that a road a fill laid reaches and no edit names.
				double Best = Edits.FollowNear;
				for (int32 Candidate = 0; Candidate < Network.Nodes.Num(); ++Candidate)
				{
					const FDreamCityNode& Node = Network.Nodes[Candidate];
					const double Distance = FVector2D::Distance(FVector2D(Node.Position), Edit.Near);
					if (Distance > Best || (Index != INDEX_NONE && Distance == Best) || Named.Contains(Node.Id) || Moved.Contains(Candidate)
						|| !Node.Links.ContainsByPredicate([&Network](const FDreamCityNodeLink& Link) { return !IsHand(Network, Network.SubEdges[Link.SubEdge]); }))
					{
						continue;
					}
					Index = Candidate;
					Best = Distance;
				}
				if (Index == INDEX_NONE)
				{
					if (Out)
					{
						Out->Add(Said(TEXT("DCT5210"), EDreamCityDiagnosticSeverity::Warning, Edit.Position,
							FString::Printf(TEXT("The edit of junction %s meets no junction: the city makes none of that identity now, nor one of roads a fill laid within %.0f m of %s, where it stood. It is kept, to apply again when the city makes it."),
								*Edit.Node.ToString(), Edits.FollowNear / 100.0, *Metres(Edit.Near)), { Edit.Node }));
					}
					continue;
				}
				if (Out)
				{
					Out->Add(Said(TEXT("DCT5211"), EDreamCityDiagnosticSeverity::Info, Edit.Position,
						FString::Printf(TEXT("The edit of junction %s follows junction %s, which stands where it stood, by %s: the city makes no junction %s now."),
							*Edit.Node.ToString(), *Network.Nodes[Index].Id.ToString(), *Metres(Edit.Near), *Edit.Node.ToString()), { Edit.Node, Network.Nodes[Index].Id }));
				}
			}
			if (Moved.Contains(Index))
			{
				continue;
			}
			OutDone.Add(Edit.Node);
			FString Why;
			if (MoveNode(Network, Index, Edit.By, Shares, Boxes, OutParents, Why))
			{
				Moved.Add(Index);
				++Count;
			}
			else if (Out)
			{
				Out->Add(Said(TEXT("DCT5212"), EDreamCityDiagnosticSeverity::Warning, Edit.Position,
					FString::Printf(TEXT("Junction %s stands where the network fused it: moved as its edit says, %s."), *Network.Nodes[Index].Id.ToString(), *Why),
					{ Network.Nodes[Index].Id }));
			}
		}
		if (Count > 0)
		{
			DreamCity::LinkNodes(Network);
		}
		return Count;
	}

	/** Each road a fill laid of Parents, in Roads, as it now runs in the network: its pieces end to end, in order along it,
	 *  held. A road whose pieces do not run on from each other is left as it was. */
	void RunAsMoved(const FDreamCityNetwork& Network, const TSet<int32>& Parents, TArray<FDreamCityRoad>& Roads)
	{
		if (Parents.IsEmpty())
		{
			return;
		}
		TMap<FDreamCityId, int32> RoadOf;
		for (int32 Index = 0; Index < Roads.Num(); ++Index)
		{
			if (!Roads[Index].Source.IsValid() && Roads[Index].ParentEdge.IsValid())
			{
				RoadOf.Add(Roads[Index].ParentEdge, Index);
			}
		}
		TMap<int32, TArray<int32>> PiecesOf;
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			if (Parents.Contains(Network.SubEdges[Index].ParentIndex))
			{
				PiecesOf.FindOrAdd(Network.SubEdges[Index].ParentIndex).Add(Index);
			}
		}
		for (TPair<int32, TArray<int32>>& Each : PiecesOf)
		{
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Each.Key];
			const int32* Road = RoadOf.Find(Parent.Id);
			if (!Road)
			{
				continue;
			}
			Each.Value.Sort([&Network](const int32 A, const int32 B)
			{
				const FDreamCitySubEdge& First = Network.SubEdges[A];
				const FDreamCitySubEdge& Second = Network.SubEdges[B];
				return First.StartParam != Second.StartParam ? First.StartParam < Second.StartParam : First.Id < Second.Id;
			});
			TArray<FVector> Points;
			bool bRuns = true;
			for (const int32 Piece : Each.Value)
			{
				const TArray<FVector>& Along = Network.SubEdges[Piece].Points;
				if (Along.IsEmpty())
				{
					continue;
				}
				if (!Points.IsEmpty() && !FVector2D(Points.Last()).Equals(FVector2D(Along[0]), SamePlace))
				{
					bRuns = false;
					break;
				}
				for (const FVector& Point : Along)
				{
					if (Points.IsEmpty() || !FVector2D(Points.Last()).Equals(FVector2D(Point), 0.01))
					{
						Points.Add(Point);
					}
				}
			}
			FDreamCityRoad& Written = Roads[*Road];
			if (Written.bClosed && Points.Num() > 1 && FVector2D(Points[0]).Equals(FVector2D(Points.Last()), SamePlace))
			{
				Points.Pop();
			}
			if (bRuns && Points.Num() >= (Written.bClosed ? 3 : 2))
			{
				Written.Points = MoveTemp(Points);
				Written.bHeld = true;
			}
		}
	}
}

namespace DreamCity::RoadEdits
{
	bool Bend(const TConstArrayView<FVector2D> Points, const bool bClosed, const TConstArrayView<FDreamCityRoadBend> Bends, TArray<FVector2D>& OutPoints, FString& OutWhy)
	{
		using namespace DreamCityRoadEditsPrivate;
		const int32 Num = Points.Num();
		if (Num < (bClosed ? 3 : 2))
		{
			OutWhy = TEXT("it has too few points to bend");
			return false;
		}
		const int32 Segments = SegmentsOf(Num, bClosed);
		TArray<double> At;
		At.Reserve(Segments + 1);
		At.Add(0.0);
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			At.Add(At.Last() + FVector2D::Distance(Points[Segment], Points[(Segment + 1) % Num]));
		}
		const double Length = At.Last();
		TArray<FDreamCityRoadBend> Sorted(Bends.GetData(), Bends.Num());
		Sorted.StableSort([](const FDreamCityRoadBend& A, const FDreamCityRoadBend& B) { return A.Along < B.Along; });
		TArray<FVector2D> Moved(Points.GetData(), Num);
		TArray<TPair<double, FVector2D>> Added;
		for (int32 Index = 0; Index < Sorted.Num(); ++Index)
		{
			const double Along = Sorted[Index].Along;
			if (Index > 0 && Along - Sorted[Index - 1].Along < SamePlace)
			{
				OutWhy = FString::Printf(TEXT("two of its bends stand %.2f m along it"), Along / 100.0);
				return false;
			}
			if (bClosed ? (Along < 0.0 || Along >= Length) : (Along < LeastFromEnd || Along > Length - LeastFromEnd))
			{
				OutWhy = bClosed
					? FString::Printf(TEXT("a bend %.2f m along it lies past its end, %.2f m round"), Along / 100.0, Length / 100.0)
					: FString::Printf(TEXT("a bend %.2f m along it lies within %.0f m of an end of its %.2f m, or past it: an end is its junction's to move"),
						Along / 100.0, LeastFromEnd / 100.0, Length / 100.0);
				return false;
			}
			// A point of its own there is moved, square to the way it turns there.
			int32 Vertex = INDEX_NONE;
			for (int32 Each = bClosed ? 0 : 1; Each < (bClosed ? Num : Num - 1); ++Each)
			{
				if (FMath::Abs(At[Each] - Along) <= SamePlace)
				{
					Vertex = Each;
					break;
				}
			}
			if (Vertex != INDEX_NONE)
			{
				const FVector2D In = (Points[Vertex] - Points[(Vertex + Num - 1) % Num]).GetSafeNormal();
				const FVector2D Out = (Points[(Vertex + 1) % Num] - Points[Vertex]).GetSafeNormal();
				FVector2D Normal = (LeftOf(In) + LeftOf(Out)).GetSafeNormal();
				if (Normal.IsNearlyZero())
				{
					Normal = LeftOf(In);
				}
				Moved[Vertex] = Points[Vertex] + Normal * Sorted[Index].Left;
				continue;
			}
			// Else a point is added, square to the stretch it falls on.
			int32 Segment = 0;
			while (Segment + 1 < Segments && At[Segment + 1] < Along)
			{
				++Segment;
			}
			const FVector2D From = Points[Segment];
			const FVector2D To = Points[(Segment + 1) % Num];
			const double Span = At[Segment + 1] - At[Segment];
			const FVector2D On = Span > 0 ? FMath::Lerp(From, To, (Along - At[Segment]) / Span) : From;
			Added.Emplace(Along, On + LeftOf((To - From).GetSafeNormal()) * Sorted[Index].Left);
		}
		// In order along it: each point added after the point of its own before it.
		OutPoints.Reset(Num + Added.Num());
		int32 Next = 0;
		for (int32 Vertex = 0; Vertex < Num; ++Vertex)
		{
			while (Next < Added.Num() && Added[Next].Key < At[Vertex])
			{
				OutPoints.Add(Added[Next++].Value);
			}
			OutPoints.Add(Moved[Vertex]);
		}
		while (Next < Added.Num())
		{
			OutPoints.Add(Added[Next++].Value);
		}
		return true;
	}

	/** TakeOutRoads with bRemoves, BendRoads without: the edits of the one kind. */
	void ApplyRoads(const FDreamCityRoadEdits& Edits, int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityFillRoad>& Roads, FDreamCityRoadEditsReport& Report,
		bool bRemoves);

	void TakeOutRoads(const FDreamCityRoadEdits& Edits, const int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityFillRoad>& Roads, FDreamCityRoadEditsReport& Report)
	{
		ApplyRoads(Edits, Pass, Frame, Roads, Report, /*bRemoves=*/true);
	}

	void BendRoads(const FDreamCityRoadEdits& Edits, const int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityFillRoad>& Roads, FDreamCityRoadEditsReport& Report)
	{
		ApplyRoads(Edits, Pass, Frame, Roads, Report, /*bRemoves=*/false);
	}

	void ApplyRoads(const FDreamCityRoadEdits& Edits, const int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityFillRoad>& Roads, FDreamCityRoadEditsReport& Report,
		const bool bRemoves)
	{
		using namespace DreamCityRoadEditsPrivate;
		if (Edits.Roads.IsEmpty())
		{
			return;
		}
		if (Report.Roads.Num() != Edits.Roads.Num())
		{
			Report.Roads.Init(EState::Unmet, Edits.Roads.Num());
		}
		// No edit follows a road another edit names, nor one another followed.
		TSet<FDreamCityId> Named;
		for (const FDreamCityRoadEdit& Edit : Edits.Roads)
		{
			Named.Add(Edit.Road);
		}
		TSet<FDreamCityId> Taken;
		for (int32 Index = 0; Index < Edits.Roads.Num(); ++Index)
		{
			const FDreamCityRoadEdit& Edit = Edits.Roads[Index];
			if (Report.Roads[Index] != EState::Unmet || Edit.bRemove != bRemoves)
			{
				continue;
			}
			int32 Found = Roads.IndexOfByPredicate([&Edit](const FDreamCityFillRoad& Road) { return Road.ParentEdge == Edit.Road; });
			if (Found == INDEX_NONE)
			{
				// Its road gone: the one of its fill where its middle stood, if it stood in this block.
				if (Edit.Pass != Pass || !DreamCityGeometry::PointInRing(Edit.Near, Frame.Polygon))
				{
					continue;
				}
				Found = FollowRoad(Edits, Edit, Roads, Named, Taken);
				if (Found == INDEX_NONE)
				{
					continue;
				}
				Taken.Add(Roads[Found].ParentEdge);
				Report.Diagnostics.Add(Said(TEXT("DCT5211"), EDreamCityDiagnosticSeverity::Info, Edit.Position,
					FString::Printf(TEXT("The edit of road %s follows road %s, which runs where it ran, by %s: the city lays no road %s now."),
						*Edit.Road.ToString(), *Roads[Found].ParentEdge.ToString(), *Metres(Edit.Near), *Edit.Road.ToString()), { Edit.Road, Roads[Found].ParentEdge }));
			}
			const bool bFollowed = Roads[Found].ParentEdge != Edit.Road;
			if (Edit.bRemove)
			{
				Roads.RemoveAt(Found);
				Report.Roads[Index] = bFollowed ? EState::Followed : EState::Applied;
				continue;
			}
			TArray<FVector2D> Bent;
			FString Why;
			if (Bend(Roads[Found].Points, Roads[Found].bClosed, Pinned(Roads, Found, Edit.Bends), Bent, Why) && Fits(Frame, Roads, Found, Bent, Why))
			{
				Roads[Found].Points = MoveTemp(Bent);
				Roads[Found].bHeld = true;
				Report.Roads[Index] = bFollowed ? EState::Followed : EState::Applied;
				continue;
			}
			Report.Roads[Index] = EState::Refused;
			Report.Diagnostics.Add(Said(TEXT("DCT5212"), EDreamCityDiagnosticSeverity::Warning, Edit.Position,
				FString::Printf(TEXT("Road %s is laid as its fill laid it: bent as its edit says, %s."), *Roads[Found].ParentEdge.ToString(), *Why), { Roads[Found].ParentEdge }));
		}
	}

	void SayUnmet(const FDreamCityRoadEdits& Edits, FDreamCityRoadEditsReport& Report)
	{
		using namespace DreamCityRoadEditsPrivate;
		if (Report.Roads.Num() != Edits.Roads.Num())
		{
			Report.Roads.Init(EState::Unmet, Edits.Roads.Num());
		}
		for (int32 Index = 0; Index < Edits.Roads.Num(); ++Index)
		{
			if (Report.Roads[Index] != EState::Unmet)
			{
				continue;
			}
			const FDreamCityRoadEdit& Edit = Edits.Roads[Index];
			Report.Diagnostics.Add(Said(TEXT("DCT5210"), EDreamCityDiagnosticSeverity::Warning, Edit.Position,
				FString::Printf(TEXT("The edit of road %s meets no road: the city lays none of that identity now, nor one of its fill running its way within %.0f m of %s, where it ran. It is kept, to apply again when the city lays it."),
					*Edit.Road.ToString(), Edits.FollowNear / 100.0, *Metres(Edit.Near)), { Edit.Road }));
		}
	}

	int32 MoveJunctions(FDreamCityNetwork& Network, const FDreamCityRoadEdits& Edits, TSet<FDreamCityId>& Done, const bool bLast, TArray<FDreamCityDiagnostic>* Said)
	{
		using namespace DreamCityRoadEditsPrivate;
		TSet<int32> Parents;
		return Move(Network, Edits, Said, bLast, Done, Parents);
	}

	int32 MoveJunctionsAndRoads(FDreamCityNetwork& Network, FDreamCityRoadEdits& Edits, TArray<FDreamCityRoad>& Roads, TArray<FDreamCityDiagnostic>& Said)
	{
		using namespace DreamCityRoadEditsPrivate;
		TSet<FDreamCityId> Done;
		TSet<int32> Parents;
		const int32 Count = Move(Network, Edits, &Said, /*bFollow=*/false, Done, Parents);
		RunAsMoved(Network, Parents, Roads);
		Edits.Junctions.RemoveAll([&Done](const FDreamCityJunctionEdit& Edit) { return Done.Contains(Edit.Node); });
		return Count;
	}
}
