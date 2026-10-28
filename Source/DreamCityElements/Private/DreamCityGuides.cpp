// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGuides.h"

#include "DreamCityLayout.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
#include "DreamCityTraffic.h"

namespace DreamCityGuidesPrivate
{
	/** How many points a lane's way through a junction is drawn with. */
	constexpr int32 WayPoints = 25;

	/** The line Distance to the right of Points as they run -- in Unreal's world a way along +X has +Y on its right -- at their
	 *  heights. */
	TArray<FVector> Beside(const TArray<FVector>& Points, const double Distance)
	{
		TArray<FVector> Out;
		Out.Reserve(Points.Num());
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector2D Way = FVector2D(Points[FMath::Min(Index + 1, Points.Num() - 1)] - Points[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			Out.Add(Points[Index] + FVector(-Way.Y, Way.X, 0.0) * Distance);
		}
		return Out;
	}

	/** How many roads a node joins that carry traffic. */
	int32 RoadsAt(const FDreamCityLayout& Layout, const int32 Node)
	{
		int32 Roads = 0;
		for (const FDreamCityNodeLink& Link : Layout.Network.Nodes[Node].Links)
		{
			Roads += Layout.Streets.Roads.IsValidIndex(Link.SubEdge) && !Layout.Streets.Roads[Link.SubEdge].bFoot ? 1 : 0;
		}
		return Roads;
	}
}

namespace DreamCity::Guides
{
	TArray<FDreamCityGuideLine> GuideLines(const FDreamCityLayout& Layout)
	{
		using namespace DreamCityGuidesPrivate;
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		const FDreamCityNetwork& Network = Layout.Network;

		// The lanes turning across the oncoming, approach by approach -- a road's lanes coming into a node one way -- in the
		// order the lanes come.
		struct FTurning
		{
			int32 Lane = INDEX_NONE;
			int32 Movement = INDEX_NONE;
			bool bLeft = true;
		};
		TArray<int64> Order;
		TMap<int64, TArray<FTurning>> Approaches;
		for (int32 LaneIndex = 0; LaneIndex < Traffic.Lanes.Num(); ++LaneIndex)
		{
			const FDreamCityLane& Lane = Traffic.Lanes[LaneIndex];
			const int32 SubEdge = Network.FindSubEdge(Lane.SubEdge);
			if (!Network.Nodes.IsValidIndex(Lane.ToNode) || Lane.Points.Num() < 2 || Lane.bBus || !Layout.Streets.Roads.IsValidIndex(SubEdge)
				|| !Layout.Streets.Roads[SubEdge].bGuides || RoadsAt(Layout, Lane.ToNode) < 3)
			{
				continue;
			}
			// Across the oncoming is towards the lanes of the road running the other way: the nearest of them where they leave
			// the node, on one side or the other of this one's end -- its left where the cross of the way and the step to it is
			// below nought, +Y being the right of +X.
			const FVector End = Lane.Points.Last();
			const FVector2D Way = FVector2D(End - Lane.Points.Last(1)).GetSafeNormal();
			double Nearest = TNumericLimits<double>::Max();
			double Side = 0.0;
			for (const FDreamCityLane& Other : Traffic.Lanes)
			{
				if (Other.SubEdge != Lane.SubEdge || Other.bForward == Lane.bForward || Other.Points.IsEmpty())
				{
					continue;
				}
				const double Distance = FVector::DistSquared2D(Other.Points[0], End);
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Side = FVector2D::CrossProduct(Way, FVector2D(Other.Points[0] - End));
				}
			}
			if (FMath::Abs(Side) < UE_KINDA_SMALL_NUMBER)
			{
				continue;
			}
			const bool bLeft = Side < 0.0;
			const EDreamCityTurn Across = bLeft ? EDreamCityTurn::Left : EDreamCityTurn::Right;
			const int64 Key = static_cast<int64>(SubEdge) * 2 + (Lane.bForward ? 1 : 0);
			for (int32 Movement = Lane.FirstMovement; Movement < Lane.FirstMovement + Lane.NumMovements; ++Movement)
			{
				if (Traffic.Movements.IsValidIndex(Movement) && Traffic.Movements[Movement].Turn == Across)
				{
					if (!Approaches.Contains(Key))
					{
						Order.Add(Key);
					}
					Approaches.FindOrAdd(Key).Add({ LaneIndex, Movement, bLeft });
				}
			}
		}

		TArray<FDreamCityGuideLine> Lines;
		for (const int64 Key : Order)
		{
			TArray<FTurning> Turning = Approaches[Key];
			// Two lanes turning onto one have no lines: a way that funnels them is left for the drivers to read.
			TMap<int32, int32> Onto;
			for (const FTurning& Each : Turning)
			{
				++Onto.FindOrAdd(Traffic.Movements[Each.Movement].To);
			}
			Turning.RemoveAll([&Onto, &Traffic](const FTurning& Each) { return Onto[Traffic.Movements[Each.Movement].To] > 1; });
			// From the middle of the road out: each lane's line on the middle's side, unless the lane beside it there drew it,
			// and its line on the far side.
			Turning.Sort([&Traffic](const FTurning& A, const FTurning& B)
			{
				return Traffic.Lanes[A.Lane].Ordinal != Traffic.Lanes[B.Lane].Ordinal ? Traffic.Lanes[A.Lane].Ordinal < Traffic.Lanes[B.Lane].Ordinal : A.Movement < B.Movement;
			});
			int32 Previous = INDEX_NONE;
			for (const FTurning& Each : Turning)
			{
				const FDreamCityLane& Lane = Traffic.Lanes[Each.Lane];
				const TArray<FVector> Path = Traffic.PathOf(Traffic.Movements[Each.Movement], WayPoints);
				if (Path.Num() < 2)
				{
					continue;
				}
				// The middle lies on the side the lane turns to: left of the way, below nought, where it turns left.
				const double Inner = (Each.bLeft ? -0.5 : 0.5) * Lane.Width;
				if (Previous == INDEX_NONE || Lane.Ordinal != Previous + 1)
				{
					Lines.Add({ Each.Movement, Beside(Path, Inner) });
				}
				Lines.Add({ Each.Movement, Beside(Path, -Inner) });
				Previous = Lane.Ordinal;
			}
		}
		return Lines;
	}

	TArray<TArray<FVector>> Dashes(const TConstArrayView<FVector> Line, const double DashLength, const double GapLength)
	{
		TArray<TArray<FVector>> Out;
		if (Line.Num() < 2 || DashLength <= 0.0)
		{
			return Out;
		}
		const double Period = DashLength + FMath::Max(GapLength, 0.0);
		// Where along the line each point is.
		TArray<double> Along;
		Along.Add(0.0);
		for (int32 Index = 1; Index < Line.Num(); ++Index)
		{
			Along.Add(Along.Last() + FVector::Dist(Line[Index - 1], Line[Index]));
		}
		const double Length = Along.Last();
		const auto PointAt = [&Line, &Along](const double S)
		{
			int32 Segment = 0;
			while (Segment + 2 < Along.Num() && Along[Segment + 1] < S)
			{
				++Segment;
			}
			const double Span = Along[Segment + 1] - Along[Segment];
			const double T = Span > 0.0 ? FMath::Clamp((S - Along[Segment]) / Span, 0.0, 1.0) : 0.0;
			return FMath::Lerp(Line[Segment], Line[Segment + 1], T);
		};
		for (double Start = 0.0; Start < Length; Start += Period)
		{
			const double End = FMath::Min(Start + DashLength, Length);
			if (End - Start < DashLength * 0.5)
			{
				break;
			}
			TArray<FVector>& Piece = Out.AddDefaulted_GetRef();
			Piece.Add(PointAt(Start));
			for (int32 Index = 1; Index + 1 < Line.Num(); ++Index)
			{
				if (Along[Index] > Start && Along[Index] < End)
				{
					Piece.Add(Line[Index]);
				}
			}
			Piece.Add(PointAt(End));
		}
		return Out;
	}
}
