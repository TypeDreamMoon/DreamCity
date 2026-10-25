// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGores.h"

#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityViaducts.h"

namespace DreamCityGoresPrivate
{
	using DreamCity::GoreNose;
	using DreamCity::GoreRise;

	/** Two edges this near meet, cm. */
	constexpr double Touching = 1.0;

	/** A road's way out of a node is measured to its middle this far out, or its last row where it is shorter, cm. */
	constexpr double WayReach = 1000.0;

	/** A road leaving the node: its sub-edge, its outer edges walked out from the node -- left and right as one leaves along
	 *  it -- and the way it leaves. */
	struct FLeg
	{
		int32 SubEdge = INDEX_NONE;
		TArray<FVector> Left;
		TArray<FVector> Right;
		FVector2D Way = FVector2D::ZeroVector;
	};

	/** Where on Far a rib from Point reaches: its closest point, and how far across, Toward the side Far lies on -- less than
	 *  nothing where Point lies on Far's road. False where Far has no segment to reach. */
	bool Reach(const FVector& Point, const TArray<FVector>& Far, const FVector2D& Toward, FVector& OutOther, double& OutGap)
	{
		const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(FVector2D(Point), Far, /*bClosed=*/false);
		if (Hit.Segment == INDEX_NONE)
		{
			return false;
		}
		OutOther = DreamCityGeometry::PointAtParam(Far, false, Hit.Param());
		OutGap = FVector2D::DotProduct(FVector2D(OutOther - Point), Toward) < 0.0 ? -Hit.Distance : Hit.Distance;
		return true;
	}

	/**
	 * The ribs of a gore walked along Near's edge across to Far's, Toward the side Far lies on: from each point of Near out to
	 * where the two are GoreNose apart -- its nose, a rib of its own there -- while they lie within GoreRise of each other in
	 * height, begun where Near's edge comes out from Far's road: where the two cross, or the last point they meet at. False
	 * where that leaves no gore.
	 */
	bool Walk(const TArray<FVector>& Near, const TArray<FVector>& Far, const FVector2D& Toward, TArray<FVector>& OutNear, TArray<FVector>& OutFar)
	{
		TArray<FVector> Ribs;
		TArray<FVector> Across;
		TArray<double> Gaps;
		for (const FVector& Point : Near)
		{
			FVector Other;
			double Gap = 0.0;
			if (!Reach(Point, Far, Toward, Other, Gap) || (Gap < 0.0 && !Gaps.IsEmpty() && Gaps.Last() > Touching))
			{
				break;
			}
			if (Gap >= GoreNose)
			{
				if (!Gaps.IsEmpty() && Gaps.Last() >= 0.0)
				{
					const FVector Nose = FMath::Lerp(Ribs.Last(), Point, (GoreNose - Gaps.Last()) / (Gap - Gaps.Last()));
					FVector NoseOther;
					double NoseGap = 0.0;
					if (Reach(Nose, Far, Toward, NoseOther, NoseGap) && NoseGap > Gaps.Last() && FMath::Abs(NoseOther.Z - Nose.Z) <= GoreRise)
					{
						Ribs.Add(Nose);
						Across.Add(NoseOther);
						Gaps.Add(NoseGap);
					}
				}
				break;
			}
			if (FMath::Abs(Other.Z - Point.Z) > GoreRise)
			{
				break;
			}
			Ribs.Add(Point);
			Across.Add(Other);
			Gaps.Add(Gap);
		}
		int32 First = 0;
		while (First + 1 < Gaps.Num() && Gaps[First + 1] <= Touching)
		{
			++First;
		}
		if (First + 1 >= Gaps.Num())
		{
			return false;
		}
		if (Gaps[First] < 0.0)
		{
			const FVector Crossing = FMath::Lerp(Ribs[First], Ribs[First + 1], -Gaps[First] / (Gaps[First + 1] - Gaps[First]));
			Ribs[First] = Crossing;
			Across[First] = Crossing;
		}
		else if (Gaps[First] <= Touching)
		{
			Across[First] = Ribs[First];
		}
		OutNear = TArray<FVector>(Ribs.GetData() + First, Ribs.Num() - First);
		OutFar = TArray<FVector>(Across.GetData() + First, Across.Num() - First);
		return true;
	}

	/** Whether the lane of Road nearest Side runs out along Out there. */
	bool RunsOut(const FDreamCityRoadSurface& Road, const FVector& Side, const FVector2D& Out)
	{
		double Nearest = TNumericLimits<double>::Max();
		bool bOut = false;
		for (const FDreamCityRoadLane& Lane : Road.Lanes)
		{
			const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(FVector2D(Side), Lane.Points, /*bClosed=*/false);
			if (Hit.Segment != INDEX_NONE && Hit.Distance < Nearest)
			{
				Nearest = Hit.Distance;
				bOut = FVector2D::DotProduct(FVector2D(Lane.Points[Hit.Segment + 1] - Lane.Points[Hit.Segment]), Out) > 0.0;
			}
		}
		return bOut;
	}
}

TArray<FVector> FDreamCityGore::Middle() const
{
	TArray<FVector> Out;
	for (int32 Rib = 0; Rib < Right.Num() && Rib < Left.Num(); ++Rib)
	{
		Out.Add((Right[Rib] + Left[Rib]) * 0.5);
	}
	return Out;
}

TArray<double> FDreamCityGore::Stations() const
{
	const TArray<FVector> Points = Middle();
	TArray<double> Out;
	for (int32 Rib = 0; Rib < Points.Num(); ++Rib)
	{
		Out.Add(Rib == 0 ? 0.0 : Out.Last() + FVector::Dist2D(Points[Rib - 1], Points[Rib]));
	}
	return Out;
}

double FDreamCityGore::Length() const
{
	const TArray<double> Along = Stations();
	return Along.IsEmpty() ? 0.0 : Along.Last();
}

double FDreamCityGore::Width() const
{
	return Right.IsEmpty() || Left.IsEmpty() ? 0.0 : FVector::Dist2D(Right.Last(), Left.Last());
}

TArray<FVector2D> FDreamCityGore::Outline() const
{
	TArray<FVector2D> Out;
	for (const FVector& Point : Right)
	{
		Out.Add(FVector2D(Point));
	}
	for (int32 Rib = Left.Num() - 1; Rib >= 0; --Rib)
	{
		if (!Out.Last().Equals(FVector2D(Left[Rib]), DreamCityGoresPrivate::Touching))
		{
			Out.Add(FVector2D(Left[Rib]));
		}
	}
	if (Out.Num() > 1 && Out.Last().Equals(Out[0], DreamCityGoresPrivate::Touching))
	{
		Out.Pop();
	}
	return Out;
}

double FDreamCityGore::HeightAt(const FVector2D& Point) const
{
	// Between its sides, as near to either as the point lies.
	const DreamCityGeometry::FPolylineHit OnRight = DreamCityGeometry::ClosestOnPolyline(Point, Right, /*bClosed=*/false);
	const DreamCityGeometry::FPolylineHit OnLeft = DreamCityGeometry::ClosestOnPolyline(Point, Left, /*bClosed=*/false);
	if (OnRight.Segment == INDEX_NONE || OnLeft.Segment == INDEX_NONE)
	{
		return Right.IsEmpty() ? 0.0 : Right[0].Z;
	}
	const double RightZ = DreamCityGeometry::PointAtParam(Right, false, OnRight.Param()).Z;
	const double LeftZ = DreamCityGeometry::PointAtParam(Left, false, OnLeft.Param()).Z;
	const double Across = OnRight.Distance + OnLeft.Distance;
	return Across > UE_DOUBLE_KINDA_SMALL_NUMBER ? FMath::Lerp(RightZ, LeftZ, OnRight.Distance / Across) : RightZ;
}

namespace DreamCity
{
	using namespace DreamCityGoresPrivate;

	TArray<FDreamCityGore> Gores(const FDreamCityLayout& Layout)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		TArray<FDreamCityGore> Out;
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			const FDreamCityNode& At = Network.Nodes[Node];
			const bool bDecked = At.Layer > 0;
			if (!bDecked && !(Streets.Junctions.IsValidIndex(Node) && Streets.Junctions[Node].bMerge))
			{
				continue;
			}
			TArray<FLeg> Legs;
			for (const FDreamCityNodeLink& Link : At.Links)
			{
				if (!Streets.Roads.IsValidIndex(Link.SubEdge) || Streets.Roads[Link.SubEdge].Carriageway.IsEmpty()
					|| (bDecked && Network.SubEdges[Link.SubEdge].Layer <= 0))
				{
					continue;
				}
				TArray<FVector> Left;
				TArray<FVector> Right;
				OuterRows(Streets.Roads[Link.SubEdge], Left, Right);
				const int32 Count = FMath::Min(Left.Num(), Right.Num());
				if (Count < 2)
				{
					continue;
				}
				FLeg& Leg = Legs.AddDefaulted_GetRef();
				Leg.SubEdge = Link.SubEdge;
				for (int32 Row = 0; Row < Count; ++Row)
				{
					Leg.Left.Add(Link.bLeaves ? Left[Row] : Right[Count - 1 - Row]);
					Leg.Right.Add(Link.bLeaves ? Right[Row] : Left[Count - 1 - Row]);
				}
				const FVector2D Start = FVector2D(Leg.Left[0] + Leg.Right[0]) * 0.5;
				for (int32 Row = 1; Row < Count && Leg.Way.IsZero(); ++Row)
				{
					const FVector2D Middle = FVector2D(Leg.Left[Row] + Leg.Right[Row]) * 0.5;
					if (FVector2D::Distance(Middle, Start) >= WayReach || Row + 1 == Count)
					{
						Leg.Way = (Middle - Start).GetSafeNormal();
					}
				}
			}
			for (int32 First = 0; First < Legs.Num(); ++First)
			{
				for (int32 Second = First + 1; Second < Legs.Num(); ++Second)
				{
					if (Legs[First].Way.IsZero() || Legs[Second].Way.IsZero() || FVector2D::DotProduct(Legs[First].Way, Legs[Second].Way) < FMath::Cos(GoreAngle))
					{
						continue;
					}
					// Walked along either's edge: a ramp's starts at its nose, far out from the node its road's starts at.
					for (const bool bSwap : { false, true })
					{
						const FLeg& A = bSwap ? Legs[Second] : Legs[First];
						const FLeg& B = bSwap ? Legs[First] : Legs[Second];
						// The edges that face each other: A's right where B lies to its right -- with X ahead, Y is to the right.
						const bool bBRight = FVector2D::CrossProduct(A.Way, B.Way) > 0.0;
						const FVector2D Toward = bBRight ? FVector2D(-A.Way.Y, A.Way.X) : FVector2D(A.Way.Y, -A.Way.X);
						TArray<FVector> NearSide;
						TArray<FVector> FarSide;
						if (!Walk(bBRight ? A.Right : A.Left, bBRight ? B.Left : B.Right, Toward, NearSide, FarSide))
						{
							continue;
						}
						FDreamCityGore& Gore = Out.AddDefaulted_GetRef();
						Gore.Node = Node;
						Gore.Near = A.SubEdge;
						Gore.Far = B.SubEdge;
						Gore.bDecked = bDecked;
						// Near's edge is on the gore's left where Far lies to its right, as one looks out along it.
						Gore.Right = bBRight ? FarSide : NearSide;
						Gore.Left = bBRight ? NearSide : FarSide;
						const TArray<FVector> Middle = Gore.Middle();
						const FVector2D Outward = FVector2D(Middle.Last() - Middle[0]).GetSafeNormal();
						const int32 Halfway = NearSide.Num() / 2;
						Gore.bFaced = RunsOut(Streets.Roads[A.SubEdge], NearSide[Halfway], Outward) || RunsOut(Streets.Roads[B.SubEdge], FarSide[Halfway], Outward);
						break;
					}
				}
			}
		}
		return Out;
	}
}
