// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPipeline.h"

#include "Algo/Reverse.h"
#include "DreamCityGeometry.h"
#include "DreamCityJunctionMerge.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"

namespace DreamCityPipelinePrivate
{
	/** A move shorter than this is no move, cm. */
	constexpr double LeastMove = 1.0;

	/** Two sub-edges meeting this close to the node both end at meet at that node, cm. */
	constexpr double SharedNodeTolerance = 0.01;

	/** How nearly two roads must run on from each other at a node to be one road straight through it: within 30 degrees. */
	const double StraightOn = FMath::Cos(FMath::DegreesToRadians(30.0));

	/** How far along a road meeting a junction that slides it is bent to meet it where it now stands, cm: at most 45% of it. */
	constexpr double SlideReach = 4000.0;

	/** The least a stretch of road keeps of its length when a junction slides along it towards a dead end or a bend, cm. */
	constexpr double LeastSlideKeep = 100.0;

	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	bool IsRoad(const FDreamCityNetwork& Network, const int32 SubEdge)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		return Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road;
	}

	/** Laid by a fill: a road with no source of its own, not drawn by hand as a small one, that no hand holds (DreamCityRoadEdits.h). */
	bool IsLaid(const FDreamCityNetwork& Network, const int32 SubEdge)
	{
		const FDreamCityParentEdge* Parent = IsRoad(Network, SubEdge) ? &Network.ParentEdges[Network.SubEdges[SubEdge].ParentIndex] : nullptr;
		return Parent && !Parent->Source.IsValid() && !Parent->bDrawnNew && !Parent->bHeld;
	}

	/** Only roads fills laid reach the node, so it may move. */
	bool IsFree(const FDreamCityNetwork& Network, const int32 Node)
	{
		const TArray<FDreamCityNodeLink>& Links = Network.Nodes[Node].Links;
		return !Links.IsEmpty() && !Links.ContainsByPredicate([&Network](const FDreamCityNodeLink& Link) { return !IsLaid(Network, Link.SubEdge); });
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

	/** Away from the node along the sub-edge: the way its first stretch of a centimetre or more leaves. */
	FVector2D Leaving(const FDreamCitySubEdge& Edge, const bool bLeaves)
	{
		const TArray<FVector>& Points = Edge.Points;
		const int32 Num = Points.Num();
		const FVector2D From(bLeaves ? Points[0] : Points[Num - 1]);
		for (int32 Step = 1; Step < Num; ++Step)
		{
			const FVector2D To(bLeaves ? Points[Step] : Points[Num - 1 - Step]);
			if (!To.Equals(From, 1.0))
			{
				return (To - From).GetSafeNormal();
			}
		}
		return FVector2D::ZeroVector;
	}

	int32 OtherEnd(const FDreamCitySubEdge& Edge, const FDreamCityNodeLink& Link)
	{
		return Link.bLeaves ? Edge.EndNode : Edge.StartNode;
	}

	FDreamCityDiagnostic Warning(const TCHAR* Code, const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = Code;
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Message = Message;
		Diagnostic.Ids = MoveTemp(Ids);
		return Diagnostic;
	}

	FDreamCityDiagnostic Info(const TCHAR* Code, const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Diagnostic = Warning(Code, Message, MoveTemp(Ids));
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Info;
		return Diagnostic;
	}

	/** Of two roads, whether A goes before B: the lower class first; of one rank, the narrower carriageway, so a way on foot
	 *  gives way to a street however long it runs; then the shorter; then the larger identity. */
	bool GoesFirst(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Streets, const int32 A, const int32 B)
	{
		const FDreamCitySubEdge& First = Network.SubEdges[A];
		const FDreamCitySubEdge& Second = Network.SubEdges[B];
		const int32 RankA = Streets.ClassOf(First.Class).Rank;
		const int32 RankB = Streets.ClassOf(Second.Class).Rank;
		if (RankA != RankB)
		{
			return RankA < RankB;
		}
		if (First.Width != Second.Width)
		{
			return First.Width < Second.Width;
		}
		const double LengthA = Length2D(First.Points);
		const double LengthB = Length2D(Second.Points);
		if (LengthA != LengthB)
		{
			return LengthA < LengthB;
		}
		return Second.Id < First.Id;
	}

	/**
	 * The sub-edges marked gone are removed, then every node no sub-edge reaches and every parent edge no sub-edge is
	 * part of. A node's parents become those of the sub-edges still reaching it; its identity stays. Everything keeps
	 * its order, so every array stays sorted by identity, and the nodes are linked again.
	 */
	void Compact(FDreamCityNetwork& Network, const TArray<bool>& Gone)
	{
		if (!Gone.Contains(true))
		{
			return;
		}
		TArray<FDreamCitySubEdge> SubEdges;
		TArray<bool> NodeUsed;
		TArray<bool> ParentUsed;
		NodeUsed.Init(false, Network.Nodes.Num());
		ParentUsed.Init(false, Network.ParentEdges.Num());
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			if (Gone[Index])
			{
				continue;
			}
			FDreamCitySubEdge& Edge = SubEdges.Add_GetRef(MoveTemp(Network.SubEdges[Index]));
			NodeUsed[Edge.StartNode] = true;
			NodeUsed[Edge.EndNode] = true;
			ParentUsed[Edge.ParentIndex] = true;
		}
		TArray<int32> NodeIndex;
		NodeIndex.Init(INDEX_NONE, Network.Nodes.Num());
		TArray<FDreamCityNode> Nodes;
		for (int32 Index = 0; Index < Network.Nodes.Num(); ++Index)
		{
			if (NodeUsed[Index])
			{
				NodeIndex[Index] = Nodes.Add(MoveTemp(Network.Nodes[Index]));
			}
		}
		TArray<int32> ParentIndex;
		ParentIndex.Init(INDEX_NONE, Network.ParentEdges.Num());
		TArray<FDreamCityParentEdge> Parents;
		for (int32 Index = 0; Index < Network.ParentEdges.Num(); ++Index)
		{
			if (ParentUsed[Index])
			{
				ParentIndex[Index] = Parents.Add(MoveTemp(Network.ParentEdges[Index]));
			}
		}
		for (FDreamCityNode& Node : Nodes)
		{
			Node.Parents.Reset();
		}
		for (FDreamCitySubEdge& Edge : SubEdges)
		{
			Edge.StartNode = NodeIndex[Edge.StartNode];
			Edge.EndNode = NodeIndex[Edge.EndNode];
			Edge.ParentIndex = ParentIndex[Edge.ParentIndex];
			Nodes[Edge.StartNode].Parents.AddUnique(Edge.Parent);
			Nodes[Edge.EndNode].Parents.AddUnique(Edge.Parent);
		}
		for (FDreamCityNode& Node : Nodes)
		{
			Node.Parents.Sort();
		}
		Network.SubEdges = MoveTemp(SubEdges);
		Network.Nodes = MoveTemp(Nodes);
		Network.ParentEdges = MoveTemp(Parents);
		DreamCity::LinkNodes(Network);
	}
}

namespace DreamCity
{
	bool SubEdgesCross(const FDreamCitySubEdge& A, const FDreamCitySubEdge& B)
	{
		using namespace DreamCityPipelinePrivate;
		constexpr double Margin = 1e-9;
		// Whether a meeting is the node both sub-edges end at is decided by distance, not by segment parameter: near
		// parallel segments magnify the rounding of their ends' coordinates in T and U far beyond any fixed margin.
		const auto AtSharedNode = [&A, &B](const FVector2D& Point)
		{
			const auto Near = [&Point](const FVector& End) { return FVector2D::DistSquared(FVector2D(End), Point) <= FMath::Square(SharedNodeTolerance); };
			for (const bool bAStart : { true, false })
			{
				const int32 Node = bAStart ? A.StartNode : A.EndNode;
				if (Node == INDEX_NONE || A.Points.IsEmpty() || !Near(bAStart ? A.Points[0] : A.Points.Last()))
				{
					continue;
				}
				for (const bool bBStart : { true, false })
				{
					if ((bBStart ? B.StartNode : B.EndNode) == Node && !B.Points.IsEmpty() && Near(bBStart ? B.Points[0] : B.Points.Last()))
					{
						return true;
					}
				}
			}
			return false;
		};
		for (int32 First = 0; First + 1 < A.Points.Num(); ++First)
		{
			const FVector2D P(A.Points[First]);
			const FVector2D R = FVector2D(A.Points[First + 1]) - P;
			for (int32 Second = 0; Second + 1 < B.Points.Num(); ++Second)
			{
				const FVector2D Q(B.Points[Second]);
				const FVector2D S = FVector2D(B.Points[Second + 1]) - Q;
				const double Denominator = Cross(R, S);
				if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = Cross(Q - P, S) / Denominator;
				const double U = Cross(Q - P, R) / Denominator;
				if (T >= -Margin && T <= 1 + Margin && U >= -Margin && U <= 1 + Margin)
				{
					// A bend is a segment endpoint too, but only an actual shared network node permits this meeting.
					if (!AtSharedNode(P + R * T))
					{
						return true;
					}
				}
			}
		}
		return false;
	}
}

namespace DreamCityPipelinePrivate
{
	bool Crosses(const FDreamCitySubEdge& A, const FDreamCitySubEdge& B)
	{
		return DreamCity::SubEdgesCross(A, B);
	}

	/** The sub-edges among Changed that now cross another sub-edge of their layer, and those they cross. */
	TArray<int32> CrossingAny(const FDreamCityNetwork& Network, const TArray<int32>& Changed)
	{
		TArray<FBox2D> Bounds;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			FBox2D& Box = Bounds.Emplace_GetRef(ForceInit);
			for (const FVector& Point : Edge.Points)
			{
				Box += FVector2D(Point);
			}
		}
		TArray<int32> Out;
		for (const int32 Edge : Changed)
		{
			for (int32 Other = 0; Other < Network.SubEdges.Num(); ++Other)
			{
				if (Other != Edge && Network.SubEdges[Other].Layer == Network.SubEdges[Edge].Layer && Bounds[Edge].Intersect(Bounds[Other])
					&& Crosses(Network.SubEdges[Edge], Network.SubEdges[Other]))
				{
					Out.AddUnique(Edge);
					Out.AddUnique(Other);
				}
			}
		}
		return Out;
	}

	/** Moves a polyline's ends by the shifts given, every point in between by a share of each, as far along as it lies. */
	void MoveEnds(TArray<FVector>& Points, const FVector2D& AtStart, const FVector2D& AtEnd)
	{
		TArray<double> Along = { 0.0 };
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Along.Add(Along.Last() + FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index])));
		}
		const double Total = Along.Last();
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const double T = Total > 0 ? Along[Index] / Total : (Index == 0 ? 0.0 : 1.0);
			const FVector2D Shift = FMath::Lerp(AtStart, AtEnd, T);
			Points[Index].X += Shift.X;
			Points[Index].Y += Shift.Y;
		}
	}

	/**
	 * Moves nodes by Shift, the points of their sub-edges following. A node whose move would make one of its roads
	 * cross another stays where it is, and that is reported; the rest are tried again without it.
	 */
	void MoveNodes(FDreamCityNetwork& Network, TArray<FVector2D>& Shift, const TCHAR* Operator, FDreamCityPipelineResult& Result)
	{
		TArray<TArray<FVector>> Original;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			Original.Add(Edge.Points);
		}
		for (bool bSettled = false; !bSettled;)
		{
			TArray<int32> Changed;
			for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
			{
				FDreamCitySubEdge& Edge = Network.SubEdges[Index];
				Edge.Points = Original[Index];
				if (!Shift[Edge.StartNode].IsZero() || !Shift[Edge.EndNode].IsZero())
				{
					MoveEnds(Edge.Points, Shift[Edge.StartNode], Shift[Edge.EndNode]);
					Changed.Add(Index);
				}
			}
			bSettled = true;
			for (const int32 Edge : CrossingAny(Network, Changed))
			{
				for (const int32 Node : { Network.SubEdges[Edge].StartNode, Network.SubEdges[Edge].EndNode })
				{
					if (!Shift[Node].IsZero())
					{
						Shift[Node] = FVector2D::ZeroVector;
						bSettled = false;
						Result.Diagnostics.Add(Warning(TEXT("DCT5403"), FString::Printf(TEXT("%s left node %s where it was: moving it would have made a road cross another."),
							Operator, *Network.Nodes[Node].Id.ToString()), { Network.Nodes[Node].Id }));
					}
				}
			}
		}
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			if (!Shift[Node].IsZero())
			{
				Network.Nodes[Node].Position.X += Shift[Node].X;
				Network.Nodes[Node].Position.Y += Shift[Node].Y;
				++Result.Moved;
			}
		}
		DreamCity::LinkNodes(Network);
	}
}

namespace DreamCityPipelinePrivate
{
	/** Fuse's MinAngle: at every node, of two neighbouring roads leaving closer together than the angle, one a fill
	 *  laid goes, until none are that close; roads drawn by hand are left, and said. */
	void KeepApart(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const FDreamCityStreetSettings& Streets, const bool bLeftToRealign, FDreamCityPipelineResult& Result)
	{
		struct FAround
		{
			int32 SubEdge = INDEX_NONE;
			double Angle = 0;
		};
		TArray<bool> Gone;
		Gone.Init(false, Network.SubEdges.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			TArray<FAround> Around;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (!Gone[Link.SubEdge])
				{
					const FVector2D Direction = Leaving(Network.SubEdges[Link.SubEdge], Link.bLeaves);
					Around.Add({ Link.SubEdge, FMath::Atan2(Direction.Y, Direction.X) });
				}
			}
			Around.Sort([&Network](const FAround& A, const FAround& B)
			{
				return A.Angle != B.Angle ? A.Angle < B.Angle : Network.SubEdges[A.SubEdge].Id < Network.SubEdges[B.SubEdge].Id;
			});
			TArray<TPair<int32, int32>> Excused;
			bool bReported = false;
			while (Around.Num() >= 2)
			{
				int32 Narrowest = INDEX_NONE;
				double Smallest = Step.MinAngle;
				for (int32 Index = 0; Index < Around.Num(); ++Index)
				{
					const FAround& A = Around[Index];
					const FAround& B = Around[(Index + 1) % Around.Num()];
					const double Gap = Index + 1 < Around.Num() ? B.Angle - A.Angle : B.Angle + UE_DOUBLE_TWO_PI - A.Angle;
					const TPair<int32, int32> Pair(FMath::Min(A.SubEdge, B.SubEdge), FMath::Max(A.SubEdge, B.SubEdge));
					if (Gap < Smallest && !Excused.Contains(Pair))
					{
						Smallest = Gap;
						Narrowest = Index;
					}
				}
				if (Narrowest == INDEX_NONE)
				{
					break;
				}
				const int32 First = Around[Narrowest].SubEdge;
				const int32 Second = Around[(Narrowest + 1) % Around.Num()].SubEdge;
				const bool bFirst = IsLaid(Network, First);
				const bool bSecond = IsLaid(Network, Second);
				if (!bFirst && !bSecond)
				{
					Excused.Emplace(FMath::Min(First, Second), FMath::Max(First, Second));
					if (!bReported && !bLeftToRealign)
					{
						bReported = true;
						const FDreamCityNode& Here = Network.Nodes[Node];
						Result.Diagnostics.Add(Warning(TEXT("DCT5401"), FString::Printf(TEXT("Roads drawn by hand leave node %s less than %.0f degrees apart; MinAngle leaves them as they are drawn."),
							*Here.Id.ToString(), FMath::RadiansToDegrees(Step.MinAngle)), { Here.Id, Network.SubEdges[First].Parent, Network.SubEdges[Second].Parent }));
					}
					continue;
				}
				const int32 Victim = bFirst && bSecond ? (GoesFirst(Network, Streets, First, Second) ? First : Second) : (bFirst ? First : Second);
				Gone[Victim] = true;
				++Result.Removed;
				Around.RemoveAll([Victim](const FAround& Item) { return Item.SubEdge == Victim; });
			}
		}
		Compact(Network, Gone);
	}

	/** Dead ends a fill laid: each walked back from its loose end through nodes where only it runs on, to where it
	 *  meets the rest, and left out whole when shorter than MinLength. */
	void RemoveLeaves(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, FDreamCityPipelineResult& Result)
	{
		for (bool bAgain = true; bAgain;)
		{
			bAgain = false;
			TArray<bool> Gone;
			Gone.Init(false, Network.SubEdges.Num());
			for (int32 Leaf = 0; Leaf < Network.Nodes.Num(); ++Leaf)
			{
				const TArray<FDreamCityNodeLink>& Links = Network.Nodes[Leaf].Links;
				if (Links.Num() != 1 || Gone[Links[0].SubEdge])
				{
					continue;
				}
				TArray<int32> Chain;
				double Length = 0;
				int32 At = Leaf;
				FDreamCityNodeLink Via = Links[0];
				while (IsLaid(Network, Via.SubEdge) && !Chain.Contains(Via.SubEdge))
				{
					const FDreamCitySubEdge& Edge = Network.SubEdges[Via.SubEdge];
					Chain.Add(Via.SubEdge);
					Length += Length2D(Edge.Points);
					const int32 Next = OtherEnd(Edge, Via);
					const TArray<FDreamCityNodeLink>& Onward = Network.Nodes[Next].Links;
					if (Next == At || Onward.Num() != 2 || !IsFree(Network, Next))
					{
						break;
					}
					Via = Onward[0].SubEdge == Via.SubEdge ? Onward[1] : Onward[0];
					At = Next;
				}
				if (Chain.IsEmpty() || (Step.MinLength > 0 && Length >= Step.MinLength))
				{
					continue;
				}
				for (const int32 Edge : Chain)
				{
					Gone[Edge] = true;
				}
				Result.Removed += Chain.Num();
				bAgain = Step.bRecursive;
			}
			Compact(Network, Gone);
		}
	}

	/** A minimum spanning tree of the roads fills laid, grown by length from what is kept whole: the roads drawn by
	 *  hand, the boundary and the classes in Keep. Every road that would close a loop goes, so the longest go first. */
	void Span(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, FDreamCityPipelineResult& Result)
	{
		TArray<int32> Root;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			Root.Add(Node);
		}
		const auto Find = [&Root](int32 Node)
		{
			while (Root[Node] != Node)
			{
				Root[Node] = Root[Root[Node]];
				Node = Root[Node];
			}
			return Node;
		};
		TArray<int32> Candidates;
		TArray<double> Lengths;
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			Lengths.Add(Length2D(Edge.Points));
			if (IsLaid(Network, Index) && !Step.Keep.Contains(Edge.Class))
			{
				Candidates.Add(Index);
			}
			else if (Edge.Layer == 0)
			{
				// What lies on another level joins nothing: a road laid beside a viaduct closes no loop with it.
				Root[Find(Edge.StartNode)] = Find(Edge.EndNode);
			}
		}
		Candidates.Sort([&Network, &Lengths](const int32 A, const int32 B)
		{
			return Lengths[A] != Lengths[B] ? Lengths[A] < Lengths[B] : Network.SubEdges[A].Id < Network.SubEdges[B].Id;
		});
		TArray<bool> Gone;
		Gone.Init(false, Network.SubEdges.Num());
		for (const int32 Index : Candidates)
		{
			const int32 A = Find(Network.SubEdges[Index].StartNode);
			const int32 B = Find(Network.SubEdges[Index].EndNode);
			if (A == B)
			{
				Gone[Index] = true;
				++Result.Removed;
			}
			else
			{
				Root[A] = B;
			}
		}
		Compact(Network, Gone);
	}

	/** The Gabriel graph: a road a fill laid goes when a node of its layer lies inside the circle its two ends are a
	 *  diameter of. */
	void Thin(FDreamCityNetwork& Network, FDreamCityPipelineResult& Result)
	{
		constexpr double Cell = 5000.0;
		const auto CellOf = [](const FVector2D& Point) { return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell)); };
		TMap<FIntPoint, TArray<int32>> Buckets;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			Buckets.FindOrAdd(CellOf(FVector2D(Network.Nodes[Node].Position))).Add(Node);
		}
		TArray<bool> Gone;
		Gone.Init(false, Network.SubEdges.Num());
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			if (!IsLaid(Network, Index) || Edge.StartNode == Edge.EndNode)
			{
				continue;
			}
			const FVector2D A(Network.Nodes[Edge.StartNode].Position);
			const FVector2D B(Network.Nodes[Edge.EndNode].Position);
			const FVector2D Middle = (A + B) * 0.5;
			const double Radius = FVector2D::Distance(A, B) * 0.5;
			if (Radius <= LeastMove)
			{
				continue;
			}
			// Strictly inside: a node on the circle, as at the corners of a square, does not count.
			const double Reach = FMath::Square(Radius - LeastMove);
			const FIntPoint Min = CellOf(Middle - FVector2D(Radius, Radius));
			const FIntPoint Max = CellOf(Middle + FVector2D(Radius, Radius));
			for (int32 X = Min.X; X <= Max.X && !Gone[Index]; ++X)
			{
				for (int32 Y = Min.Y; Y <= Max.Y && !Gone[Index]; ++Y)
				{
					const TArray<int32>* Nodes = Buckets.Find(FIntPoint(X, Y));
					for (int32 Witness = 0; Nodes && Witness < Nodes->Num(); ++Witness)
					{
						const int32 Node = (*Nodes)[Witness];
						if (Node != Edge.StartNode && Node != Edge.EndNode && Network.Nodes[Node].Layer == Edge.Layer
							&& FVector2D::DistSquared(FVector2D(Network.Nodes[Node].Position), Middle) < Reach)
						{
							Gone[Index] = true;
							++Result.Removed;
							break;
						}
					}
				}
			}
		}
		Compact(Network, Gone);
	}

	/**
	 * A node only roads fills laid reach, where one road or two run nearly straight through, moves towards where they
	 * would be straight: onto the line between the far ends of one road's two sub-edges, or where the lines of two
	 * roads cross. Damping holds back that share of the move; no node moves more than a quarter of its shortest road.
	 */
	void Straighten(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, FDreamCityPipelineResult& Result)
	{
		struct FLeg
		{
			FVector2D Direction;
			FVector2D Far;
		};
		struct FThrough
		{
			int32 A = INDEX_NONE;
			int32 B = INDEX_NONE;
			double Straightness = 0;
		};
		const double LeastStraightness = FMath::Cos(Step.MaxTurn);
		TArray<FVector2D> Shift;
		Shift.Init(FVector2D::ZeroVector, Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			if (!IsFree(Network, Node))
			{
				continue;
			}
			const FVector2D At(Network.Nodes[Node].Position);
			TArray<FLeg> Legs;
			bool bLoop = false;
			double Shortest = TNumericLimits<double>::Max();
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
				bLoop |= Edge.StartNode == Edge.EndNode;
				const FVector2D Far(Network.Nodes[OtherEnd(Edge, Link)].Position);
				Legs.Add({ Leaving(Edge, Link.bLeaves), Far });
				Shortest = FMath::Min(Shortest, FVector2D::Distance(At, Far));
			}
			if (bLoop || Legs.Num() < 2)
			{
				continue;
			}
			TArray<FThrough> Pairs;
			for (int32 A = 0; A < Legs.Num(); ++A)
			{
				for (int32 B = A + 1; B < Legs.Num(); ++B)
				{
					const double Straightness = -FVector2D::DotProduct(Legs[A].Direction, Legs[B].Direction);
					if (Straightness >= LeastStraightness)
					{
						Pairs.Add({ A, B, Straightness });
					}
				}
			}
			Pairs.Sort([](const FThrough& X, const FThrough& Y)
			{
				return X.Straightness != Y.Straightness ? X.Straightness > Y.Straightness : (X.A != Y.A ? X.A < Y.A : X.B < Y.B);
			});
			TArray<bool> Used;
			Used.Init(false, Legs.Num());
			TArray<FThrough> Taken;
			for (const FThrough& Pair : Pairs)
			{
				if (!Used[Pair.A] && !Used[Pair.B] && Taken.Num() < 2)
				{
					Used[Pair.A] = true;
					Used[Pair.B] = true;
					Taken.Add(Pair);
				}
			}
			if (Taken.IsEmpty())
			{
				continue;
			}
			const FVector2D From = Legs[Taken[0].A].Far;
			const FVector2D Along = Legs[Taken[0].B].Far - From;
			if (Along.SizeSquared() < UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			FVector2D Target = From + Along * (FVector2D::DotProduct(At - From, Along) / Along.SizeSquared());
			if (Taken.Num() == 2)
			{
				const FVector2D OtherFrom = Legs[Taken[1].A].Far;
				const FVector2D OtherAlong = Legs[Taken[1].B].Far - OtherFrom;
				const double Denominator = Cross(Along, OtherAlong);
				if (FMath::Abs(Denominator) > 1e-6 * Along.Size() * OtherAlong.Size())
				{
					Target = From + Along * (Cross(OtherFrom - From, OtherAlong) / Denominator);
				}
			}
			const FVector2D Move = (Target - At) * (1.0 - Step.Damping);
			if (Move.Size() >= LeastMove && Move.Size() <= Shortest * 0.25)
			{
				Shift[Node] = Move;
			}
		}
		MoveNodes(Network, Shift, TEXT("Straighten"), Result);
	}

	/**
	 * Runs of road a fill laid, through nodes where only two of them meet, smoothed: each pass moves every point but
	 * the run's two ends towards the middle of its neighbours by Strength. A run that would then cross another road
	 * is left as it was, and that is reported.
	 */
	void Smooth(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, FDreamCityPipelineResult& Result)
	{
		struct FPiece
		{
			int32 SubEdge = INDEX_NONE;
			bool bForward = true;
		};
		struct FRun
		{
			TArray<FPiece> Pieces;
			/** The run's points, its pieces' end to end; Starts[k] is where piece k's first point is. */
			TArray<FVector> Points;
			TArray<int32> Starts;
		};
		const int32 NumNodes = Network.Nodes.Num();
		TArray<bool> Through;
		Through.Init(false, NumNodes);
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			const TArray<FDreamCityNodeLink>& Links = Network.Nodes[Node].Links;
			Through[Node] = Links.Num() == 2 && Links[0].SubEdge != Links[1].SubEdge && IsFree(Network, Node);
		}
		const auto EndOf = [&Network](const FPiece& Piece) { const FDreamCitySubEdge& Edge = Network.SubEdges[Piece.SubEdge]; return Piece.bForward ? Edge.EndNode : Edge.StartNode; };
		const auto StartOf = [&Network](const FPiece& Piece) { const FDreamCitySubEdge& Edge = Network.SubEdges[Piece.SubEdge]; return Piece.bForward ? Edge.StartNode : Edge.EndNode; };
		const auto OnwardFrom = [&Network](const int32 Node, const int32 SubEdge)
		{
			const TArray<FDreamCityNodeLink>& Links = Network.Nodes[Node].Links;
			return Links[0].SubEdge == SubEdge ? Links[1] : Links[0];
		};

		TArray<bool> Taken;
		Taken.Init(false, Network.SubEdges.Num());
		TArray<FRun> Runs;
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			if (Taken[Index] || !IsLaid(Network, Index))
			{
				continue;
			}
			Taken[Index] = true;
			TArray<FPiece> Pieces = { { Index, true } };
			for (int32 Node = EndOf(Pieces.Last()); Through[Node] && Node != StartOf(Pieces[0]);)
			{
				const FDreamCityNodeLink Next = OnwardFrom(Node, Pieces.Last().SubEdge);
				if (Taken[Next.SubEdge])
				{
					break;
				}
				Taken[Next.SubEdge] = true;
				Pieces.Add({ Next.SubEdge, Next.bLeaves });
				Node = EndOf(Pieces.Last());
			}
			for (int32 Node = StartOf(Pieces[0]); Through[Node] && Node != EndOf(Pieces.Last());)
			{
				const FDreamCityNodeLink Previous = OnwardFrom(Node, Pieces[0].SubEdge);
				if (Taken[Previous.SubEdge])
				{
					break;
				}
				Taken[Previous.SubEdge] = true;
				Pieces.Insert({ Previous.SubEdge, !Previous.bLeaves }, 0);
				Node = StartOf(Pieces[0]);
			}

			FRun Run;
			Run.Pieces = MoveTemp(Pieces);
			for (const FPiece& Piece : Run.Pieces)
			{
				const TArray<FVector>& Points = Network.SubEdges[Piece.SubEdge].Points;
				Run.Starts.Add(FMath::Max(Run.Points.Num() - 1, 0));
				for (int32 Point = Run.Points.IsEmpty() ? 0 : 1; Point < Points.Num(); ++Point)
				{
					Run.Points.Add(Points[Piece.bForward ? Point : Points.Num() - 1 - Point]);
				}
			}
			if (Run.Points.Num() < 3)
			{
				continue;
			}
			TArray<FVector> Before = Run.Points;
			for (int32 Pass = 0; Pass < Step.Iterations; ++Pass)
			{
				const TArray<FVector> Last = Run.Points;
				for (int32 Point = 1; Point + 1 < Last.Num(); ++Point)
				{
					const FVector2D Here(Last[Point]);
					const FVector2D Middle = (FVector2D(Last[Point - 1]) + FVector2D(Last[Point + 1])) * 0.5;
					const FVector2D Moved = Here + (Middle - Here) * Step.Strength;
					Run.Points[Point].X = Moved.X;
					Run.Points[Point].Y = Moved.Y;
				}
			}
			bool bMoved = false;
			for (int32 Point = 0; Point < Before.Num() && !bMoved; ++Point)
			{
				bMoved = FVector2D::Distance(FVector2D(Before[Point]), FVector2D(Run.Points[Point])) >= LeastMove;
			}
			if (bMoved)
			{
				Runs.Add(MoveTemp(Run));
			}
		}

		// Write the runs in; a run that crosses another road goes back as it was, until none does.
		TArray<TArray<FVector>> Original;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			Original.Add(Edge.Points);
		}
		TArray<int32> RunOf;
		RunOf.Init(INDEX_NONE, Network.SubEdges.Num());
		for (int32 RunIndex = 0; RunIndex < Runs.Num(); ++RunIndex)
		{
			for (const FPiece& Piece : Runs[RunIndex].Pieces)
			{
				RunOf[Piece.SubEdge] = RunIndex;
			}
		}
		TArray<bool> Kept;
		Kept.Init(true, Runs.Num());
		for (bool bSettled = false; !bSettled;)
		{
			TArray<int32> Changed;
			for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
			{
				TArray<FVector>& Points = Network.SubEdges[Index].Points;
				Points = Original[Index];
				const int32 RunIndex = RunOf[Index];
				if (RunIndex == INDEX_NONE || !Kept[RunIndex])
				{
					continue;
				}
				const FRun& Run = Runs[RunIndex];
				const int32 Piece = Run.Pieces.IndexOfByPredicate([Index](const FPiece& Each) { return Each.SubEdge == Index; });
				for (int32 Point = 0; Point < Points.Num(); ++Point)
				{
					const FVector& Smoothed = Run.Points[Run.Starts[Piece] + Point];
					FVector& Out = Points[Run.Pieces[Piece].bForward ? Point : Points.Num() - 1 - Point];
					Out.X = Smoothed.X;
					Out.Y = Smoothed.Y;
				}
				Changed.Add(Index);
			}
			bSettled = true;
			for (const int32 Edge : CrossingAny(Network, Changed))
			{
				const int32 RunIndex = RunOf[Edge];
				if (RunIndex != INDEX_NONE && Kept[RunIndex])
				{
					Kept[RunIndex] = false;
					bSettled = false;
					const FDreamCityId& First = Network.SubEdges[Runs[RunIndex].Pieces[0].SubEdge].Id;
					Result.Diagnostics.Add(Warning(TEXT("DCT5403"), FString::Printf(TEXT("Smooth left the road through %s as it was: smoothing it would have made it cross another."),
						*First.ToString()), { First }));
				}
			}
		}

		// The nodes a kept run passes through move with it.
		for (int32 RunIndex = 0; RunIndex < Runs.Num(); ++RunIndex)
		{
			if (!Kept[RunIndex])
			{
				continue;
			}
			const FRun& Run = Runs[RunIndex];
			for (int32 Piece = 1; Piece < Run.Pieces.Num(); ++Piece)
			{
				FDreamCityNode& Node = Network.Nodes[StartOf(Run.Pieces[Piece])];
				Node.Position.X = Run.Points[Run.Starts[Piece]].X;
				Node.Position.Y = Run.Points[Run.Starts[Piece]].Y;
			}
			++Result.Moved;
		}
		DreamCity::LinkNodes(Network);
	}

	/**
	 * Junctions -- nodes where three roads or more meet -- nearer each other along a road than MinSpacing are parted:
	 * of the side streets at either end, every road there but the one between them and the one carrying it straight
	 * on, one a fill laid goes, the lower class first, then the narrower, then the shorter, then the larger identity; again until no two
	 * are that near or nothing a fill laid is left to leave out, which is said.
	 *
	 * Roads are scanned in the network's order, and a road left out is only marked gone: nothing is renumbered until the
	 * scan is done. Leaving a road out takes degree and side streets away from the roads at its two nodes and gives them
	 * none, so a road already passed over stays passed over, and the scan goes on from the road that lost a side street,
	 * which may have another to lose.
	 */
	bool SlideApart(FDreamCityNetwork& Network, const FDreamCityStreetSettings& Streets, int32 Between, double Distance, TFunctionRef<double(int32)> KeepOf,
		const TArray<bool>* Gone, TArray<FDreamCityDiagnostic>& Diagnostics);

	/**
	 * A side street JunctionSpacing would leave out, that a fill laid shorter than MinSpacing and whose far end is only where
	 * the fill's own roads meet -- no road drawn by hand there, none running back to the junction it leaves -- is drawn in
	 * instead: its far end brought to its near one, the roads there with it, so that none of them is left ending where it
	 * began, a hand's breadth beside the road the junctions crowd. True where it was drawn in: the side street is gone, and
	 * the road between the junctions is to be looked at again. Where drawing it in would make a junction of more roads than
	 * a merge may (FDreamCityJunctionMergeSettings::MaxDegree), it is left out as any other; and the corner it leaves, where
	 * it lies within the room two roads need side by side -- each one's half width and sidewalk -- of the road it met, is
	 * drawn back square from that road out of it, so that what ends or meets there does so clear of its carriageway.
	 */
	bool DrawInSideStreet(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const int32 Between, const int32 Side, TArray<int32>& Degree, TArray<bool>& Gone,
		FDreamCityPipelineResult& Result)
	{
		const FDreamCitySubEdge& Short = Network.SubEdges[Between];
		const FDreamCitySubEdge& Edge = Network.SubEdges[Side];
		const bool bStartNear = Edge.StartNode == Short.StartNode || Edge.StartNode == Short.EndNode;
		const int32 Near = bStartNear ? Edge.StartNode : Edge.EndNode;
		const int32 Far = bStartNear ? Edge.EndNode : Edge.StartNode;
		if (Far == Near || Degree[Far] < 2 || Length2D(Edge.Points) >= Step.MinSpacing)
		{
			return false;
		}
		double Reach = 0.0;
		for (const FDreamCityNodeLink& Link : Network.Nodes[Far].Links)
		{
			if (Gone[Link.SubEdge] || Link.SubEdge == Side)
			{
				continue;
			}
			const FDreamCitySubEdge& Other = Network.SubEdges[Link.SubEdge];
			if (!IsLaid(Network, Link.SubEdge) || Other.StartNode == Near || Other.EndNode == Near)
			{
				return false;
			}
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Other.ParentIndex];
			Reach = FMath::Max(Reach, Parent.Width * 0.5 + FMath::Max(Parent.Sidewalk, 0.0));
		}
		// The roads at the far end, each end there moved to At.
		const auto MoveFar = [&Network, &Gone, Side, Far](const FVector2D& At, const int32 To)
		{
			for (const FDreamCityNodeLink& Link : Network.Nodes[Far].Links)
			{
				if (Gone[Link.SubEdge] || Link.SubEdge == Side)
				{
					continue;
				}
				FDreamCitySubEdge& Other = Network.SubEdges[Link.SubEdge];
				for (const bool bStart : { true, false })
				{
					if ((bStart ? Other.StartNode : Other.EndNode) == Far)
					{
						FVector& End = bStart ? Other.Points[0] : Other.Points.Last();
						End = FVector(At, End.Z);
						(bStart ? Other.StartNode : Other.EndNode) = To;
					}
				}
			}
		};
		const int32 Merged = Degree[Near] + Degree[Far] - 2;
		if (Merged <= FDreamCityJunctionMergeSettings().MaxDegree)
		{
			MoveFar(FVector2D(Network.Nodes[Near].Position), Near);
			Gone[Side] = true;
			++Result.Removed;
			++Result.Moved;
			Degree[Near] = Merged;
			Degree[Far] = 0;
			DreamCity::LinkNodes(Network);
			return true;
		}
		// Too many roads: the corner drawn back out of the room of the road it met, square from the nearest point of it.
		const FDreamCityParentEdge& Road = Network.ParentEdges[Short.ParentIndex];
		const double Room = Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0) + Reach;
		const FVector2D Corner(Network.Nodes[Far].Position);
		FVector2D Nearest = Corner;
		FVector2D Across = FVector2D::ZeroVector;
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& Piece = Network.SubEdges[Index];
			if (Gone[Index] || Piece.ParentIndex != Short.ParentIndex)
			{
				continue;
			}
			for (int32 Point = 1; Point < Piece.Points.Num(); ++Point)
			{
				const FVector2D A(Piece.Points[Point - 1]);
				const FVector2D B(Piece.Points[Point]);
				const FVector2D Along = B - A;
				const double T = FMath::Clamp(FVector2D::DotProduct(Corner - A, Along) / FMath::Max(Along.SizeSquared(), UE_DOUBLE_SMALL_NUMBER), 0.0, 1.0);
				const FVector2D On = A + Along * T;
				if (FVector2D::Distance(On, Corner) < Least)
				{
					Least = FVector2D::Distance(On, Corner);
					Nearest = On;
					Across = Along.GetSafeNormal().GetRotated(90.0);
				}
			}
		}
		if (Least < Room)
		{
			// Out on the side the corner stands, or, standing on the road, on the side its roads leave to.
			FVector2D Out = (Corner - Nearest).GetSafeNormal();
			if (Out.IsNearlyZero())
			{
				FVector2D Away = FVector2D::ZeroVector;
				for (const FDreamCityNodeLink& Link : Network.Nodes[Far].Links)
				{
					if (!Gone[Link.SubEdge] && Link.SubEdge != Side)
					{
						Away += Leaving(Network.SubEdges[Link.SubEdge], Link.bLeaves);
					}
				}
				Out = FVector2D::DotProduct(Away, Across) >= 0.0 ? Across : -Across;
			}
			const FVector2D At = Nearest + Out * Room;
			Network.Nodes[Far].Position = FVector(At, Network.Nodes[Far].Position.Z);
			MoveFar(At, Far);
			++Result.Moved;
		}
		return false;
	}

	void SpaceJunctions(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const FDreamCityStreetSettings& Streets, FDreamCityPipelineResult& Result)
	{
		TSet<FDreamCityId> Reported;
		TArray<bool> Gone;
		Gone.Init(false, Network.SubEdges.Num());
		TArray<int32> Degree;
		Degree.Init(0, Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				Degree[Node] += IsRoad(Network, Link.SubEdge) ? 1 : 0;
			}
		}
		for (int32 Index = 0; Index < Network.SubEdges.Num();)
		{
			const FDreamCitySubEdge& Short = Network.SubEdges[Index];
			if (Gone[Index] || !IsRoad(Network, Index) || Short.StartNode == Short.EndNode || Degree[Short.StartNode] < 3 || Degree[Short.EndNode] < 3
				|| Length2D(Short.Points) >= Step.MinSpacing)
			{
				++Index;
				continue;
			}
			int32 Victim = INDEX_NONE;
			for (const int32 Node : { Short.StartNode, Short.EndNode })
			{
				const FVector2D Back = -Leaving(Short, Node == Short.StartNode);
				int32 Straight = INDEX_NONE;
				double Best = UE_DOUBLE_HALF_SQRT_2;
				for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
				{
					if (Gone[Link.SubEdge])
					{
						continue;
					}
					const double Dot = FVector2D::DotProduct(Leaving(Network.SubEdges[Link.SubEdge], Link.bLeaves), Back);
					if (Link.SubEdge != Index && IsRoad(Network, Link.SubEdge) && Dot >= Best)
					{
						Best = Dot;
						Straight = Link.SubEdge;
					}
				}
				for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
				{
					if (!Gone[Link.SubEdge] && Link.SubEdge != Index && Link.SubEdge != Straight && IsLaid(Network, Link.SubEdge)
						&& (Victim == INDEX_NONE || GoesFirst(Network, Streets, Link.SubEdge, Victim)))
					{
						Victim = Link.SubEdge;
					}
				}
			}
			if (Victim == INDEX_NONE)
			{
				// Told Hand, one of the two slides along its road: the stretch beyond keeping the spacing where it ends at a junction
				// too, else a metre.
				const auto KeepOf = [&Network, &Degree, &Step](const int32 Beyond)
				{
					const FDreamCitySubEdge& Edge = Network.SubEdges[Beyond];
					return Degree[Edge.StartNode] >= 3 && Degree[Edge.EndNode] >= 3 ? Step.MinSpacing : LeastSlideKeep;
				};
				if (Step.bHand && SlideApart(Network, Streets, Index, Step.MinSpacing - Length2D(Short.Points), KeepOf, &Gone, Result.Diagnostics))
				{
					++Result.Moved;
					++Index;
					continue;
				}
				bool bAlready = false;
				Reported.Add(Short.Id, &bAlready);
				if (!bAlready)
				{
					const FDreamCityId& A = Network.Nodes[Short.StartNode].Id;
					const FDreamCityId& B = Network.Nodes[Short.EndNode].Id;
					Result.Diagnostics.Add(Warning(TEXT("DCT5402"), FString::Printf(TEXT("Junctions %s and %s are %.0f cm apart along %s, nearer than JunctionSpacing's %.0f cm, and no side street a fill laid is there to leave out%s."),
						*A.ToString(), *B.ToString(), Length2D(Short.Points), *Short.Id.ToString(), Step.MinSpacing,
						Step.bHand ? TEXT(" nor room to slide either") : TEXT(" (JunctionSpacing(Hand = true) slides one)")), { A, B, Short.Id }));
				}
				++Index;
				continue;
			}
			// A short side street to where only the fill's own roads meet is drawn in rather than left out, and the road between
			// looked at again.
			if (DrawInSideStreet(Network, Step, Index, Victim, Degree, Gone, Result))
			{
				continue;
			}
			Gone[Victim] = true;
			++Result.Removed;
			// Each end of the road that went is one link less at its node; a road that began and ended at one node had two there.
			--Degree[Network.SubEdges[Victim].StartNode];
			--Degree[Network.SubEdges[Victim].EndNode];
		}
		Compact(Network, Gone);
	}

	/** A point Distance along a polyline from its start, and the way the polyline runs there; the index of the first
	 *  point past it. */
	int32 AlongPolyline(const TArray<FVector>& Points, const double Distance, FVector& OutPoint, FVector2D& OutDirection)
	{
		double Walked = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const double Span = FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
			if (Span > 0 && Walked + Span >= Distance)
			{
				OutPoint = FMath::Lerp(Points[Index - 1], Points[Index], (Distance - Walked) / Span);
				OutDirection = (FVector2D(Points[Index]) - FVector2D(Points[Index - 1])).GetSafeNormal();
				return Index;
			}
			Walked += Span;
		}
		OutPoint = Points.Last();
		OutDirection = Points.Num() >= 2 ? (FVector2D(Points.Last()) - FVector2D(Points[Points.Num() - 2])).GetSafeNormal() : FVector2D::ZeroVector;
		return Points.Num() - 1;
	}

	/**
	 * The polyline from its start bent over its first Reach to leave along Direction: straight along it for LeadShare of
	 * Reach, a third unless said, then a cubic curve back onto the polyline, meeting it the way it runs there. Heights run evenly between the start
	 * and where the curve meets the polyline.
	 */
	TArray<FVector> Bend(const TArray<FVector>& Points, const FVector2D& Direction, const double Reach, const double LeadShare = 1.0 / 3.0)
	{
		constexpr int32 CurveSteps = 8;
		FVector Meet;
		FVector2D Onward;
		const int32 Past = AlongPolyline(Points, Reach, Meet, Onward);
		const FVector2D Start(Points[0]);
		const FVector2D Lead = Start + Direction * (Reach * LeadShare);
		const FVector2D End(Meet);
		const double Handle = FVector2D::Distance(Lead, End) / 3.0;
		const FVector2D C1 = Lead + Direction * Handle;
		const FVector2D C2 = End - Onward * Handle;
		TArray<FVector> Out = { Points[0] };
		const double Total = FVector2D::Distance(Start, End);
		const auto Add = [&Out, &Points, &Meet, &Start, Total](const FVector2D& At)
		{
			const double T = Total > 0 ? FMath::Clamp(FVector2D::Distance(Start, At) / Total, 0.0, 1.0) : 1.0;
			Out.Emplace(At.X, At.Y, FMath::Lerp(Points[0].Z, Meet.Z, T));
		};
		Add(Lead);
		for (int32 Step = 1; Step < CurveSteps; ++Step)
		{
			const double T = static_cast<double>(Step) / CurveSteps;
			const double U = 1.0 - T;
			Add(Lead * (U * U * U) + C1 * (3.0 * U * U * T) + C2 * (3.0 * U * T * T) + End * (T * T * T));
		}
		Out.Add(Meet);
		for (int32 Index = Past; Index < Points.Num(); ++Index)
		{
			if (!FVector2D(Points[Index]).Equals(FVector2D(Out.Last()), 1.0))
			{
				Out.Add(Points[Index]);
			}
		}
		// The far end stays exactly where it was: it is a node.
		Out.Last() = Points.Last();
		return Out;
	}

	/**
	 * Slides the junction at Node by Distance along the road that runs straight on through it from Away -- the next stretch
	 * of Away's own parent edge -- away from Away: Away longer by as much, the stretch beyond as much shorter, and every other
	 * road meeting there moved with it over the first half of its SlideReach, 45% of it at most, and curving back onto where
	 * it ran over the rest, so it meets the junction where it now stands the way it met it, and the junction asks of its roads
	 * what it did. Not made, and false, where no road runs on so, where the stretch beyond
	 * would keep less than KeepOf asks of it, where the boundary, a shore, a road of another layer or a loop holds the node,
	 * or where a road would come to cross another. Sub-edges Gone names are passed over.
	 */
	bool SlideJunction(FDreamCityNetwork& Network, const int32 Node, const int32 Away, const double Distance, const TFunctionRef<double(int32)> KeepOf, const TArray<bool>* Gone)
	{
		const FDreamCitySubEdge& Between = Network.SubEdges[Away];
		if (!(Distance >= LeastMove) || Between.StartNode == Between.EndNode || (Between.StartNode != Node && Between.EndNode != Node))
		{
			return false;
		}
		const bool bAwayLeaves = Between.StartNode == Node;
		const FVector2D Back = Leaving(Between, bAwayLeaves);
		const auto Live = [Gone](const int32 SubEdge) { return !Gone || !(*Gone)[SubEdge]; };
		int32 Beyond = INDEX_NONE;
		bool bBeyondLeaves = true;
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			if (!Live(Link.SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
			if (!IsRoad(Network, Link.SubEdge) || Edge.Layer != Between.Layer || Edge.StartNode == Edge.EndNode)
			{
				return false;
			}
			if (Link.SubEdge != Away && Edge.Parent == Between.Parent && FVector2D::DotProduct(Leaving(Edge, Link.bLeaves), Back) <= -StraightOn)
			{
				Beyond = Link.SubEdge;
				bBeyondLeaves = Link.bLeaves;
			}
		}
		if (Beyond == INDEX_NONE || Length2D(Network.SubEdges[Beyond].Points) - Distance < KeepOf(Beyond))
		{
			return false;
		}

		// What was, to put back where a road would cross another.
		const FVector Was = Network.Nodes[Node].Position;
		TArray<TPair<int32, FDreamCitySubEdge>> Saved;
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			Saved.Emplace(Link.SubEdge, Network.SubEdges[Link.SubEdge]);
		}

		// The stretch beyond, from the node: where the node comes to stand along it, and what of it the road between gains.
		TArray<FVector> Onward = Network.SubEdges[Beyond].Points;
		if (!bBeyondLeaves)
		{
			Algo::Reverse(Onward);
		}
		FVector To;
		FVector2D Way;
		const int32 Past = AlongPolyline(Onward, Distance, To, Way);
		TArray<FVector> Gained;
		for (int32 Index = 1; Index < Past; ++Index)
		{
			Gained.Add(Onward[Index]);
		}
		Gained.Add(To);
		TArray<FVector> Rest = { To };
		for (int32 Index = Past; Index < Onward.Num(); ++Index)
		{
			if (!FVector2D(Onward[Index]).Equals(FVector2D(Rest.Last()), 0.01))
			{
				Rest.Add(Onward[Index]);
			}
		}
		if (Rest.Num() < 2)
		{
			return false;
		}
		Rest.Last() = Onward.Last();

		FDreamCitySubEdge& Road = Network.SubEdges[Away];
		if (bAwayLeaves)
		{
			TArray<FVector> Points = Gained;
			Algo::Reverse(Points);
			Points.Append(Road.Points);
			Road.Points = MoveTemp(Points);
		}
		else
		{
			Road.Points.Append(Gained);
		}
		FDreamCitySubEdge& On = Network.SubEdges[Beyond];
		if (!bBeyondLeaves)
		{
			Algo::Reverse(Rest);
		}
		On.Points = MoveTemp(Rest);
		// Where along their parent edge the two now part.
		if (Network.ParentEdges.IsValidIndex(Road.ParentIndex))
		{
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Road.ParentIndex];
			const double Param = DreamCityGeometry::ClosestOnPolyline(FVector2D(To), Parent.Points, Parent.bClosed).Param();
			(bAwayLeaves ? Road.StartParam : Road.EndParam) = Param;
			(bBeyondLeaves ? On.StartParam : On.EndParam) = Param;
		}

		// Every other road there, bent to meet it.
		const FVector2D Shift = FVector2D(To) - FVector2D(Was);
		TArray<int32> Changed = { Away, Beyond };
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			if (Link.SubEdge == Away || Link.SubEdge == Beyond || !Live(Link.SubEdge))
			{
				continue;
			}
			FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
			TArray<FVector> FromNode = Edge.Points;
			if (!Link.bLeaves)
			{
				Algo::Reverse(FromNode);
			}
			const double Reach = FMath::Min(SlideReach, Length2D(FromNode) * 0.45);
			const double Lead = Reach * 0.5;
			constexpr int32 CurveSteps = 8;
			FVector2D Unused;
			TArray<FVector> Bent = { FromNode[0] + FVector(Shift, 0.0) };
			for (int32 Step = 0; Step <= CurveSteps; ++Step)
			{
				const double Along = Lead + (Reach - Lead) * Step / CurveSteps;
				FVector At;
				AlongPolyline(FromNode, Along, At, Unused);
				const double Share = 1.0 - FMath::SmoothStep(Lead, Reach, Along);
				Bent.Emplace(At.X + Shift.X * Share, At.Y + Shift.Y * Share, At.Z);
			}
			FVector AtReach;
			const int32 After = AlongPolyline(FromNode, Reach, AtReach, Unused);
			for (int32 Index = After; Index < FromNode.Num(); ++Index)
			{
				if (!FVector2D(FromNode[Index]).Equals(FVector2D(Bent.Last()), 0.01))
				{
					Bent.Add(FromNode[Index]);
				}
			}
			// The far end stays exactly where it was: it is a node.
			if (Bent.Num() < 2)
			{
				Bent.Add(FromNode.Last());
			}
			Bent.Last() = FromNode.Last();
			if (!Link.bLeaves)
			{
				Algo::Reverse(Bent);
			}
			Edge.Points = MoveTemp(Bent);
			Changed.Add(Link.SubEdge);
		}
		Network.Nodes[Node].Position = FVector(To.X, To.Y, Was.Z);
		if (!CrossingAny(Network, Changed).IsEmpty())
		{
			for (TPair<int32, FDreamCitySubEdge>& Each : Saved)
			{
				Network.SubEdges[Each.Key] = MoveTemp(Each.Value);
			}
			Network.Nodes[Node].Position = Was;
			return false;
		}
		DreamCity::LinkNodes(Network);
		return true;
	}

	/** At a node, the highest class of the roads there but those of the road Through: how much the junction there is to
	 *  the roads crossing it. */
	int32 SideRank(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Streets, const int32 Node, const FDreamCityId& Through)
	{
		int32 Rank = TNumericLimits<int32>::Lowest();
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
			if (Edge.Parent != Through)
			{
				Rank = FMath::Max(Rank, Streets.ClassOf(Edge.Class).Rank);
			}
		}
		return Rank;
	}

	/**
	 * Parts the junctions at a road's two ends by Distance, sliding one along the road through it (SlideJunction): the lesser
	 * first -- of the lower class of roads crossing it, then of the larger identity -- else the other. Said where one slid.
	 */
	bool SlideApart(FDreamCityNetwork& Network, const FDreamCityStreetSettings& Streets, const int32 Between, const double Distance, const TFunctionRef<double(int32)> KeepOf,
		const TArray<bool>* Gone, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		const FDreamCityId Through = Network.SubEdges[Between].Parent;
		int32 Order[2] = { Network.SubEdges[Between].StartNode, Network.SubEdges[Between].EndNode };
		const int32 RankA = SideRank(Network, Streets, Order[0], Through);
		const int32 RankB = SideRank(Network, Streets, Order[1], Through);
		if (RankB < RankA || (RankB == RankA && Network.Nodes[Order[0]].Id < Network.Nodes[Order[1]].Id))
		{
			Swap(Order[0], Order[1]);
		}
		for (int32 Which = 0; Which < 2; ++Which)
		{
			const int32 Node = Order[Which];
			const int32 Other = Order[1 - Which];
			if (SlideJunction(Network, Node, Between, Distance, KeepOf, Gone))
			{
				Diagnostics.Add(Info(TEXT("DCT5208"), FString::Printf(TEXT("Junction %s, where roads drawn by hand meet, slid %.0f cm along its road to part it from junction %s."),
					*Network.Nodes[Node].Id.ToString(), Distance, *Network.Nodes[Other].Id.ToString()), { Network.Nodes[Node].Id, Network.Nodes[Other].Id, Network.SubEdges[Between].Id }));
				return true;
			}
		}
		return false;
	}

	/**
	 * Realign: at every node, of two neighbouring roads leaving less than MinAngle apart, one a fill laid -- the lower
	 * class first, then the narrower, then the shorter, then the larger identity -- is bent over its first Reach (at most 45% of it) to
	 * leave at MinAngle from the other, or halfway to its neighbour on the far side if that is nearer. Each end of a
	 * road is bent once at most. A bend that would make the road cross another is tried at half the turn, then not made;
	 * two roads drawn by hand are left as they are drawn. Both are said.
	 */
	void Realign(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const FDreamCityStreetSettings& Streets, FDreamCityPipelineResult& Result)
	{
		struct FAround
		{
			int32 SubEdge = INDEX_NONE;
			bool bLeaves = true;
			double Angle = 0;
		};
		// Each end of each road once: the sub-edge and whether it leaves the node, as one key.
		TSet<int64> Bent;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			TArray<FAround> Around;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (IsRoad(Network, Link.SubEdge))
				{
					const FVector2D Direction = Leaving(Network.SubEdges[Link.SubEdge], Link.bLeaves);
					Around.Add({ Link.SubEdge, Link.bLeaves, FMath::Atan2(Direction.Y, Direction.X) });
				}
			}
			const int32 Count = Around.Num();
			if (Count < 2)
			{
				continue;
			}
			Around.Sort([&Network](const FAround& A, const FAround& B)
			{
				return A.Angle != B.Angle ? A.Angle < B.Angle : Network.SubEdges[A.SubEdge].Id < Network.SubEdges[B.SubEdge].Id;
			});
			// Counter-clockwise from each road to the next.
			const auto GapAfter = [&Around, Count](const int32 Index)
			{
				const double Gap = Around[(Index + 1) % Count].Angle - Around[Index].Angle;
				return Gap > 0 ? Gap : Gap + UE_DOUBLE_TWO_PI;
			};
			bool bReported = false;
			for (int32 First = 0; First < Count; ++First)
			{
				const double Gap = GapAfter(First);
				if (Gap >= Step.MinAngle)
				{
					continue;
				}
				const int32 Second = (First + 1) % Count;
				const bool bFirstLaid = IsLaid(Network, Around[First].SubEdge);
				const bool bSecondLaid = IsLaid(Network, Around[Second].SubEdge);
				if (!bFirstLaid && !bSecondLaid && !Step.bHand)
				{
					if (!bReported)
					{
						bReported = true;
						const FDreamCityNode& Here = Network.Nodes[Node];
						Result.Diagnostics.Add(Warning(TEXT("DCT5404"), FString::Printf(TEXT("Roads drawn by hand leave node %s %.0f degrees apart; Realign leaves them as they are drawn (Realign(Hand = true) bends one)."),
							*Here.Id.ToString(), FMath::RadiansToDegrees(Gap)), { Here.Id, Network.SubEdges[Around[First].SubEdge].Parent, Network.SubEdges[Around[Second].SubEdge].Parent }));
					}
					continue;
				}
				// Of two laid, or told Hand of two drawn, the lower class, the narrower, the shorter; of one of each, the one laid.
				const bool bBendFirst = bFirstLaid == bSecondLaid ? GoesFirst(Network, Streets, Around[First].SubEdge, Around[Second].SubEdge) : bFirstLaid;
				const int32 Bender = bBendFirst ? First : Second;
				const FAround Road = Around[Bender];
				const int64 Key = static_cast<int64>(Road.SubEdge) * 2 + (Road.bLeaves ? 1 : 0);
				if (Bent.Contains(Key))
				{
					continue;
				}
				// Away from the other road -- clockwise for the first of the pair, counter-clockwise for the second -- and
				// no further than halfway across the gap on its far side.
				const double Far = Count == 2 ? UE_DOUBLE_TWO_PI - Gap : (bBendFirst ? GapAfter((Bender + Count - 1) % Count) : GapAfter(Bender));
				const double Turn = FMath::Min(Step.MinAngle - Gap, FMath::Max((Far - Gap) * 0.5, 0.0));
				if (Turn < FMath::DegreesToRadians(1.0))
				{
					continue;
				}

				FDreamCitySubEdge& Edge = Network.SubEdges[Road.SubEdge];
				const TArray<FVector> Original = Edge.Points;
				TArray<FVector> FromNode = Original;
				if (!Road.bLeaves)
				{
					Algo::Reverse(FromNode);
				}
				const double Reach = FMath::Min(Step.Reach, Length2D(Original) * 0.45);
				double Made = 0;
				for (const double Share : { 1.0, 0.5 })
				{
					const double Angle = Road.Angle + (bBendFirst ? -Turn : Turn) * Share;
					TArray<FVector> Points = Bend(FromNode, FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)), Reach);
					if (!Road.bLeaves)
					{
						Algo::Reverse(Points);
					}
					Edge.Points = MoveTemp(Points);
					if (CrossingAny(Network, { Road.SubEdge }).IsEmpty())
					{
						Made = Angle;
						break;
					}
					Edge.Points = Original;
				}
				if (Edge.Points == Original)
				{
					Result.Diagnostics.Add(Warning(TEXT("DCT5403"), FString::Printf(TEXT("Realign left road %s as it was: bending it would have made it cross another."),
						*Edge.Id.ToString()), { Edge.Id }));
					continue;
				}
				Bent.Add(Key);
				++Result.Moved;
				Around[Bender].Angle = FMath::Atan2(FMath::Sin(Made), FMath::Cos(Made));
				if (!IsLaid(Network, Road.SubEdge))
				{
					const FDreamCityNode& Here = Network.Nodes[Node];
					Result.Diagnostics.Add(Info(TEXT("DCT5405"), FString::Printf(TEXT("Realign bent road %s, drawn by hand, where it left node %s %.0f degrees from another."),
						*Edge.Id.ToString(), *Here.Id.ToString(), FMath::RadiansToDegrees(Gap)), { Edge.Id, Here.Id }));
				}
			}
		}
		DreamCity::LinkNodes(Network);
	}
}

namespace DreamCityPipelinePrivate
{
	/** A road a fill laid that runs alongside a road drawn by hand for less than this is left as it is, cm. */
	constexpr double MinAlongside = 2000.0;

	/** The distance between the points along a road at which it is looked at for what it runs alongside, cm. */
	constexpr double AlongsideStep = 150.0;

	/** How much of a bend made to meet a road at an angle is the straight stretch that leaves at it. */
	constexpr double BendLeadShare = 0.6;

	/** An angle within this of the least one is that angle, radians. */
	constexpr double AngleSlack = 0.25 * UE_DOUBLE_PI / 180.0;

	/**
	 * The way a road leaves a node, taken to the point Reach along it, or most of its length if that is shorter, rather than
	 * to its first bend: where a street runs once its junction has had its room, which is what its junction is shaped for.
	 */
	FVector2D Approach(const FDreamCitySubEdge& Edge, const bool bLeaves, const double Reach)
	{
		TArray<FVector> FromNode = Edge.Points;
		if (!bLeaves)
		{
			Algo::Reverse(FromNode);
		}
		const double Distance = FMath::Min(Reach, Length2D(FromNode) * 0.9);
		FVector Point;
		FVector2D Onward;
		AlongPolyline(FromNode, Distance, Point, Onward);
		const FVector2D Chord = FVector2D(Point) - FVector2D(FromNode[0]);
		return Chord.IsNearlyZero(1.0) ? Leaving(Edge, bLeaves) : Chord.GetSafeNormal();
	}

	/** An angle brought into [0, 2 pi). */
	double Wrapped(const double Angle)
	{
		const double Turns = FMath::Fmod(Angle, UE_DOUBLE_TWO_PI);
		return Turns < 0 ? Turns + UE_DOUBLE_TWO_PI : Turns;
	}

	/**
	 * Nodes that lost a road to Gone and are now the end of a dead end: each such dead end a fill laid, walked back from its
	 * loose end through the nodes only it runs through, goes too, however long: a street the fill laid to run on to what is
	 * gone now leads nowhere. A dead end that was one before is left as it was.
	 */
	void DropSpurs(const FDreamCityNetwork& Network, TArray<bool>& Gone, FDreamCityPipelineResult& Result)
	{
		const auto Live = [&Network, &Gone](const int32 Node)
		{
			TArray<FDreamCityNodeLink> Out;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (!Gone[Link.SubEdge] && IsRoad(Network, Link.SubEdge))
				{
					Out.Add(Link);
				}
			}
			return Out;
		};
		for (int32 Leaf = 0; Leaf < Network.Nodes.Num(); ++Leaf)
		{
			int32 Roads = 0;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Leaf].Links)
			{
				Roads += IsRoad(Network, Link.SubEdge) ? 1 : 0;
			}
			const TArray<FDreamCityNodeLink> Here = Live(Leaf);
			if (Roads < 2 || Here.Num() != 1)
			{
				continue;
			}
			TArray<int32> Chain;
			FDreamCityNodeLink Via = Here[0];
			while (IsLaid(Network, Via.SubEdge) && !Chain.Contains(Via.SubEdge))
			{
				const FDreamCitySubEdge& Edge = Network.SubEdges[Via.SubEdge];
				Chain.Add(Via.SubEdge);
				const int32 Next = OtherEnd(Edge, Via);
				const TArray<FDreamCityNodeLink> Onward = Live(Next);
				if (Next == Leaf || Onward.Num() != 2 || !IsFree(Network, Next))
				{
					break;
				}
				Via = Onward[0].SubEdge == Via.SubEdge ? Onward[1] : Onward[0];
			}
			if (Chain.IsEmpty())
			{
				continue;
			}
			for (const int32 Edge : Chain)
			{
				Gone[Edge] = true;
			}
			Result.Removed += Chain.Num();
		}
	}

	/** Whether the road SubEdge is of runs on through Node: another of its stretches, not gone, leaves the node too. */
	bool RunsThrough(const FDreamCityNetwork& Network, const int32 Node, const int32 SubEdge, const TArray<bool>& Gone)
	{
		const FDreamCityId& Parent = Network.SubEdges[SubEdge].Parent;
		return Network.Nodes[Node].Links.ContainsByPredicate([&Network, &Gone, SubEdge, &Parent](const FDreamCityNodeLink& Link)
		{
			return Link.SubEdge != SubEdge && !Gone[Link.SubEdge] && Network.SubEdges[Link.SubEdge].Parent == Parent;
		});
	}

	/**
	 * Conform's first half. At every node, of two neighbouring roads that leave less than MinAngle apart -- each measured
	 * towards where it runs Reach along, not to its first bend -- the one a fill laid goes (the lower class, then the
	 * narrower, then the shorter, then the larger identity, if both were): bent to run Reach straight at MinAngle from the other, and curve back
	 * onto where it ran, when that takes a turn of MaxTurn at most, the far side has the room, the road is long enough to
	 * spare the bend 45% of it and the bend crosses nothing; left out when it takes more or cannot be done. Two roads drawn by
	 * hand are left as they are drawn.
	 */
	void MeetSquarer(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const FDreamCityStreetSettings& Streets, TArray<bool>& Gone, FDreamCityPipelineResult& Result)
	{
		struct FAround
		{
			int32 SubEdge = INDEX_NONE;
			bool bLeaves = true;
			double Angle = 0;
		};
		// Each end of each road once: the sub-edge and whether it leaves the node, as one key.
		TSet<int64> Bent;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			TArray<FAround> Around;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (!Gone[Link.SubEdge] && IsRoad(Network, Link.SubEdge))
				{
					const FVector2D Direction = Approach(Network.SubEdges[Link.SubEdge], Link.bLeaves, Step.Reach);
					Around.Add({ Link.SubEdge, Link.bLeaves, Wrapped(FMath::Atan2(Direction.Y, Direction.X)) });
				}
			}
			TArray<TPair<int32, int32>> Excused;
			while (Around.Num() >= 2)
			{
				Around.Sort([&Network](const FAround& A, const FAround& B)
				{
					return A.Angle != B.Angle ? A.Angle < B.Angle : Network.SubEdges[A.SubEdge].Id < Network.SubEdges[B.SubEdge].Id;
				});
				const int32 Count = Around.Num();
				// Counter-clockwise from each road to the next.
				const auto GapAfter = [&Around, Count](const int32 Index)
				{
					const double Gap = Around[(Index + 1) % Count].Angle - Around[Index].Angle;
					return Gap > 0 ? Gap : Gap + UE_DOUBLE_TWO_PI;
				};
				int32 Narrowest = INDEX_NONE;
				double Smallest = Step.MinAngle - AngleSlack;
				for (int32 Index = 0; Index < Count; ++Index)
				{
					const int32 A = Around[Index].SubEdge;
					const int32 B = Around[(Index + 1) % Count].SubEdge;
					if (GapAfter(Index) < Smallest && !Excused.Contains(TPair<int32, int32>(FMath::Min(A, B), FMath::Max(A, B))))
					{
						Smallest = GapAfter(Index);
						Narrowest = Index;
					}
				}
				if (Narrowest == INDEX_NONE)
				{
					break;
				}
				const int32 First = Narrowest;
				const int32 Second = (Narrowest + 1) % Count;
				const bool bFirstLaid = IsLaid(Network, Around[First].SubEdge);
				const bool bSecondLaid = IsLaid(Network, Around[Second].SubEdge);
				if (!bFirstLaid && !bSecondLaid)
				{
					Excused.Emplace(FMath::Min(Around[First].SubEdge, Around[Second].SubEdge), FMath::Max(Around[First].SubEdge, Around[Second].SubEdge));
					continue;
				}
				// Of two a fill laid of one class, one running on through the node -- the road the other meets there -- stays: the
				// other ends at it, and is bent or left out, not a piece of the road it meets. Of two classes, the lower goes first.
				const bool bOneClass = Streets.ClassOf(Network.SubEdges[Around[First].SubEdge].Class).Rank == Streets.ClassOf(Network.SubEdges[Around[Second].SubEdge].Class).Rank;
				const bool bFirstThrough = RunsThrough(Network, Node, Around[First].SubEdge, Gone);
				const bool bSecondThrough = RunsThrough(Network, Node, Around[Second].SubEdge, Gone);
				const bool bBendFirst = bFirstLaid && bSecondLaid
					? (bOneClass && bFirstThrough != bSecondThrough ? bSecondThrough : GoesFirst(Network, Streets, Around[First].SubEdge, Around[Second].SubEdge))
					: bFirstLaid;
				const int32 Bender = bBendFirst ? First : Second;
				const int32 Other = bBendFirst ? Second : First;
				const FAround Road = Around[Bender];
				const int64 Key = static_cast<int64>(Road.SubEdge) * 2 + (Road.bLeaves ? 1 : 0);
				const double Gap = Smallest;
				const double Need = Step.MinAngle - Gap;

				// Away from the other road, no further than halfway across the gap on the bender's far side.
				const double Far = Count == 2 ? UE_DOUBLE_TWO_PI - Gap : (bBendFirst ? GapAfter((Bender + Count - 1) % Count) : GapAfter(Bender));
				const double Room = FMath::Max((Far - Gap) * 0.5, 0.0);
				bool bMade = false;
				FDreamCitySubEdge& Edge = Network.SubEdges[Road.SubEdge];
				// Straight for Reach, as far as its junction asks of it, then curving back onto where it ran: bent over less than
				// that its junction would be shaped for the way the road goes further on, and the bend would be for nothing.
				const double BendReach = Step.Reach / BendLeadShare;
				if (Need <= Step.MaxTurn + AngleSlack && Need <= Room && !Bent.Contains(Key) && BendReach <= Length2D(Edge.Points) * 0.45)
				{
					const TArray<FVector> Original = Edge.Points;
					TArray<FVector> FromNode = Original;
					if (!Road.bLeaves)
					{
						Algo::Reverse(FromNode);
					}
					const double Angle = Road.Angle + (bBendFirst ? -Need : Need);
					TArray<FVector> Points = Bend(FromNode, FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)), BendReach, BendLeadShare);
					if (!Road.bLeaves)
					{
						Algo::Reverse(Points);
					}
					Edge.Points = MoveTemp(Points);
					const FVector2D Chord = Approach(Edge, Road.bLeaves, Step.Reach);
					const double Now = Wrapped(FMath::Atan2(Chord.Y, Chord.X));
					const double NewGap = bBendFirst ? Wrapped(Around[Other].Angle - Now) : Wrapped(Now - Around[Other].Angle);
					if (NewGap >= Step.MinAngle - AngleSlack && NewGap < UE_DOUBLE_PI && CrossingAny(Network, { Road.SubEdge }).IsEmpty())
					{
						Around[Bender].Angle = Now;
						bMade = true;
					}
					else
					{
						Edge.Points = Original;
					}
				}
				if (bMade)
				{
					Bent.Add(Key);
					++Result.Moved;
					continue;
				}
				Gone[Road.SubEdge] = true;
				++Result.Removed;
				Around.RemoveAll([&Road](const FAround& Item) { return Item.SubEdge == Road.SubEdge; });
				Excused.Reset();
			}
		}
	}

	/** Two roads end at Point, both of them: they meet at a node there. */
	bool MeetAt(const FDreamCitySubEdge& A, const FDreamCitySubEdge& B, const FVector2D& Point)
	{
		const auto EndsAt = [&Point](const FDreamCitySubEdge& Edge)
		{
			return Edge.Points.Num() >= 2 && (FVector2D(Edge.Points[0]).Equals(Point, 1.0) || FVector2D(Edge.Points.Last()).Equals(Point, 1.0));
		};
		return EndsAt(A) && EndsAt(B);
	}

	/**
	 * Conform's second half: a road a fill laid goes when it runs nearly parallel to a road drawn by hand -- within MinAngle
	 * less MaxTurn of its direction -- nearer than the two surfaces and Clearance more, for MinAlongside or more of its length;
	 * and so does a dead end a fill laid that runs so along another road a fill laid, their surfaces meeting -- one of two
	 * fills' streets come together, which neither crosses nor joins. Near the other only at the other's end, at a node the two
	 * meet at, it is not alongside it there. With no Clearance, none goes.
	 */
	void KeepClear(const FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, TArray<bool>& Gone, FDreamCityPipelineResult& Result)
	{
		if (Step.Clearance <= 0)
		{
			return;
		}
		constexpr double Cell = 5000.0;
		struct FHost
		{
			FVector2D A = FVector2D::ZeroVector;
			FVector2D B = FVector2D::ZeroVector;
			FVector2D Direction = FVector2D::ZeroVector;
			double Half = 0;
			int32 Layer = 0;
			int32 SubEdge = INDEX_NONE;
			bool bLaid = false;
		};
		const auto CellOf = [](const FVector2D& Point) { return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell)); };
		TArray<FHost> Hosts;
		TMap<FIntPoint, TArray<int32>> Buckets;
		double LargestHalf = 0;
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			if (Gone[Index] || !IsRoad(Network, Index))
			{
				continue;
			}
			for (int32 Point = 1; Point < Edge.Points.Num(); ++Point)
			{
				FHost& Host = Hosts.AddDefaulted_GetRef();
				Host.A = FVector2D(Edge.Points[Point - 1]);
				Host.B = FVector2D(Edge.Points[Point]);
				Host.Direction = (Host.B - Host.A).GetSafeNormal();
				Host.Half = Edge.Width * 0.5 + Edge.Sidewalk;
				Host.Layer = Edge.Layer;
				Host.SubEdge = Index;
				Host.bLaid = IsLaid(Network, Index);
				LargestHalf = FMath::Max(LargestHalf, Host.Half);
				const FIntPoint Min = CellOf(FVector2D(FMath::Min(Host.A.X, Host.B.X), FMath::Min(Host.A.Y, Host.B.Y)));
				const FIntPoint Max = CellOf(FVector2D(FMath::Max(Host.A.X, Host.B.X), FMath::Max(Host.A.Y, Host.B.Y)));
				for (int32 X = Min.X; X <= Max.X; ++X)
				{
					for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
					{
						Buckets.FindOrAdd(FIntPoint(X, Y)).Add(Hosts.Num() - 1);
					}
				}
			}
		}
		if (Hosts.IsEmpty())
		{
			return;
		}
		const double SineLimit = FMath::Sin(FMath::Max(Step.MinAngle - Step.MaxTurn, 0.0));
		const auto RoadsAt = [&Network, &Gone](const int32 Node)
		{
			int32 Roads = 0;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				Roads += !Gone[Link.SubEdge] && IsRoad(Network, Link.SubEdge) ? 1 : 0;
			}
			return Roads;
		};
		for (int32 Index = 0; Index < Network.SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			if (Gone[Index] || !IsLaid(Network, Index))
			{
				continue;
			}
			const bool bDeadEnd = Edge.StartNode != Edge.EndNode && (RoadsAt(Edge.StartNode) == 1 || RoadsAt(Edge.EndNode) == 1);
			const double Half = Edge.Width * 0.5 + Edge.Sidewalk;
			const double Reach = Half + LargestHalf + Step.Clearance;
			double Alongside = 0;
			for (int32 Point = 1; Point < Edge.Points.Num(); ++Point)
			{
				const FVector2D A(Edge.Points[Point - 1]);
				const FVector2D B(Edge.Points[Point]);
				const double Span = FVector2D::Distance(A, B);
				if (Span <= 0)
				{
					continue;
				}
				const FVector2D Direction = (B - A) / Span;
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Span / AlongsideStep));
				for (int32 Sample = 0; Sample < Steps; ++Sample)
				{
					const FVector2D At = A + Direction * (Span * (Sample + 0.5) / Steps);
					const FIntPoint Min = CellOf(At - FVector2D(Reach, Reach));
					const FIntPoint Max = CellOf(At + FVector2D(Reach, Reach));
					bool bAlongside = false;
					for (int32 X = Min.X; X <= Max.X && !bAlongside; ++X)
					{
						for (int32 Y = Min.Y; Y <= Max.Y && !bAlongside; ++Y)
						{
							const TArray<int32>* Near = Buckets.Find(FIntPoint(X, Y));
							for (int32 Candidate = 0; Near && Candidate < Near->Num() && !bAlongside; ++Candidate)
							{
								const FHost& Host = Hosts[(*Near)[Candidate]];
								if (Host.Layer != Edge.Layer || FMath::Abs(Cross(Direction, Host.Direction)) > SineLimit || Host.SubEdge == Index || Gone[Host.SubEdge]
									|| (Host.bLaid && !bDeadEnd))
								{
									continue;
								}
								const FVector2D Along = Host.B - Host.A;
								const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(At - Host.A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
								// Nearest the end of the other where the two meet, it is near it only for leaving the node it does: how two
								// roads leave a node is MeetSquarer's to settle, and two leaving it nearly opposite -- their lines a few degrees
								// apart, the roads near half a turn -- run alongside nothing.
								const FVector2D Nearest = Host.A + Along * T;
								if ((T <= 0.0 || T >= 1.0) && MeetAt(Network.SubEdges[Host.SubEdge], Edge, Nearest))
								{
									continue;
								}
								bAlongside = FVector2D::Distance(At, Nearest) < Half + Host.Half + (Host.bLaid ? 0.0 : Step.Clearance);
							}
						}
					}
					Alongside += bAlongside ? Span / Steps : 0.0;
				}
			}
			if (Alongside >= MinAlongside)
			{
				Gone[Index] = true;
				++Result.Removed;
			}
		}
	}

	/** Conform's stubs: each dead end a fill laid that is shorter than MinLength goes, where it ends at a junction, or all of a road
	 *  that is loose. The dead ends this leaves are not taken in turn. */
	void DropStubs(const FDreamCityNetwork& Network, const double MinLength, TArray<bool>& Gone, FDreamCityPipelineResult& Result)
	{
		for (int32 Leaf = 0; Leaf < Network.Nodes.Num(); ++Leaf)
		{
			int32 Live = INDEX_NONE;
			int32 Roads = 0;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Leaf].Links)
			{
				if (!Gone[Link.SubEdge] && IsRoad(Network, Link.SubEdge))
				{
					Live = Link.SubEdge;
					++Roads;
				}
			}
			if (Roads == 1 && IsLaid(Network, Live) && Network.SubEdges[Live].StartNode != Network.SubEdges[Live].EndNode && Length2D(Network.SubEdges[Live].Points) < MinLength)
			{
				Gone[Live] = true;
				++Result.Removed;
			}
		}
	}

	/**
	 * Conform: roads a fill laid that meet another at too sharp an angle are bent or left out, those that run alongside a road
	 * drawn by hand are left out, the dead ends that leaves go with them, and so do stubs shorter than MinLength.
	 */
	void Conform(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const FDreamCityStreetSettings& Streets, FDreamCityPipelineResult& Result)
	{
		TArray<bool> Gone;
		Gone.Init(false, Network.SubEdges.Num());
		if (Step.MinAngle > 0)
		{
			MeetSquarer(Network, Step, Streets, Gone, Result);
		}
		KeepClear(Network, Step, Gone, Result);
		DropSpurs(Network, Gone, Result);
		if (Step.MinLength > 0)
		{
			DropStubs(Network, Step.MinLength, Gone, Result);
		}
		Compact(Network, Gone);
		DreamCity::LinkNodes(Network);
	}

	/**
	 * JunctionRoom: while junctions that may not be merged need more of the road between them than it has, the roads
	 * JunctionsToPart names go, and the dead ends that leaves with them.
	 */
	void JunctionRoom(FDreamCityNetwork& Network, const FDreamCityPipelineStep& Step, const FDreamCityStreetSettings& Streets, FDreamCityPipelineResult& Result)
	{
		for (int32 Round = 0; Round < 8; ++Round)
		{
			const TArray<int32> Victims = DreamCity::JunctionsToPart(Network, Streets, Step.Slack);
			if (Victims.IsEmpty())
			{
				break;
			}
			Result.Removed += DreamCity::RemoveSubEdges(Network, Victims);
		}
	}
}

namespace DreamCity
{
	FDreamCityPipelineResult RefineNetwork(FDreamCityNetwork& Network, const FDreamCityPipeline& Pipeline, const FDreamCityStreetSettings& Streets)
	{
		using namespace DreamCityPipelinePrivate;

		FDreamCityPipelineResult Result;
		for (int32 Index = 0; Index < Pipeline.Steps.Num(); ++Index)
		{
			const FDreamCityPipelineStep& Step = Pipeline.Steps[Index];
			switch (Step.Op)
			{
			case EDreamCityPipelineOp::MinAngle:
			{
				// Two roads drawn by hand too close are left to a Realign told Hand that comes after, which says what it cannot bend.
				bool bLeftToRealign = false;
				for (int32 Later = Index + 1; Later < Pipeline.Steps.Num(); ++Later)
				{
					const FDreamCityPipelineStep& Next = Pipeline.Steps[Later];
					bLeftToRealign |= Next.Op == EDreamCityPipelineOp::Realign && Next.bHand && Next.MinAngle >= Step.MinAngle;
				}
				KeepApart(Network, Step, Streets, bLeftToRealign, Result);
				break;
			}
			case EDreamCityPipelineOp::RemoveLeaves:
				RemoveLeaves(Network, Step, Result);
				break;
			case EDreamCityPipelineOp::Spanning:
				Span(Network, Step, Result);
				break;
			case EDreamCityPipelineOp::Thin:
				Thin(Network, Result);
				break;
			case EDreamCityPipelineOp::Straighten:
				Straighten(Network, Step, Result);
				break;
			case EDreamCityPipelineOp::Smooth:
				Smooth(Network, Step, Result);
				break;
			case EDreamCityPipelineOp::JunctionSpacing:
				SpaceJunctions(Network, Step, Streets, Result);
				break;
			case EDreamCityPipelineOp::Realign:
				Realign(Network, Step, Streets, Result);
				break;
			case EDreamCityPipelineOp::Conform:
				Conform(Network, Step, Streets, Result);
				break;
			case EDreamCityPipelineOp::JunctionRoom:
				JunctionRoom(Network, Step, Streets, Result);
				break;
			}
		}
		return Result;
	}

	int32 RemoveSubEdges(FDreamCityNetwork& Network, const TArray<int32>& SubEdges)
	{
		using namespace DreamCityPipelinePrivate;

		TArray<bool> Gone;
		Gone.Init(false, Network.SubEdges.Num());
		for (const int32 SubEdge : SubEdges)
		{
			Gone[SubEdge] = true;
		}
		FDreamCityPipelineResult Result;
		Result.Removed = SubEdges.Num();
		DropSpurs(Network, Gone, Result);
		Compact(Network, Gone);
		return Result.Removed;
	}

	int32 SlideOverlaps(FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const FDreamCityStreets& Streets, const double Slack,
		TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityPipelinePrivate;

		// The road on beyond keeps what its junctions ask of it, and the slack.
		const auto KeepOf = [&Network, &Streets, Slack](const int32 Beyond)
		{
			return Streets.Spare.IsValidIndex(Beyond) ? Length2D(Network.SubEdges[Beyond].Points) - Streets.Spare[Beyond] + Slack : TNumericLimits<double>::Max();
		};
		TSet<int32> Moved;
		int32 Slid = 0;
		const int32 Num = FMath::Min(Streets.Overlaps.Num(), Network.SubEdges.Num());
		for (int32 SubEdge = 0; SubEdge < Num; ++SubEdge)
		{
			const int32 Start = Network.SubEdges[SubEdge].StartNode;
			const int32 End = Network.SubEdges[SubEdge].EndNode;
			if (Streets.Overlaps[SubEdge] <= Slack || !IsRoad(Network, SubEdge) || Start == End || Moved.Contains(Start) || Moved.Contains(End))
			{
				continue;
			}
			if (SlideApart(Network, Settings, SubEdge, Streets.Overlaps[SubEdge] + Slack, KeepOf, nullptr, OutDiagnostics))
			{
				Moved.Add(Start);
				Moved.Add(End);
				++Slid;
			}
		}
		return Slid;
	}

	FDreamCityPipelineStep DefaultConform()
	{
		FDreamCityPipelineStep Step;
		Step.Op = EDreamCityPipelineOp::Conform;
		Step.MinAngle = FMath::DegreesToRadians(40.0);
		Step.MinLength = 800.0;
		return Step;
	}

	FDreamCityPipeline WithDefaultSteps(const FDreamCityPipeline& Pipeline)
	{
		const auto Names = [&Pipeline](const EDreamCityPipelineOp Op)
		{
			return Pipeline.Steps.ContainsByPredicate([Op](const FDreamCityPipelineStep& Step) { return Step.Op == Op; });
		};
		FDreamCityPipeline Out;
		if (!Names(EDreamCityPipelineOp::Conform))
		{
			Out.Steps.Add(DefaultConform());
		}
		Out.Steps.Append(Pipeline.Steps);
		if (!Names(EDreamCityPipelineOp::JunctionRoom))
		{
			FDreamCityPipelineStep& Step = Out.Steps.AddDefaulted_GetRef();
			Step.Op = EDreamCityPipelineOp::JunctionRoom;
		}
		return Out;
	}
}
