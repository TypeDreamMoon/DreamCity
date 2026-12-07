// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTraffic.h"

#include "Algo/AnyOf.h"
#include "DreamCityCity.h"
#include "DreamCityDecks.h"
#include "DreamCityGeometry.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"

namespace DreamCityTrafficPrivate
{
	/** How long a parking spot is, and how far the first and last keep from the ends of their strip, cm. */
	constexpr double ParkingSpot = 600.0;

	/** How near a sidewalk a way for people on foot that ends in nothing has to end to step onto it: in plan, and in height, cm. */
	constexpr double LandingReach = 300.0;
	constexpr double LandingHeight = 150.0;
	constexpr double ParkingMargin = 100.0;

	/** No car parks closer than this before or after a crossing between the junctions, cm. */
	constexpr double MidblockParkingClear = 500.0;

	/** How near the end of the way it serves a lift has to stand, cm. */
	constexpr double LiftReach = 150.0;

	/** Within this of carrying on, a movement goes straight. */
	const double StraightAngle = FMath::DegreesToRadians(30.0);

	/** Seen driving In, which way Out turns. In Unreal's world a road along +X has +Y on its right. */
	EDreamCityTurn TurnOf(const FVector2D& In, const FVector2D& Out)
	{
		const double Angle = FMath::Atan2(In.X * Out.Y - In.Y * Out.X, In.Dot(Out));
		if (FMath::Abs(Angle) <= StraightAngle)
		{
			return EDreamCityTurn::Straight;
		}
		return Angle > 0 ? EDreamCityTurn::Right : EDreamCityTurn::Left;
	}

	/** Which side Out leaves In to, however little it turns. */
	EDreamCityTurn SideOf(const FVector2D& In, const FVector2D& Out)
	{
		return In.X * Out.Y - In.Y * Out.X > 0 ? EDreamCityTurn::Right : EDreamCityTurn::Left;
	}

	FVector2D Heading(const FVector& From, const FVector& To)
	{
		return FVector2D(To - From).GetSafeNormal();
	}

	/** One road at a node: the lanes coming in along it and going out along it, each by ordinal. */
	struct FLeg
	{
		int32 Edge = INDEX_NONE;
		bool bLeaves = true;

		/** Of a class with controlled access, a freeway's. */
		bool bControlled = false;
		TArray<int32> In;
		TArray<int32> Out;

		/** Its bus lanes, left out of In and Out: INDEX_NONE where it has none. */
		int32 BusIn = INDEX_NONE;
		int32 BusOut = INDEX_NONE;
	};

	FDreamCityDiagnostic Warning(const TCHAR* Code, FString Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Said;
		Said.Code = Code;
		Said.Severity = EDreamCityDiagnosticSeverity::Warning;
		Said.Message = MoveTemp(Message);
		Said.Ids = MoveTemp(Ids);
		return Said;
	}

	/** The walk node at one end of one side of a road: End 0 at its start, 1 at its end; Side 0 on its left, 1 on its right. */
	int32 KeyOf(const int32 Edge, const int32 End, const int32 Side)
	{
		return Edge * 4 + End * 2 + Side;
	}
}

int32 FDreamCityTraffic::FindLane(const FDreamCityId& Id) const
{
	return Lanes.IndexOfByPredicate([&Id](const FDreamCityLane& Lane) { return Lane.Id == Id; });
}

TArray<FVector> FDreamCityTraffic::PathOf(const FDreamCityMovement& Movement, const int32 Points) const
{
	TArray<FVector> Path;
	if (!Lanes.IsValidIndex(Movement.From) || !Lanes.IsValidIndex(Movement.To))
	{
		return Path;
	}
	const TArray<FVector>& From = Lanes[Movement.From].Points;
	const TArray<FVector>& To = Lanes[Movement.To].Points;
	if (From.Num() < 2 || To.Num() < 2)
	{
		return Path;
	}
	const FVector P0 = From.Last();
	const FVector P3 = To[0];
	const FVector D0 = (From.Last() - From[From.Num() - 2]).GetSafeNormal();
	const FVector D3 = (To[1] - To[0]).GetSafeNormal();
	const int32 Count = FMath::Max(Points, 2);

	// A turn: on along the one lane's way, round the widest arc that meets both ways, and on along the other's to its start --
	// as wide a turn as the junction leaves room for, so the tightest bend of it is no tighter than it need be.
	const FVector2D Way0 = FVector2D(D0).GetSafeNormal();
	const FVector2D Way3 = FVector2D(D3).GetSafeNormal();
	const double Turning = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(Way0, Way3), -1.0, 1.0));
	const double Across = FVector2D::CrossProduct(Way0, Way3);
	if ((Movement.Turn == EDreamCityTurn::Left || Movement.Turn == EDreamCityTurn::Right) && Turning > FMath::DegreesToRadians(10.0)
		&& Turning < FMath::DegreesToRadians(170.0) && FMath::Abs(Across) > UE_KINDA_SMALL_NUMBER)
	{
		// Where the two ways cross: Ahead along the first from its end, Behind back along the second from its start.
		const FVector2D Gap = FVector2D(P3) - FVector2D(P0);
		const double Ahead = FVector2D::CrossProduct(Gap, Way3) / Across;
		const double Behind = FVector2D::CrossProduct(Way0, Gap) / Across;
		if (Ahead > 0.0 && Behind > 0.0)
		{
			const FVector2D Corner = FVector2D(P0) + Way0 * Ahead;
			const double Tangent = FMath::Min(Ahead, Behind);
			const double Radius = Tangent / FMath::Tan(Turning * 0.5);
			const FVector2D Into = Corner - Way0 * Tangent;
			const double Side = Across > 0.0 ? 1.0 : -1.0;
			const FVector2D Centre = Into + FVector2D(-Way0.Y, Way0.X) * (Side * Radius);
			const double Before = Ahead - Tangent;
			const double Round = Radius * Turning;
			const double After = Behind - Tangent;
			const double Total = Before + Round + After;
			Path.Reserve(Count);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const double Along = Total * Index / (Count - 1);
				FVector2D At;
				if (Along <= Before)
				{
					At = FVector2D(P0) + Way0 * Along;
				}
				else if (Along <= Before + Round)
				{
					At = Centre + (Into - Centre).GetRotated(FMath::RadiansToDegrees(Side * (Along - Before) / Radius));
				}
				else
				{
					At = Corner + Way3 * (Tangent + Along - Before - Round);
				}
				Path.Add(FVector(At, FMath::Lerp(P0.Z, P3.Z, Total > 0.0 ? Along / Total : 0.0)));
			}
			Path.Last() = P3;
			return Path;
		}
	}

	// Else a cubic leaving the one lane and joining the other along their own directions; a turn back at a dead end swings out
	// a little to make its loop.
	const double Reach = FMath::Max(FVector::Dist(P0, P3), 500.0) / 3.0 * (Movement.Turn == EDreamCityTurn::UTurn ? 2.0 : 1.0);
	const FVector P1 = P0 + D0 * Reach;
	const FVector P2 = P3 - D3 * Reach;
	Path.Reserve(Count);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const double T = double(Index) / (Count - 1);
		const double U = 1.0 - T;
		Path.Add(P0 * (U * U * U) + P1 * (3.0 * U * U * T) + P2 * (3.0 * U * T * T) + P3 * (T * T * T));
	}
	return Path;
}

namespace DreamCity
{
	FDreamCityTrafficResult BuildTraffic(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, const bool bKeepRight, const TConstArrayView<FName> Controlled,
		const TConstArrayView<FDreamCityDeck> Decks, const TConstArrayView<FDreamCityLift> Lifts)
	{
		using namespace DreamCityTrafficPrivate;
		FDreamCityTrafficResult Result;
		FDreamCityTraffic& Out = Result.Traffic;
		const int32 NumEdges = Network.SubEdges.Num();
		const int32 NumNodes = Network.Nodes.Num();

		const auto IsRoad = [&Network](const int32 Edge)
		{
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			return Network.ParentEdges.IsValidIndex(Sub.ParentIndex) && Network.ParentEdges[Sub.ParentIndex].Kind == EDreamCityRoadKind::Road;
		};

		// Where the city's boundary runs through a node, traffic comes in and goes out.
		TArray<bool> OnBoundary;
		OnBoundary.Init(false, NumNodes);
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			for (const FDreamCityId& Parent : Network.Nodes[Node].Parents)
			{
				const int32 Found = Network.FindParentEdge(Parent);
				OnBoundary[Node] |= Found != INDEX_NONE && Network.ParentEdges[Found].Kind == EDreamCityRoadKind::Boundary;
			}
		}

		// The lanes, road by road.
		TArray<TArray<int32>> LanesOf;
		LanesOf.SetNum(NumEdges);
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (!IsRoad(Edge) || !Streets.Roads.IsValidIndex(Edge))
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			for (const FDreamCityRoadLane& Road : Streets.Roads[Edge].Lanes)
			{
				if (Road.Points.Num() < 2)
				{
					continue;
				}
				const int32 Index = Out.Lanes.AddDefaulted();
				FDreamCityLane& Lane = Out.Lanes[Index];
				Lane.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Sub.Id).Int(Road.bForward ? 1 : 0).Int(Road.Ordinal).Build();
				Lane.SubEdge = Sub.Id;
				Lane.bForward = Road.bForward;
				Lane.Ordinal = Road.Ordinal;
				Lane.Width = Road.Width;
				Lane.Layer = Sub.Layer;
				Lane.Points = Road.Points;
				Lane.StopBack = Road.StopBack;
				Lane.FromNode = Road.bForward ? Sub.StartNode : Sub.EndNode;
				Lane.ToNode = Road.bForward ? Sub.EndNode : Sub.StartNode;
				Lane.bFromBoundary = OnBoundary.IsValidIndex(Lane.FromNode) && OnBoundary[Lane.FromNode];
				Lane.bToBoundary = OnBoundary.IsValidIndex(Lane.ToNode) && OnBoundary[Lane.ToNode];
				Lane.bBus = Road.bBus;
				LanesOf[Edge].Add(Index);
			}
			// Beside each other, the same way: kept right, the next ordinal is on the right as traffic runs.
			for (const int32 A : LanesOf[Edge])
			{
				for (const int32 B : LanesOf[Edge])
				{
					FDreamCityLane& Lane = Out.Lanes[A];
					const FDreamCityLane& Other = Out.Lanes[B];
					if (Other.bForward != Lane.bForward)
					{
						continue;
					}
					if (Other.Ordinal == Lane.Ordinal + 1)
					{
						(bKeepRight ? Lane.Right : Lane.Left) = B;
					}
					else if (Other.Ordinal == Lane.Ordinal - 1)
					{
						(bKeepRight ? Lane.Left : Lane.Right) = B;
					}
				}
			}
		}

		// The movements, node by node, kept by the lane they leave.
		TArray<TArray<FDreamCityMovement>> ByLane;
		ByLane.SetNum(Out.Lanes.Num());
		const EDreamCityTurn KerbSide = bKeepRight ? EDreamCityTurn::Right : EDreamCityTurn::Left;
		for (int32 NodeIndex = 0; NodeIndex < NumNodes; ++NodeIndex)
		{
			const FDreamCityNode& Node = Network.Nodes[NodeIndex];
			TArray<FLeg> Legs;
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				// A way for people on foot alone carries no traffic: a road meeting only such ways ends there.
				if (!Network.SubEdges.IsValidIndex(Link.SubEdge) || !IsRoad(Link.SubEdge) || LanesOf[Link.SubEdge].IsEmpty())
				{
					continue;
				}
				FLeg& Leg = Legs.AddDefaulted_GetRef();
				Leg.Edge = Link.SubEdge;
				Leg.bLeaves = Link.bLeaves;
				Leg.bControlled = Controlled.Contains(Network.SubEdges[Link.SubEdge].Class);
				for (const int32 Lane : LanesOf[Link.SubEdge])
				{
					// A road that leaves the node brings its backward lanes in and takes its forward lanes out; a bus lane apart.
					const bool bOut = Out.Lanes[Lane].bForward == Link.bLeaves;
					if (Out.Lanes[Lane].bBus)
					{
						(bOut ? Leg.BusOut : Leg.BusIn) = Lane;
					}
					else
					{
						(bOut ? Leg.Out : Leg.In).Add(Lane);
					}
				}
				const auto ByOrdinal = [&Out](const int32 A, const int32 B) { return Out.Lanes[A].Ordinal < Out.Lanes[B].Ordinal; };
				Leg.In.Sort(ByOrdinal);
				Leg.Out.Sort(ByOrdinal);
			}

			const auto Add = [&](const int32 From, const int32 To, const EDreamCityTurn Turn)
			{
				TArray<FDreamCityMovement>& Movements = ByLane[From];
				if (Movements.ContainsByPredicate([To](const FDreamCityMovement& Movement) { return Movement.To == To; }))
				{
					return;
				}
				FDreamCityMovement& Movement = Movements.AddDefaulted_GetRef();
				Movement.Id = FDreamCityIdBuilder(EDreamCityIdKind::Movement).Id(Node.Id).Id(Out.Lanes[From].Id).Id(Out.Lanes[To].Id).Build();
				Movement.Node = NodeIndex;
				Movement.From = From;
				Movement.To = To;
				Movement.Turn = Turn;
			};
			// The lanes In[Lo..Hi] spread over every lane of Outs, each reached.
			const auto Spread = [&Add](const TArray<int32>& Ins, const int32 Lo, const int32 Hi, const TArray<int32>& Outs, const EDreamCityTurn Turn)
			{
				const int32 N = Hi - Lo + 1;
				const int32 M = Outs.Num();
				TArray<bool> Reached;
				Reached.Init(false, M);
				for (int32 I = 0; I < N; ++I)
				{
					const int32 J = N == 1 ? 0 : FMath::RoundToInt(double(I) * (M - 1) / (N - 1));
					Add(Ins[Lo + I], Outs[J], Turn);
					Reached[J] = true;
				}
				for (int32 J = 0; J < M; ++J)
				{
					if (!Reached[J])
					{
						Add(Ins[Lo + (M == 1 ? 0 : FMath::RoundToInt(double(J) * (N - 1) / (M - 1)))], Outs[J], Turn);
					}
				}
			};

			// The lanes In[Lo..Hi] turning onto Outs keep their side: from the side they turn to, lane by lane, as many as both have;
			// lanes past what the road turned onto has join its last.
			const auto TurnOnto = [&Add](const TArray<int32>& Ins, const int32 Lo, const int32 Hi, const TArray<int32>& Outs, const bool bFromOuter, const EDreamCityTurn Which)
			{
				const int32 N = Hi - Lo + 1;
				const int32 M = Outs.Num();
				for (int32 K = 0; K < N; ++K)
				{
					const int32 J = FMath::Min(K, M - 1);
					if (bFromOuter)
					{
						Add(Ins[Hi - K], Outs[M - 1 - J], Which);
					}
					else
					{
						Add(Ins[Lo + K], Outs[J], Which);
					}
				}
			};

			for (int32 A = 0; A < Legs.Num(); ++A)
			{
				const TArray<int32>& Ins = Legs[A].In;
				if (Ins.IsEmpty())
				{
					continue;
				}
				const int32 N = Ins.Num();
				// Where a bus lane goes on: onto the bus lane of the road it goes on to, or that road's outermost lane.
				const auto BusOnto = [&](const FLeg& Onto, const EDreamCityTurn Turn)
				{
					if (Legs[A].BusIn != INDEX_NONE && (Onto.BusOut != INDEX_NONE || !Onto.Out.IsEmpty()))
					{
						Add(Legs[A].BusIn, Onto.BusOut != INDEX_NONE ? Onto.BusOut : Onto.Out.Last(), Turn);
					}
				};
				// A dead end: every lane turns back, the innermost onto the innermost.
				if (Legs.Num() == 1)
				{
					if (!Legs[A].Out.IsEmpty())
					{
						TurnOnto(Ins, 0, N - 1, Legs[A].Out, false, EDreamCityTurn::UTurn);
					}
					BusOnto(Legs[A], EDreamCityTurn::UTurn);
					continue;
				}
				const TArray<FVector>& Arriving = Out.Lanes[Ins[0]].Points;
				const FVector2D In = Heading(Arriving[Arriving.Num() - 2], Arriving.Last());
				struct FExit
				{
					int32 Leg;
					EDreamCityTurn Turn;
				};
				TArray<FExit> Exits;
				bool bStraight = false;
				bool bKerbSide = false;
				bool bAcross = false;
				for (int32 B = 0; B < Legs.Num(); ++B)
				{
					if (B == A || Legs[B].Out.IsEmpty())
					{
						continue;
					}
					const TArray<FVector>& Leaving = Out.Lanes[Legs[B].Out[0]].Points;
					// Two roads that each run one way, the one only coming in and the other only going out, are ramps either side of a
					// road they join and leave there, or the two ways of a road splitting there, as a trumpet's stem into its ramps:
					// nothing turns back from the one into the other.
					if (Legs.Num() > 2 && Legs[A].Out.IsEmpty() && Legs[B].In.IsEmpty() && FVector2D::DotProduct(In, Heading(Leaving[0], Leaving[1])) < 0.0)
					{
						continue;
					}
					EDreamCityTurn Turn = TurnOf(In, Heading(Leaving[0], Leaving[1]));
					// Onto a freeway or off it is to one side, however shallow -- a ramp leaves from the lane by the kerb and joins it
					// -- and to the kerb's side only: nothing turns across its traffic.
					if (Legs.Num() > 2 && Legs[A].bControlled != Legs[B].bControlled)
					{
						Turn = SideOf(In, Heading(Leaving[0], Leaving[1]));
					}
					if ((Legs[A].bControlled || Legs[B].bControlled) && Legs.Num() > 2 && Turn != EDreamCityTurn::Straight && Turn != KerbSide)
					{
						continue;
					}
					Exits.Add({ B, Turn });
					bStraight |= Turn == EDreamCityTurn::Straight;
					bKerbSide |= Turn == KerbSide;
					bAcross |= Turn != EDreamCityTurn::Straight && Turn != KerbSide;
				}
				for (const FExit& Exit : Exits)
				{
					const TArray<int32>& Outs = Legs[Exit.Leg].Out;
					if (Legs.Num() == 2 || Exit.Turn == EDreamCityTurn::Straight || Exit.Turn == KerbSide)
					{
						BusOnto(Legs[Exit.Leg], Exit.Turn);
					}
					// A road going on through a node of two: every lane carries on, however it bends.
					if (Legs.Num() == 2 || Exit.Turn == EDreamCityTurn::Straight)
					{
						Spread(Ins, 0, N - 1, Outs, Exit.Turn);
					}
					else if (Exit.Turn == KerbSide)
					{
						// The outermost lane turns to the kerb's side, onto the outermost lane; with nothing straight on, the outer half
						// does.
						TurnOnto(Ins, bStraight ? N - 1 : bAcross ? N / 2 : 0, N - 1, Outs, true, Exit.Turn);
					}
					else
					{
						// The innermost turns across, onto the innermost; with nothing straight on, the inner half does.
						TurnOnto(Ins, 0, bStraight ? 0 : bKerbSide ? (N + 1) / 2 - 1 : N - 1, Outs, false, Exit.Turn);
					}
				}
			}
		}

		// Flattened, by the lane they leave, each lane's by the lane they reach.
		for (int32 Lane = 0; Lane < Out.Lanes.Num(); ++Lane)
		{
			TArray<FDreamCityMovement>& Movements = ByLane[Lane];
			Movements.Sort([](const FDreamCityMovement& A, const FDreamCityMovement& B) { return A.To < B.To; });
			Out.Lanes[Lane].FirstMovement = Out.Movements.Num();
			Out.Lanes[Lane].NumMovements = Movements.Num();
			Out.Movements.Append(Movements);
		}

		// What traffic would find wrong: roads a fill laid that run one way, the way the fill drew them, and lanes that lead
		// nowhere.
		TMap<FName, TArray<FDreamCityId>> OneWay;
		TSet<int32> OneWayEdges;
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (!IsRoad(Edge))
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			const bool bByFill = !Network.ParentEdges[Sub.ParentIndex].Source.IsValid();
			bool bForwards = false;
			bool bBackwards = false;
			for (const int32 Lane : LanesOf[Edge])
			{
				(Out.Lanes[Lane].bForward ? bForwards : bBackwards) = true;
			}
			if (bByFill && bForwards != bBackwards)
			{
				OneWay.FindOrAdd(Sub.Class).Add(Sub.Id);
				OneWayEdges.Add(Edge);
			}
		}
		OneWay.KeySort([](const FName A, const FName B) { return A.LexicalLess(B); });
		for (TPair<FName, TArray<FDreamCityId>>& Class : OneWay)
		{
			const FString Message = FString::Printf(TEXT("%d roads of class %s that a fill laid run one way, the way the fill drew them: give the class a lane each way, Lanes = (1, 1), for traffic to run both ways"),
				Class.Value.Num(), *Class.Key.ToString());
			Result.Diagnostics.Add(Warning(TEXT("DCT5501"), Message, MoveTemp(Class.Value)));
		}
		// Lanes of the one-way roads a fill laid are said above, with what to do; where they lead nowhere is their consequence.
		TMap<int32, TArray<FDreamCityId>> Nowhere;
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (OneWayEdges.Contains(Edge))
			{
				continue;
			}
			for (const int32 Index : LanesOf[Edge])
			{
				const FDreamCityLane& Lane = Out.Lanes[Index];
				if (Lane.NumMovements == 0 && !Lane.bToBoundary && Network.Nodes.IsValidIndex(Lane.ToNode))
				{
					TArray<FDreamCityId>& Ids = Nowhere.FindOrAdd(Lane.ToNode);
					if (Ids.IsEmpty())
					{
						Ids.Add(Network.Nodes[Lane.ToNode].Id);
					}
					Ids.AddUnique(Lane.SubEdge);
				}
			}
		}
		Nowhere.KeySort([](const int32 A, const int32 B) { return A < B; });
		for (TPair<int32, TArray<FDreamCityId>>& Node : Nowhere)
		{
			Result.Diagnostics.Add(Warning(TEXT("DCT5502"), FString::Printf(TEXT("Traffic arriving at %s has nowhere to go: every road there runs towards it"),
				*Network.Nodes[Node.Key].Id.ToString()), MoveTemp(Node.Value)));
		}

		// The walkways: along each sidewalk, round each corner, over each crossing.
		TArray<int32> WalkNode;
		WalkNode.Init(INDEX_NONE, NumEdges * 4);
		// How wide the sidewalk ending at each walk node is, for the corners round from it.
		TArray<float> WalkWidth;
		const auto NodeAt = [&Out, &WalkNode, &WalkWidth](const int32 Key, const FVector& Where, const float Width)
		{
			if (WalkNode[Key] == INDEX_NONE)
			{
				WalkNode[Key] = Out.WalkNodes.Add(Where);
				WalkWidth.Add(Width);
			}
			return WalkNode[Key];
		};
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (!IsRoad(Edge) || !Streets.Roads.IsValidIndex(Edge))
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			const FDreamCityRoadSurface& Road = Streets.Roads[Edge];
			// A way for people on foot is walked along its middle, which is both its sides where it meets others; one its junctions
			// cover end to end -- a short landing a stair's top takes in -- along its line, still a way between them.
			const bool bSurfaced = Road.Carriageway.Left.Num() >= 2 && Road.Carriageway.Left.Num() == Road.Carriageway.Right.Num();
			if (Road.bFoot && (bSurfaced || Sub.Points.Num() >= 2))
			{
				FDreamCityWalkway& Walk = Out.Walkways.AddDefaulted_GetRef();
				Walk.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Sub.Id).Text(TEXT("path")).Build();
				Walk.Kind = EDreamCityWalkwayKind::Sidewalk;
				Walk.SubEdge = Sub.Id;
				Walk.Width = bSurfaced ? FVector::Dist2D(Road.Carriageway.Left[0], Road.Carriageway.Right[0]) : static_cast<float>(Sub.Width);
				for (int32 Index = 0; bSurfaced && Index < Road.Carriageway.Left.Num(); ++Index)
				{
					Walk.Points.Add((Road.Carriageway.Left[Index] + Road.Carriageway.Right[Index]) * 0.5);
				}
				if (!bSurfaced)
				{
					Walk.Points = Sub.Points;
				}
				Walk.Start = NodeAt(KeyOf(Edge, 0, 0), Walk.Points[0], Walk.Width);
				Walk.End = NodeAt(KeyOf(Edge, 1, 0), Walk.Points.Last(), Walk.Width);
				WalkNode[KeyOf(Edge, 0, 1)] = Walk.Start;
				WalkNode[KeyOf(Edge, 1, 1)] = Walk.End;
				// An escalator carries people up it.
				if (Road.Moving > 0.0)
				{
					Walk.Kind = EDreamCityWalkwayKind::Escalator;
					Walk.Moving = static_cast<float>(Walk.Points.Last().Z >= Walk.Points[0].Z ? Road.Moving : -Road.Moving);
				}
			}
			// Where each crossing between the junctions meets each sidewalk: a walk node of its own, the sidewalk walked in pieces
			// between them.
			TArray<int32> MidNodes[2];
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FDreamCityRoadStrip& Strip = Side == 0 ? Road.LeftSidewalk : Road.RightSidewalk;
				MidNodes[Side].Init(INDEX_NONE, Road.MidCrossings.Num());
				if (Strip.Left.Num() < 2 || Strip.Left.Num() != Strip.Right.Num())
				{
					continue;
				}
				const double Width = FVector::Dist2D(Strip.Left[0], Strip.Right[0]);
				// On the sidewalk, a kerb above its road; a crossing steps down from it to the road and up again.
				const FVector Up(0.0, 0.0, Streets.KerbOf(Edge, Side == 1));
				TArray<FVector> Line;
				for (int32 Index = 0; Index < Strip.Left.Num(); ++Index)
				{
					Line.Add((Strip.Left[Index] + Strip.Right[Index]) * 0.5 + Up);
				}
				// Each crossing's foot on the line: the point of it nearest the crossing's kerb on this side, by segment.
				struct FFoot
				{
					int32 Crossing = INDEX_NONE;
					int32 Segment = 0;
					double T = 0.0;
					FVector Point = FVector::ZeroVector;
				};
				TArray<FFoot> Feet;
				for (int32 Crossing = 0; Crossing < Road.MidCrossings.Num(); ++Crossing)
				{
					const FDreamCityRoadStrip& Mid = Road.MidCrossings[Crossing];
					if (Mid.Left.Num() < 2 || Mid.Right.Num() < 2)
					{
						continue;
					}
					const FVector Kerb = Side == 0 ? (Mid.Left[0] + Mid.Left.Last()) * 0.5 : (Mid.Right[0] + Mid.Right.Last()) * 0.5;
					FFoot Best;
					double Nearest = TNumericLimits<double>::Max();
					for (int32 Segment = 0; Segment + 1 < Line.Num(); ++Segment)
					{
						const FVector2D A(Line[Segment]);
						const FVector2D Span = FVector2D(Line[Segment + 1]) - A;
						const double T = Span.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(FVector2D(Kerb) - A, Span) / Span.SizeSquared(), 0.0, 1.0) : 0.0;
						const FVector Point = FMath::Lerp(Line[Segment], Line[Segment + 1], T);
						const double Distance = FVector::DistSquared2D(Point, Kerb);
						if (Distance < Nearest)
						{
							Nearest = Distance;
							Best = { Crossing, Segment, T, Point };
						}
					}
					Feet.Add(Best);
				}
				Feet.Sort([](const FFoot& A, const FFoot& B) { return A.Segment != B.Segment ? A.Segment < B.Segment : A.T < B.T; });
				const int32 First = NodeAt(KeyOf(Edge, 0, Side), Line[0], Width);
				const int32 Last = NodeAt(KeyOf(Edge, 1, Side), Line.Last(), Width);
				int32 From = First;
				TArray<FVector> Piece = { Line[0] };
				int32 Next = 1;
				for (int32 Cut = 0; Cut <= Feet.Num(); ++Cut)
				{
					const bool bEnd = Cut == Feet.Num();
					const int32 UpTo = bEnd ? Line.Num() - 1 : Feet[Cut].Segment;
					for (; Next <= UpTo; ++Next)
					{
						Piece.Add(Line[Next]);
					}
					int32 To = Last;
					if (!bEnd)
					{
						Piece.Add(Feet[Cut].Point);
						To = Out.WalkNodes.Add(Feet[Cut].Point);
						WalkWidth.Add(Width);
						MidNodes[Side][Feet[Cut].Crossing] = To;
					}
					FDreamCityWalkway& Walk = Out.Walkways.AddDefaulted_GetRef();
					FDreamCityIdBuilder Id(EDreamCityIdKind::Lane);
					Id.Id(Sub.Id).Text(TEXT("sidewalk")).Int(Side);
					if (!Feet.IsEmpty())
					{
						Id.Int(Cut);
					}
					Walk.Id = Id.Build();
					Walk.Kind = EDreamCityWalkwayKind::Sidewalk;
					Walk.SubEdge = Sub.Id;
					Walk.Width = Width;
					Walk.Points = Piece;
					Walk.Start = From;
					Walk.End = To;
					From = To;
					Piece = { Piece.Last() };
				}
			}
			// The crossings between the junctions: from the one sidewalk's node over to the other's.
			for (int32 Crossing = 0; Crossing < Road.MidCrossings.Num(); ++Crossing)
			{
				const FDreamCityRoadStrip& Mid = Road.MidCrossings[Crossing];
				const int32 Left = MidNodes[0][Crossing];
				const int32 Right = MidNodes[1][Crossing];
				if (Left == INDEX_NONE || Right == INDEX_NONE || Mid.Left.Num() < 2 || Mid.Right.Num() < 2)
				{
					continue;
				}
				FDreamCityWalkway& Walk = Out.Walkways.AddDefaulted_GetRef();
				Walk.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Sub.Id).Text(TEXT("midblock")).Int(Crossing).Build();
				Walk.Kind = EDreamCityWalkwayKind::Crossing;
				Walk.bMidblock = true;
				Walk.SubEdge = Sub.Id;
				Walk.Width = FVector::Dist2D(Mid.Left[0], Mid.Left.Last());
				Walk.Start = Left;
				Walk.End = Right;
				Walk.Points = { Out.WalkNodes[Left], (Mid.Left[0] + Mid.Left.Last()) * 0.5, (Mid.Right[0] + Mid.Right.Last()) * 0.5, Out.WalkNodes[Right] };
			}
			for (int32 End = 0; End < 2; ++End)
			{
				const FDreamCityRoadStrip& Crossing = End == 0 ? Road.StartCrossing : Road.EndCrossing;
				const int32 Left = WalkNode[KeyOf(Edge, End, 0)];
				const int32 Right = WalkNode[KeyOf(Edge, End, 1)];
				if (Crossing.Left.Num() < 2 || Crossing.Left.Num() != Crossing.Right.Num() || Left == INDEX_NONE || Right == INDEX_NONE)
				{
					continue;
				}
				FDreamCityWalkway& Walk = Out.Walkways.AddDefaulted_GetRef();
				Walk.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Sub.Id).Text(TEXT("crossing")).Int(End).Build();
				Walk.Kind = EDreamCityWalkwayKind::Crossing;
				Walk.SubEdge = Sub.Id;
				Walk.Width = FVector::Dist2D(Crossing.Left[0], Crossing.Left.Last());
				Walk.Start = Left;
				Walk.End = Right;
				Walk.Points = { Out.WalkNodes[Left], (Crossing.Left[0] + Crossing.Left.Last()) * 0.5, (Crossing.Right[0] + Crossing.Right.Last()) * 0.5, Out.WalkNodes[Right] };
			}
		}
		// The ways on through roads with no sidewalk of their own already walked, by the walk nodes they join, the smaller first.
		TSet<FIntPoint> Onward;
		for (int32 NodeIndex = 0; NodeIndex < NumNodes && NodeIndex < Streets.Junctions.Num(); ++NodeIndex)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[NodeIndex];
			const TArray<int32>* LegLinks = Streets.LegLinks.IsValidIndex(NodeIndex) ? &Streets.LegLinks[NodeIndex] : nullptr;
			if (!LegLinks || LegLinks->IsEmpty())
			{
				continue;
			}
			const FDreamCityNode& Node = Network.Nodes[NodeIndex];
			// A leg's side, as seen leaving the node, is its road's own side at its start, and the other side at its end. A road with
			// no surface of its own -- the few metres between a wall's faces at a gate, all taken in by the junctions of the streets
			// along the wall either side -- has no sidewalk: the side is the one of the road beyond it, on through each node it only
			// passes through, two roads there and nothing else of the streets. Whether it went on so, in bOnward.
			const auto SideNode = [&](const int32 Leg, const bool bRight, bool* bOnward = nullptr)
			{
				const FDreamCityNodeLink& First = Node.Links[(*LegLinks)[Leg]];
				int32 SubEdge = First.SubEdge;
				bool bLeaves = First.bLeaves;
				int32 From = NodeIndex;
				for (int32 Hop = 0; Hop < 8; ++Hop)
				{
					const int32 Walk = bLeaves ? WalkNode[KeyOf(SubEdge, 0, bRight ? 1 : 0)] : WalkNode[KeyOf(SubEdge, 1, bRight ? 0 : 1)];
					if (Walk != INDEX_NONE || !Streets.Roads.IsValidIndex(SubEdge) || Streets.Roads[SubEdge].Carriageway.Left.Num() >= 2)
					{
						if (bOnward)
						{
							*bOnward = Hop > 0;
						}
						return Walk;
					}
					const FDreamCitySubEdge& Sub = Network.SubEdges[SubEdge];
					const int32 Far = bLeaves ? Sub.EndNode : Sub.StartNode;
					if (Far == From || !Streets.LegLinks.IsValidIndex(Far) || Streets.LegLinks[Far].Num() != 2)
					{
						return int32(INDEX_NONE);
					}
					int32 Next = INDEX_NONE;
					for (const int32 Link : Streets.LegLinks[Far])
					{
						if (Network.Nodes[Far].Links[Link].SubEdge != SubEdge)
						{
							Next = Link;
						}
					}
					if (Next == INDEX_NONE)
					{
						return int32(INDEX_NONE);
					}
					SubEdge = Network.Nodes[Far].Links[Next].SubEdge;
					bLeaves = Network.Nodes[Far].Links[Next].bLeaves;
					From = Far;
				}
				return int32(INDEX_NONE);
			};
			const auto Corner = [&](const int32 LegA, const int32 LegB, const FVector* Via)
			{
				bool bOnwardA = false;
				bool bOnwardB = false;
				const int32 Start = SideNode(LegA, true, &bOnwardA);
				const int32 End = SideNode(LegB, false, &bOnwardB);
				if (Start == INDEX_NONE || End == INDEX_NONE || Start == End)
				{
					return;
				}
				// A way on through a road with no sidewalk is found from the nodes at both its ends: walked once.
				if ((bOnwardA || bOnwardB) && Onward.Contains(FIntPoint(FMath::Min(Start, End), FMath::Max(Start, End))))
				{
					return;
				}
				if (bOnwardA || bOnwardB)
				{
					Onward.Add(FIntPoint(FMath::Min(Start, End), FMath::Max(Start, End)));
				}
				const FDreamCityId& EdgeA = Network.SubEdges[Node.Links[(*LegLinks)[LegA]].SubEdge].Id;
				const FDreamCityId& EdgeB = Network.SubEdges[Node.Links[(*LegLinks)[LegB]].SubEdge].Id;
				FDreamCityWalkway& Walk = Out.Walkways.AddDefaulted_GetRef();
				Walk.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Node.Id).Text(TEXT("corner")).Id(EdgeA).Id(EdgeB).Build();
				Walk.Kind = EDreamCityWalkwayKind::Corner;
				Walk.SubEdge = EdgeA;
				Walk.Start = Start;
				Walk.End = End;
				Walk.Points.Add(Out.WalkNodes[Start]);
				if (Via)
				{
					Walk.Points.Add(*Via);
				}
				Walk.Points.Add(Out.WalkNodes[End]);
				Walk.Width = FMath::Min(WalkWidth[Start], WalkWidth[End]);
			};
			// Each kerb runs from one road's right cut end to the next road's left, counter-clockwise: the corner between them.
			bool bCornered = false;
			for (int32 Kerb = 0; Kerb < Junction.Kerbs.Num(); ++Kerb)
			{
				const TArray<FVector2D>& Points = Junction.Kerbs[Kerb];
				if (Points.Num() < 2)
				{
					continue;
				}
				const int32 LegA = Junction.Cuts.IndexOfByPredicate([&Points](const FDreamCityJunctionCut& Cut) { return Cut.Right.Equals(Points[0], 1e-3); });
				const int32 LegB = Junction.Cuts.IndexOfByPredicate([&Points](const FDreamCityJunctionCut& Cut) { return Cut.Left.Equals(Points.Last(), 1e-3); });
				if (!LegLinks->IsValidIndex(LegA) || !LegLinks->IsValidIndex(LegB))
				{
					continue;
				}
				// Round the corner by the middle of the sidewalk there: between the kerb and the street line.
				const int32 StartWalk = SideNode(LegA, true);
				const int32 EndWalk = SideNode(LegB, false);
				if (StartWalk == INDEX_NONE || EndWalk == INDEX_NONE)
				{
					continue;
				}
				FVector2D Middle = Points[Points.Num() / 2];
				if (Junction.StreetLines.IsValidIndex(Kerb) && !Junction.StreetLines[Kerb].IsEmpty())
				{
					const TArray<FVector2D>& Line = Junction.StreetLines[Kerb];
					Middle = (Middle + Line[Line.Num() / 2]) * 0.5;
				}
				const FVector Via(Middle, (Out.WalkNodes[StartWalk].Z + Out.WalkNodes[EndWalk].Z) * 0.5);
				Corner(LegA, LegB, &Via);
				bCornered = true;
			}
			// A road carrying straight on, and a dead end, have no face to turn round: the sidewalks join across.
			if (!bCornered)
			{
				const int32 NumLegs = LegLinks->Num();
				for (int32 Leg = 0; Leg < NumLegs; ++Leg)
				{
					Corner(Leg, (Leg + 1) % NumLegs, nullptr);
				}
			}
		}
		// Each deck is walked round inside its edge, a way along each side of it from corner to corner, named from the deck and
		// the side.
		for (const FDreamCityDeck& Deck : Decks)
		{
			TArray<FVector2D> Ring;
			double Largest = 0;
			for (const DreamCityGeometry::FPolygon& Inside : DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Deck.Outline) }, -Deck.WalkInset))
			{
				const double Area = FMath::Abs(Inside.GetOuter().SignedArea());
				if (Area > Largest)
				{
					Largest = Area;
					Ring.Reset();
					for (const FVector2D& Point : Inside.GetOuter().GetVertices())
					{
						Ring.Emplace(Point.X, Point.Y);
					}
				}
			}
			if (Ring.Num() < 3)
			{
				continue;
			}
			const int32 First = Out.WalkNodes.Num();
			for (const FVector2D& Corner : Ring)
			{
				Out.WalkNodes.Add(FVector(Corner, Deck.Z));
				WalkWidth.Add(static_cast<float>(Deck.WalkInset));
			}
			for (int32 Side = 0; Side < Ring.Num(); ++Side)
			{
				const int32 Next = (Side + 1) % Ring.Num();
				FDreamCityWalkway& Walk = Out.Walkways.AddDefaulted_GetRef();
				Walk.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Deck.Id).Text(TEXT("deck")).Int(Side).Build();
				Walk.Kind = EDreamCityWalkwayKind::Sidewalk;
				Walk.SubEdge = Deck.Id;
				Walk.Start = First + Side;
				Walk.End = First + Next;
				Walk.Width = static_cast<float>(Deck.WalkInset);
				Walk.Points = { Out.WalkNodes[Walk.Start], Out.WalkNodes[Walk.End] };
			}
		}

		// A sidewalk parted at a point along it, for a way to step onto it there: the first part keeps its name, the second is
		// named from it and from what steps on there, By at End. The walk node it is parted at.
		const auto PartSidewalk = [&Out, &WalkWidth](const int32 Walkway, const int32 Segment, const FVector& Point, const FDreamCityId By, const int32 End)
		{
			const int32 Parting = Out.WalkNodes.Add(Point);
			WalkWidth.Add(Out.Walkways[Walkway].Width);
			FDreamCityWalkway After = Out.Walkways[Walkway];
			After.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(After.Id).Text(TEXT("parted")).Id(By).Int(End).Build();
			After.Start = Parting;
			After.Points.RemoveAt(0, Segment + 1);
			After.Points.Insert(Point, 0);
			FDreamCityWalkway& Before = Out.Walkways[Walkway];
			Before.End = Parting;
			Before.Points.SetNum(Segment + 1);
			Before.Points.Add(Point);
			Out.Walkways.Add(MoveTemp(After));
			return Parting;
		};

		// A way for people on foot that ends in nothing by a sidewalk -- the foot of a footbridge's stairs, a path off a street --
		// steps onto it: the sidewalk is parted where it comes nearest, and a way laid from the one to the other. One that ends
		// on a deck steps onto the way round it, however far in.
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (!IsRoad(Edge) || !Streets.Roads.IsValidIndex(Edge) || !Streets.Roads[Edge].bFoot)
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			for (int32 End = 0; End < 2; ++End)
			{
				const int32 NodeIndex = End == 0 ? Sub.StartNode : Sub.EndNode;
				const int32 Here = WalkNode[KeyOf(Edge, End, 0)];
				if (Here == INDEX_NONE || !Network.Nodes.IsValidIndex(NodeIndex) || Network.Nodes[NodeIndex].Links.Num() != 1)
				{
					continue;
				}
				const FVector Where = Out.WalkNodes[Here];
				int32 Best = INDEX_NONE;
				int32 BestSegment = INDEX_NONE;
				FVector BestPoint = FVector::ZeroVector;
				double BestDistance = LandingReach;
				for (int32 Walkway = 0; Walkway < Out.Walkways.Num(); ++Walkway)
				{
					const FDreamCityWalkway& Other = Out.Walkways[Walkway];
					if (Other.Kind != EDreamCityWalkwayKind::Sidewalk || Other.SubEdge == Sub.Id)
					{
						continue;
					}
					for (int32 Segment = 0; Segment + 1 < Other.Points.Num(); ++Segment)
					{
						const FVector Closest = FMath::ClosestPointOnSegment(Where, Other.Points[Segment], Other.Points[Segment + 1]);
						const double Distance = FVector::Dist2D(Closest, Where);
						if (Distance < BestDistance && FMath::Abs(Closest.Z - Where.Z) <= LandingHeight)
						{
							BestDistance = Distance;
							Best = Walkway;
							BestSegment = Segment;
							BestPoint = Closest;
						}
					}
				}
				if (const int32 Deck = Best == INDEX_NONE ? DeckAt(Decks, Where, LandingHeight) : INDEX_NONE; Deck != INDEX_NONE)
				{
					BestDistance = TNumericLimits<double>::Max();
					for (int32 Walkway = 0; Walkway < Out.Walkways.Num(); ++Walkway)
					{
						const FDreamCityWalkway& Other = Out.Walkways[Walkway];
						for (int32 Segment = 0; Other.SubEdge == Decks[Deck].Id && Segment + 1 < Other.Points.Num(); ++Segment)
						{
							const FVector Closest = FMath::ClosestPointOnSegment(Where, Other.Points[Segment], Other.Points[Segment + 1]);
							const double Distance = FVector::Dist2D(Closest, Where);
							if (Distance < BestDistance)
							{
								BestDistance = Distance;
								Best = Walkway;
								BestSegment = Segment;
								BestPoint = Closest;
							}
						}
					}
				}
				if (Best == INDEX_NONE)
				{
					continue;
				}
				const int32 Parting = PartSidewalk(Best, BestSegment, BestPoint, Sub.Id, End);
				FDreamCityWalkway& Landing = Out.Walkways.AddDefaulted_GetRef();
				Landing.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Sub.Id).Text(TEXT("landing")).Int(End).Build();
				Landing.Kind = EDreamCityWalkwayKind::Corner;
				Landing.SubEdge = Sub.Id;
				Landing.Start = Here;
				Landing.End = Parting;
				Landing.Points = { Where, BestPoint };
				Landing.Width = WalkWidth[Here];
			}
		}

		// A lift is stepped into from the sidewalk at its door and out at the end of the way it serves: the sidewalk -- a
		// street's, not a way on foot's -- parted where it comes nearest the door, and a way from there in at the door, to the
		// middle of the shaft, up or down it, and out onto the way's end: ridden either way, standing. One with no way's end
		// within LiftReach, or no sidewalk by its door, is said and left out.
		TSet<FDreamCityId> FootWays;
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (IsRoad(Edge) && Streets.Roads.IsValidIndex(Edge) && Streets.Roads[Edge].bFoot)
			{
				FootWays.Add(Network.SubEdges[Edge].Id);
			}
		}
		for (const FDreamCityLift& Lift : Lifts)
		{
			int32 Top = INDEX_NONE;
			double TopDistance = LiftReach;
			for (int32 Node = 0; Node < Out.WalkNodes.Num(); ++Node)
			{
				const double Distance = FVector::Dist(Out.WalkNodes[Node], Lift.Way);
				if (Distance < TopDistance)
				{
					TopDistance = Distance;
					Top = Node;
				}
			}
			int32 Best = INDEX_NONE;
			int32 BestSegment = INDEX_NONE;
			FVector BestPoint = FVector::ZeroVector;
			double BestDistance = LandingReach;
			for (int32 Walkway = 0; Top != INDEX_NONE && Walkway < Out.Walkways.Num(); ++Walkway)
			{
				const FDreamCityWalkway& Other = Out.Walkways[Walkway];
				if (Other.Kind != EDreamCityWalkwayKind::Sidewalk || FootWays.Contains(Other.SubEdge))
				{
					continue;
				}
				for (int32 Segment = 0; Segment + 1 < Other.Points.Num(); ++Segment)
				{
					const FVector Closest = FMath::ClosestPointOnSegment(Lift.Street, Other.Points[Segment], Other.Points[Segment + 1]);
					const double Distance = FVector::Dist2D(Closest, Lift.Street);
					if (Distance < BestDistance && FMath::Abs(Closest.Z - Lift.Street.Z) <= LandingHeight)
					{
						BestDistance = Distance;
						Best = Walkway;
						BestSegment = Segment;
						BestPoint = Closest;
					}
				}
			}
			if (Best == INDEX_NONE)
			{
				Result.Diagnostics.Add(Warning(TEXT("DCT5504"), FString::Printf(TEXT("The lift %s has %s, and is left out"), *Lift.Id.ToString(),
					Top == INDEX_NONE ? TEXT("no way's end at its shaft") : TEXT("no sidewalk by its door")), { Lift.Id }));
				continue;
			}
			const FDreamCityId Street = Out.Walkways[Best].SubEdge;
			const int32 Parting = PartSidewalk(Best, BestSegment, BestPoint, Lift.Id, 0);
			FDreamCityWalkway& Ride = Out.Walkways.AddDefaulted_GetRef();
			Ride.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Lift.Id).Text(TEXT("lift")).Build();
			Ride.Kind = EDreamCityWalkwayKind::Lift;
			Ride.SubEdge = Street;
			Ride.Start = Parting;
			Ride.End = Top;
			Ride.Width = Lift.Size;
			const FVector WayEnd = Out.WalkNodes[Top];
			for (const FVector& Point : { BestPoint, FVector(FVector2D(Lift.Street), BestPoint.Z), FVector(Lift.Shaft, BestPoint.Z), FVector(Lift.Shaft, WayEnd.Z), WayEnd })
			{
				if (Ride.Points.IsEmpty() || !Ride.Points.Last().Equals(Point, 1.0))
				{
					Ride.Points.Add(Point);
				}
			}
		}

		// Where cars park: along each strip by a kerb, a spot every ParkingSpot, facing the way the lanes beside it run -- on a
		// two-way road the kerb's side of traffic, on a one-way road its way.
		for (int32 Edge = 0; Edge < NumEdges; ++Edge)
		{
			if (!IsRoad(Edge) || !Streets.Roads.IsValidIndex(Edge))
			{
				continue;
			}
			const FDreamCitySubEdge& Sub = Network.SubEdges[Edge];
			const FDreamCityRoadSurface& Road = Streets.Roads[Edge];
			bool bForwardLanes = false;
			bool bBackwardLanes = false;
			for (const FDreamCityRoadLane& Lane : Road.Lanes)
			{
				(Lane.bForward ? bForwardLanes : bBackwardLanes) = true;
			}
			for (int32 Side = 0; Side < 2; ++Side)
			{
				const FDreamCityRoadStrip& Strip = Side == 0 ? Road.LeftParking : Road.RightParking;
				if (Strip.Left.Num() < 2 || Strip.Left.Num() != Strip.Right.Num())
				{
					continue;
				}
				const bool bForward = bForwardLanes && bBackwardLanes ? (Side == 1) == bKeepRight : bForwardLanes;
				TArray<FVector> Middle;
				TArray<double> Along;
				for (int32 Index = 0; Index < Strip.Left.Num(); ++Index)
				{
					Middle.Add((Strip.Left[Index] + Strip.Right[Index]) * 0.5);
					Along.Add(Index == 0 ? 0.0 : Along.Last() + FVector::Dist(Middle[Index - 1], Middle[Index]));
				}
				const int32 Count = FMath::FloorToInt32((Along.Last() - 2.0 * ParkingMargin) / ParkingSpot);
				const double Start = (Along.Last() - Count * ParkingSpot) * 0.5;
				for (int32 Spot = 0; Spot < Count; ++Spot)
				{
					const double At = Start + ParkingSpot * (Spot + 0.5);
					int32 Segment = 0;
					while (Segment + 2 < Middle.Num() && Along[Segment + 1] < At)
					{
						++Segment;
					}
					const double Span = Along[Segment + 1] - Along[Segment];
					const FVector Way = (Middle[Segment + 1] - Middle[Segment]).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
					const FVector SpotAt = FMath::Lerp(Middle[Segment], Middle[Segment + 1], Span > UE_DOUBLE_SMALL_NUMBER ? (At - Along[Segment]) / Span : 0.0);
					const bool bOnCrossing = Road.MidCrossings.ContainsByPredicate([&SpotAt, &Way](const FDreamCityRoadStrip& Mid)
					{
						if (Mid.Left.Num() < 2 || Mid.Right.Num() < 2)
						{
							return false;
						}
						const FVector Centre = (Mid.Left[0] + Mid.Left.Last() + Mid.Right[0] + Mid.Right.Last()) * 0.25;
						const double Depth = FVector::Dist2D(Mid.Left[0], Mid.Left.Last());
						return FMath::Abs(FVector::DotProduct(SpotAt - Centre, Way)) < Depth * 0.5 + ParkingSpot * 0.5 + MidblockParkingClear;
					});
					if (bOnCrossing)
					{
						continue;
					}
					FDreamCityParkingSpot& Parked = Out.Parking.AddDefaulted_GetRef();
					Parked.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lane).Id(Sub.Id).Text(TEXT("parking")).Int(Side).Int(Spot).Build();
					Parked.SubEdge = Sub.Id;
					Parked.Location = FMath::Lerp(Middle[Segment], Middle[Segment + 1], Span > UE_DOUBLE_SMALL_NUMBER ? (At - Along[Segment]) / Span : 0.0);
					Parked.Direction = bForward ? Way : -Way;
					Parked.Length = ParkingSpot;
					Parked.Width = FVector::Dist2D(Strip.Left[Segment], Strip.Right[Segment]);
				}
			}
		}
		return Result;
	}

	FDreamCityJunctionRules JunctionRules(const TConstArrayView<FDreamCitySignalMovement> Movements, const TMap<int32, EDreamCityControl>& NodeControls)
	{
		// Each junction's roads in, by the junction each comes from, with what its class says.
		struct FRoadIn
		{
			EDreamCityControl Control = EDreamCityControl::Auto;
			int32 Rank = 1;
			bool bRing = false;
		};
		TMap<int32, TMap<int32, FRoadIn>> Roads;
		TSet<int32> FreeFlowing;
		for (const FDreamCitySignalMovement& Movement : Movements)
		{
			if (Movement.Node == INDEX_NONE)
			{
				continue;
			}
			Roads.FindOrAdd(Movement.Node).FindOrAdd(Movement.FromNode, { Movement.Control, Movement.Rank, Movement.bRing });
			if (Movement.bFreeway)
			{
				FreeFlowing.Add(Movement.Node);
			}
		}
		FDreamCityJunctionRules Rules;
		for (const TPair<int32, TMap<int32, FRoadIn>>& Junction : Roads)
		{
			const bool bRoundabout = Algo::AnyOf(Junction.Value, [](const TPair<int32, FRoadIn>& Road) { return Road.Value.bRing; });
			if ((Junction.Value.Num() < 3 && !bRoundabout) || FreeFlowing.Contains(Junction.Key))
			{
				continue;
			}
			const EDreamCityControl* Drawn = NodeControls.Find(Junction.Key);
			// A roundabout's: its ring on its way, every other road giving way, or stopping first where it says so.
			if (bRoundabout)
			{
				TMap<int32, EDreamCityApproach>& Approaches = Rules.Approaches.Add(Junction.Key);
				for (const TPair<int32, FRoadIn>& Road : Junction.Value)
				{
					const EDreamCityControl Says = Drawn && *Drawn != EDreamCityControl::Auto ? *Drawn : Road.Value.Control;
					Approaches.Add(Road.Key, Road.Value.bRing ? EDreamCityApproach::Free : Says == EDreamCityControl::Stop ? EDreamCityApproach::Stop : EDreamCityApproach::Yield);
				}
				Approaches.KeySort([](const int32 A, const int32 B) { return A < B; });
				continue;
			}
			bool bSignals = false;
			if (Drawn && *Drawn != EDreamCityControl::Auto)
			{
				bSignals = *Drawn == EDreamCityControl::Signals;
			}
			else
			{
				bool bAllAuto = true;
				for (const TPair<int32, FRoadIn>& Road : Junction.Value)
				{
					bSignals |= Road.Value.Control == EDreamCityControl::Signals;
					bAllAuto &= Road.Value.Control == EDreamCityControl::Auto;
				}
				bSignals |= bAllAuto;
			}
			if (bSignals)
			{
				TArray<int32>& Signalled = Rules.Signalled.Add(Junction.Key);
				Junction.Value.GetKeys(Signalled);
				Signalled.Sort();
				continue;
			}
			int32 Highest = TNumericLimits<int32>::Lowest();
			for (const TPair<int32, FRoadIn>& Road : Junction.Value)
			{
				Highest = FMath::Max(Highest, Road.Value.Rank);
			}
			TMap<int32, EDreamCityApproach>& Approaches = Rules.Approaches.Add(Junction.Key);
			for (const TPair<int32, FRoadIn>& Road : Junction.Value)
			{
				const EDreamCityControl Says = Drawn && *Drawn != EDreamCityControl::Auto ? *Drawn : Road.Value.Control;
				EDreamCityApproach& Approach = Approaches.Add(Road.Key);
				switch (Says)
				{
				case EDreamCityControl::Stop: Approach = EDreamCityApproach::Stop; break;
				case EDreamCityControl::Yield: Approach = EDreamCityApproach::Yield; break;
				case EDreamCityControl::None: Approach = EDreamCityApproach::Free; break;
				default: Approach = Road.Value.Rank >= Highest ? EDreamCityApproach::Free : EDreamCityApproach::Yield; break;
				}
			}
			Approaches.KeySort([](const int32 A, const int32 B) { return A < B; });
		}
		Rules.Signalled.KeySort([](const int32 A, const int32 B) { return A < B; });
		Rules.Approaches.KeySort([](const int32 A, const int32 B) { return A < B; });
		return Rules;
	}

	FDreamCityJunctionRules JunctionRules(const FDreamCityTraffic& Traffic, const TConstArrayView<FDreamCityLaneRule> Lanes, const TMap<int32, EDreamCityControl>& NodeControls)
	{
		TArray<FDreamCitySignalMovement> Movements;
		Movements.Reserve(Traffic.Movements.Num());
		const FDreamCityLaneRule Default;
		const auto RuleOf = [&Lanes, &Default](const int32 Lane) -> const FDreamCityLaneRule& { return Lanes.IsValidIndex(Lane) ? Lanes[Lane] : Default; };
		for (const FDreamCityMovement& Movement : Traffic.Movements)
		{
			if (Traffic.Lanes.IsValidIndex(Movement.From))
			{
				const FDreamCityLaneRule& From = RuleOf(Movement.From);
				Movements.Add({ Movement.Node, Traffic.Lanes[Movement.From].FromNode, From.bFreeway || RuleOf(Movement.To).bFreeway, From.Control, From.Rank, From.bRing });
			}
		}
		return JunctionRules(Movements, NodeControls);
	}

	TMap<int32, TArray<int32>> SignalledJunctions(const TConstArrayView<FDreamCitySignalMovement> Movements)
	{
		return JunctionRules(Movements).Signalled;
	}

	TMap<int32, TArray<int32>> SignalledJunctions(const FDreamCityTraffic& Traffic, const TConstArrayView<bool> Controlled)
	{
		TArray<FDreamCityLaneRule> Lanes;
		Lanes.SetNum(Controlled.Num());
		for (int32 Lane = 0; Lane < Controlled.Num(); ++Lane)
		{
			Lanes[Lane].bFreeway = Controlled[Lane];
		}
		return JunctionRules(Traffic, Lanes).Signalled;
	}

	TMap<int32, EDreamCityControl> ResolveJunctionControls(const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityJunctionControl> Controls,
		TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityTrafficPrivate;
		TMap<int32, EDreamCityControl> Out;
		for (const FDreamCityJunctionControl& Control : Controls)
		{
			int32 Nearest = INDEX_NONE;
			double NearestDistance = JunctionReach;
			for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
			{
				const FDreamCityNode& Here = Network.Nodes[Node];
				if (Here.Layer != 0)
				{
					continue;
				}
				int32 Roads = 0;
				for (const FDreamCityNodeLink& Link : Here.Links)
				{
					const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
					Roads += Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road ? 1 : 0;
				}
				const double Distance = FVector2D::Distance(FVector2D(Here.Position), Control.At);
				if (Roads >= 3 && Distance < NearestDistance)
				{
					Nearest = Node;
					NearestDistance = Distance;
				}
			}
			if (Nearest == INDEX_NONE)
			{
				FDreamCityDiagnostic& Diagnostic = OutDiagnostics.AddDefaulted_GetRef();
				Diagnostic.Code = TEXT("DCT5503");
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
				Diagnostic.Line = Control.Position.Line;
				Diagnostic.Column = Control.Position.Column;
				Diagnostic.Message = FString::Printf(TEXT("junction %s: no junction of three roads or more lies within %.0f m of (%.0f m, %.0f m), and it is left out"),
					*Control.Name.ToString(), JunctionReach / 100.0, Control.At.X / 100.0, Control.At.Y / 100.0);
				continue;
			}
			Out.Add(Nearest, Control.Control);
		}
		return Out;
	}
}
