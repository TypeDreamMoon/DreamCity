// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNamedStreets.h"

#include "Algo/Reverse.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityRoadNetwork.h"

namespace DreamCityNamedStreetsPrivate
{
	/** A road's direction at an end is read this far along it, cm, past the kinks a junction's shaping leaves. */
	constexpr double Reach = 200.0;

	/** An end of a parent edge, at a node. */
	struct FEnd
	{
		int32 Parent = INDEX_NONE;
		bool bStart = true;
		int32 Node = INDEX_NONE;
		/** Leaving the node along the road. */
		FVector2D Direction = FVector2D::ZeroVector;
	};

	FVector2D Flat(const FVector& Point)
	{
		return FVector2D(Point.X, Point.Y);
	}

	/** The direction a road leaves its end in, read Reach along it, or at its far end where it is shorter. */
	FVector2D Leaving(const TArray<FVector>& Points, const bool bStart)
	{
		const int32 Count = Points.Num();
		const FVector2D From = Flat(Points[bStart ? 0 : Count - 1]);
		FVector2D To = Flat(Points[bStart ? Count - 1 : 0]);
		double Walked = 0;
		for (int32 Step = 1; Step < Count; ++Step)
		{
			const FVector2D A = Flat(Points[bStart ? Step - 1 : Count - Step]);
			const FVector2D B = Flat(Points[bStart ? Step : Count - 1 - Step]);
			Walked += FVector2D::Distance(A, B);
			if (Walked >= Reach)
			{
				To = B;
				break;
			}
		}
		return (To - From).GetSafeNormal();
	}

	double Length(const TArray<FVector>& Points)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(Flat(Points[Index - 1]), Flat(Points[Index]));
		}
		return Sum;
	}

	/** How far a road turns going on from one end into another at the same node, degrees: 0 straight on. */
	double Turn(const FEnd& A, const FEnd& B)
	{
		const double Cos = FMath::Clamp(FVector2D::DotProduct(A.Direction, -B.Direction), -1.0, 1.0);
		return FMath::RadiansToDegrees(FMath::Acos(Cos));
	}

	bool IsRoad(const FDreamCityParentEdge& Parent)
	{
		return Parent.Kind == EDreamCityRoadKind::Road && Parent.Points.Num() >= 2;
	}
}

namespace DreamCity::NamedStreets
{
	TArray<FDreamCityNamedStreet> Chain(const FDreamCityNetwork& Network, const bool bRecordRecipes, TArray<FDreamCityIdentityRecord>* Records, const FVector2D& From)
	{
		using namespace DreamCityNamedStreetsPrivate;

		// Each road's sub-edges. Its ends are the nodes one of them alone reaches -- by the network's links, not where its points
		// were drawn: merging junctions moves a node off the end a road was drawn to, and keeps the road at it.
		TArray<TArray<int32>> SubEdgesOf;
		SubEdgesOf.SetNum(Network.ParentEdges.Num());
		for (int32 Sub = 0; Sub < Network.SubEdges.Num(); ++Sub)
		{
			const int32 Parent = Network.SubEdges[Sub].ParentIndex;
			if (SubEdgesOf.IsValidIndex(Parent))
			{
				SubEdgesOf[Parent].Add(Sub);
			}
		}

		// The ends of the fills' open roads at each node.
		TMap<int32, TArray<FEnd>> EndsAt;
		for (int32 Parent = 0; Parent < Network.ParentEdges.Num(); ++Parent)
		{
			const FDreamCityParentEdge& Edge = Network.ParentEdges[Parent];
			if (!IsRoad(Edge) || Edge.Source.IsValid() || Edge.bClosed)
			{
				continue;
			}
			TMap<int32, int32> Reached;
			for (const int32 Sub : SubEdgesOf[Parent])
			{
				++Reached.FindOrAdd(Network.SubEdges[Sub].StartNode);
				++Reached.FindOrAdd(Network.SubEdges[Sub].EndNode);
			}
			TArray<int32, TInlineAllocator<2>> Ends;
			for (const TPair<int32, int32>& Node : Reached)
			{
				if (Node.Value == 1 && Network.Nodes.IsValidIndex(Node.Key))
				{
					Ends.Add(Node.Key);
				}
			}
			if (Ends.Num() != 2)
			{
				continue;
			}
			// Which end is the road's start: the one nearer where it was drawn from.
			const FVector2D DrawnStart = Flat(Edge.Points[0]);
			if (FVector2D::DistSquared(Flat(Network.Nodes[Ends[1]].Position), DrawnStart) < FVector2D::DistSquared(Flat(Network.Nodes[Ends[0]].Position), DrawnStart))
			{
				Swap(Ends[0], Ends[1]);
			}
			for (int32 Which = 0; Which < 2; ++Which)
			{
				const int32 Node = Ends[Which];
				for (const int32 Sub : SubEdgesOf[Parent])
				{
					const FDreamCitySubEdge& Piece = Network.SubEdges[Sub];
					if ((Piece.StartNode == Node || Piece.EndNode == Node) && Piece.Points.Num() >= 2)
					{
						EndsAt.FindOrAdd(Node).Add({ Parent, Which == 0, Node, Leaving(Piece.Points, Piece.StartNode == Node) });
						break;
					}
				}
			}
		}

		// At each node, two ends run on into each other where they are of one class, each the straightest way on for the
		// other, turning no more than MaxTurn; of two ways on as straight, the one of the smaller parent edge.
		TMap<TPair<int32, bool>, TPair<int32, bool>> Next;
		TArray<int32> Nodes;
		EndsAt.GetKeys(Nodes);
		Nodes.Sort();
		for (const int32 Node : Nodes)
		{
			const TArray<FEnd>& Ends = EndsAt[Node];
			const auto Best = [&](const int32 Of)
			{
				int32 Found = INDEX_NONE;
				double FoundTurn = MaxTurn;
				for (int32 Other = 0; Other < Ends.Num(); ++Other)
				{
					if (Other == Of || Ends[Other].Parent == Ends[Of].Parent
						|| Network.ParentEdges[Ends[Other].Parent].Class != Network.ParentEdges[Ends[Of].Parent].Class)
					{
						continue;
					}
					const double Here = Turn(Ends[Of], Ends[Other]);
					const bool bBetter = Found == INDEX_NONE ? Here <= FoundTurn
						: Here < FoundTurn - UE_KINDA_SMALL_NUMBER
							|| (Here <= FoundTurn + UE_KINDA_SMALL_NUMBER && Network.ParentEdges[Ends[Other].Parent].Id < Network.ParentEdges[Ends[Found].Parent].Id);
					if (bBetter)
					{
						Found = Other;
						FoundTurn = Here;
					}
				}
				return Found;
			};
			for (int32 Each = 0; Each < Ends.Num(); ++Each)
			{
				const int32 Other = Best(Each);
				if (Other != INDEX_NONE && Other > Each && Best(Other) == Each)
				{
					Next.Add({ Ends[Each].Parent, Ends[Each].bStart }, { Ends[Other].Parent, Ends[Other].bStart });
					Next.Add({ Ends[Other].Parent, Ends[Other].bStart }, { Ends[Each].Parent, Ends[Each].bStart });
				}
			}
		}

		TArray<FDreamCityNamedStreet> Streets;
		TArray<bool> Taken;
		Taken.Init(false, Network.ParentEdges.Num());
		const auto Finish = [&](FDreamCityNamedStreet& Street)
		{
			const DreamCityIds::FMade Made = DreamCityIds::Street(Street.Anchor, bRecordRecipes);
			Street.Id = Made.Id;
			if (Records)
			{
				Records->Add(DreamCityIds::Record(Made, Street.Anchor));
			}
			for (const int32 Parent : Street.Parents)
			{
				Street.Length += Length(Network.ParentEdges[Parent].Points);
			}
		};

		// Each road drawn by hand, and each closed road a fill laid, is a street of its own.
		for (int32 Parent = 0; Parent < Network.ParentEdges.Num(); ++Parent)
		{
			const FDreamCityParentEdge& Edge = Network.ParentEdges[Parent];
			if (!IsRoad(Edge) || (!Edge.Source.IsValid() && !Edge.bClosed))
			{
				continue;
			}
			Taken[Parent] = true;
			FDreamCityNamedStreet& Street = Streets.AddDefaulted_GetRef();
			Street.Anchor = Edge.Id;
			Street.Class = Edge.Class;
			Street.bDrawn = Edge.Source.IsValid();
			Street.Parents.Add(Parent);
			const FVector2D First = Flat(Edge.Points[0]);
			const FVector2D Last = Flat(Edge.Points.Last());
			const bool bForward = Edge.bClosed || FVector2D::DistSquared(First, From) <= FVector2D::DistSquared(Last, From);
			Street.Forward.Add(bForward);
			Street.Start = bForward ? First : Last;
			Finish(Street);
		}

		// The fills' roads, walked end to end: from an end nothing runs on from, else -- all of it a loop -- from its smallest
		// parent edge's start.
		const auto Walk = [&](int32 Parent, bool bFromStart, FDreamCityNamedStreet& Street)
		{
			while (Parent != INDEX_NONE && !Taken[Parent])
			{
				Taken[Parent] = true;
				Street.Parents.Add(Parent);
				Street.Forward.Add(bFromStart);
				const TPair<int32, bool>* On = Next.Find({ Parent, !bFromStart });
				if (!On)
				{
					break;
				}
				Parent = On->Key;
				bFromStart = On->Value;
			}
		};
		TArray<int32> Order;
		for (int32 Parent = 0; Parent < Network.ParentEdges.Num(); ++Parent)
		{
			if (!Taken[Parent] && IsRoad(Network.ParentEdges[Parent]))
			{
				Order.Add(Parent);
			}
		}
		Order.Sort([&Network](const int32 A, const int32 B) { return Network.ParentEdges[A].Id < Network.ParentEdges[B].Id; });
		// Open chains first, from their ends; then what is left are loops.
		for (const bool bLoops : { false, true })
		{
			for (const int32 Parent : Order)
			{
				if (Taken[Parent])
				{
					continue;
				}
				const bool bStartFree = !Next.Contains({ Parent, true });
				const bool bEndFree = !Next.Contains({ Parent, false });
				if (!bLoops && !bStartFree && !bEndFree)
				{
					continue;
				}
				FDreamCityNamedStreet Street;
				Street.Class = Network.ParentEdges[Parent].Class;
				Walk(Parent, bLoops || bStartFree, Street);
				Street.Anchor = Network.ParentEdges[Street.Parents[0]].Id;
				for (const int32 Each : Street.Parents)
				{
					if (Network.ParentEdges[Each].Id < Street.Anchor)
					{
						Street.Anchor = Network.ParentEdges[Each].Id;
					}
				}
				// It starts at the end nearer the city's origin, or where it numbers its streets from: walked the other way where its
				// far end is nearer.
				const FDreamCityParentEdge& FirstEdge = Network.ParentEdges[Street.Parents[0]];
				const FDreamCityParentEdge& LastEdge = Network.ParentEdges[Street.Parents.Last()];
				const FVector2D Begin = Flat(Street.Forward[0] ? FirstEdge.Points[0] : FirstEdge.Points.Last());
				const FVector2D End = Flat(Street.Forward.Last() ? LastEdge.Points.Last() : LastEdge.Points[0]);
				if (!bLoops && FVector2D::DistSquared(End, From) < FVector2D::DistSquared(Begin, From))
				{
					Algo::Reverse(Street.Parents);
					Algo::Reverse(Street.Forward);
					for (bool& bForward : Street.Forward)
					{
						bForward = !bForward;
					}
				}
				const FDreamCityParentEdge& Head = Network.ParentEdges[Street.Parents[0]];
				Street.Start = Flat(Street.Forward[0] ? Head.Points[0] : Head.Points.Last());
				Finish(Street);
				Streets.Add(MoveTemp(Street));
			}
		}

		Streets.Sort([](const FDreamCityNamedStreet& A, const FDreamCityNamedStreet& B) { return A.Id < B.Id; });
		return Streets;
	}

	int32 StreetOf(const TConstArrayView<FDreamCityNamedStreet> Streets, const int32 ParentEdge)
	{
		for (int32 Index = 0; Index < Streets.Num(); ++Index)
		{
			if (Streets[Index].Parents.Contains(ParentEdge))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}
}
