// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStreets.h"

#include "Algo/Reverse.h"
#include "DreamCityBlocks.h"
#include "DreamCityGeometry.h"
#include "DreamCityGores.h"
#include "DreamCityJunctionMerge.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityRoadNetwork.h"

namespace DreamCityStreetsPrivate
{
	/** How round a corner between two roads off the ground is at most, where they have no sidewalk, cm. */
	constexpr double RaisedCornerRadius = 100.0;

	double Length2D(const TArray<FVector>& Points)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
		}
		return Sum;
	}

	bool IsRoad(const FDreamCityNetwork& Network, const int32 SubEdge)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		return Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road;
	}

	/** Laid by a fill: a road with no source of its own, not drawn by hand as a small one. */
	bool IsLaid(const FDreamCityNetwork& Network, const int32 SubEdge)
	{
		const FDreamCityParentEdge* Parent = IsRoad(Network, SubEdge) ? &Network.ParentEdges[Network.SubEdges[SubEdge].ParentIndex] : nullptr;
		return Parent && !Parent->Source.IsValid() && !Parent->bDrawnNew;
	}

	/** Away from the node along the sub-edge's first stretch: the direction a road surface starts out in. */
	FVector2D LeavingDirection(const FDreamCitySubEdge& Edge, const bool bLeaves)
	{
		const TArray<FVector>& Points = Edge.Points;
		const int32 Num = Points.Num();
		if (Num < 2)
		{
			return FVector2D::ZeroVector;
		}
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

	/** How far from the node the sub-edge's first stretch runs: to the first of its points a centimetre or more away. */
	double FirstStretch(const FDreamCitySubEdge& Edge, const bool bLeaves)
	{
		const TArray<FVector>& Points = Edge.Points;
		const int32 Num = Points.Num();
		double Walked = 0;
		const FVector2D From(bLeaves ? Points[0] : Points[Num - 1]);
		for (int32 Step = 1; Step < Num; ++Step)
		{
			const FVector2D Previous(bLeaves ? Points[Step - 1] : Points[Num - Step]);
			const FVector2D To(bLeaves ? Points[Step] : Points[Num - 1 - Step]);
			Walked += FVector2D::Distance(Previous, To);
			if (!To.Equals(From, 1.0))
			{
				return Walked;
			}
		}
		return Walked;
	}

	/** The point Distance along a polyline from its start, heights kept. */
	FVector PointAlong(const TArray<FVector>& Points, const double Distance)
	{
		double Walked = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const double Span = FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
			if (Span > 0 && Walked + Span >= Distance)
			{
				return FMath::Lerp(Points[Index - 1], Points[Index], FMath::Clamp((Distance - Walked) / Span, 0.0, 1.0));
			}
			Walked += Span;
		}
		return Points.Last();
	}

	/**
	 * A road's centreline with each end aimed somewhere -- a distance along it from its node, 0 for not -- run straight
	 * from the node to the point it is aimed at, and on from there as it was.
	 */
	TArray<FVector> AimedCentreline(const TArray<FVector>& Points, const double AimStart, const double AimEnd)
	{
		const double Length = Length2D(Points);
		const double From = FMath::Max(AimStart, 0.0);
		const double To = Length - FMath::Max(AimEnd, 0.0);
		TArray<FVector> Out = { Points[0] };
		if (AimStart > 0)
		{
			Out.Add(PointAlong(Points, From));
		}
		double Walked = 0;
		for (int32 Index = 1; Index + 1 < Points.Num(); ++Index)
		{
			Walked += FVector2D::Distance(FVector2D(Points[Index - 1]), FVector2D(Points[Index]));
			if (Walked > From + 1.0 && Walked < To - 1.0)
			{
				Out.Add(Points[Index]);
			}
		}
		if (AimEnd > 0 && To > From)
		{
			Out.Add(PointAlong(Points, To));
		}
		Out.Add(Points.Last());
		return Out;
	}

	/**
	 * A centreline that runs straight from its first point along Direction past Reach: as it is where it already does,
	 * else straight for Reach and RunOut more, then on as drawn from the first of its points lying further that way. As
	 * it is where none does.
	 */
	TArray<FVector> StraightFrom(const TArray<FVector>& Points, const FVector2D& Direction, const double Reach, const double RunOut)
	{
		if (Points.Num() < 2 || Direction.IsNearlyZero() || Reach <= 0)
		{
			return Points;
		}
		const FVector2D From(Points[0]);
		double Straight = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			const FVector2D Span = FVector2D(Points[Index]) - FVector2D(Points[Index - 1]);
			const double Size = Span.Size();
			if (Size >= 1.0 && (FVector2D::DotProduct(Span, Direction) <= 0 || FMath::Abs(FVector2D::CrossProduct(Span / Size, Direction)) > 1e-3))
			{
				break;
			}
			Straight += Size;
		}
		if (Straight >= Reach + 1.0)
		{
			return Points;
		}
		const double Run = Reach + RunOut;
		int32 Beyond = INDEX_NONE;
		for (int32 Index = 1; Index < Points.Num() && Beyond == INDEX_NONE; ++Index)
		{
			Beyond = FVector2D::DotProduct(FVector2D(Points[Index]) - From, Direction) > Run + 1.0 ? Index : INDEX_NONE;
		}
		if (Beyond == INDEX_NONE)
		{
			return Points;
		}
		TArray<FVector> Out = { Points[0], FVector(From + Direction * Run, PointAlong(Points, Run).Z) };
		Out.Append(&Points[Beyond], Points.Num() - Beyond);
		return Out;
	}

	double Area(const TArray<FVector2D>& Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Sum += A.X * B.Y - B.X * A.Y;
		}
		return Sum * 0.5;
	}

	void AddCounterClockwise(TArray<TArray<FVector2D>>& Out, TArray<FVector2D> Ring)
	{
		const double Signed = Area(Ring);
		if (Ring.Num() < 3 || FMath::Abs(Signed) < 1.0)
		{
			return;
		}
		if (Signed < 0)
		{
			Algo::Reverse(Ring);
		}
		Out.Add(MoveTemp(Ring));
	}

	TArray<FVector2D> Outline(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Strip.Right[Index]));
		}
		return Ring;
	}

	FDreamCityDiagnostic Diagnostic(const TCHAR* Code, const EDreamCityDiagnosticSeverity Severity, const FString& Message, TArray<FDreamCityId> Ids)
	{
		FDreamCityDiagnostic Out;
		Out.Code = Code;
		Out.Severity = Severity;
		Out.Message = Message;
		Out.Ids = MoveTemp(Ids);
		return Out;
	}
}

namespace DreamCityStreetsPrivate
{
	/** A node's road legs as junction shaping takes them, with the network link each one is. */
	void LegsOf(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const int32 Node, TArray<FDreamCityJunctionLeg>& OutLegs, TArray<int32>& OutLinks)
	{
		const FDreamCityNode& Source = Network.Nodes[Node];
		int32 RoadCount = 0;
		bool bControlled = false;
		for (const FDreamCityNodeLink& Link : Source.Links)
		{
			const bool bRoad = IsRoad(Network, Link.SubEdge);
			RoadCount += bRoad ? 1 : 0;
			bControlled |= bRoad && Settings.ClassOf(Network.SubEdges[Link.SubEdge].Class).bControlled;
		}
		for (int32 LinkIndex = 0; LinkIndex < Source.Links.Num(); ++LinkIndex)
		{
			const FDreamCityNodeLink& Link = Source.Links[LinkIndex];
			if (!IsRoad(Network, Link.SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
			const FDreamCityStreetClass& Class = Settings.ClassOf(Edge.Class);
			FDreamCityJunctionLeg& Leg = OutLegs.AddDefaulted_GetRef();
			Leg.SubEdge = Edge.Id;
			Leg.Direction = LeavingDirection(Edge, Link.bLeaves);
			Leg.LeftHalfWidth = Edge.Width * 0.5;
			Leg.RightHalfWidth = Edge.Width * 0.5;
			// A roundabout's ring has no sidewalk on its island's side -- the left of its way where traffic keeps right -- and
			// nobody crosses it at its junctions.
			const bool bIslandLeft = Edge.bRoundabout && Link.bLeaves == Settings.bKeepRight;
			const bool bIslandRight = Edge.bRoundabout && !bIslandLeft;
			Leg.LeftSidewalk = bIslandLeft ? 0.0 : Edge.Sidewalk;
			Leg.RightSidewalk = bIslandRight ? 0.0 : Edge.Sidewalk;
			// Off the ground a corner turns no kerb anyone walks round: a nose where two decks part, not a fillet that would leave a
			// hole in them.
			Leg.CornerRadius = Source.Layer != 0 && Edge.Sidewalk <= 0 ? FMath::Min(Class.CornerRadius, RaisedCornerRadius) : Class.CornerRadius;
			Leg.bControlled = Class.bControlled;
			// A raised road with no sidewalk, a rail, has no pedestrians to cross it, and nobody crosses where a freeway runs.
			Leg.CrossingDepth = RoadCount >= 3 && !bControlled && !Class.bFoot && !Edge.bRoundabout && (Edge.Layer == 0 || Edge.Sidewalk > 0) ? Class.CrossingDepth : 0.0;
			OutLinks.Add(LinkIndex);
		}

		// A roundabout's ring through the node, a road coming in: the two legs round the ring carry their centrelines from the
		// node and the middle of the circle they run round -- through the node and a point a third of the way along each -- so
		// that the junction is shaped for its curve (DreamCityJunction.h).
		TArray<int32> Round;
		for (int32 Leg = 0; Leg < OutLegs.Num(); ++Leg)
		{
			if (Network.SubEdges[Source.Links[OutLinks[Leg]].SubEdge].bRoundabout)
			{
				Round.Add(Leg);
			}
		}
		if (Round.Num() != 2 || OutLegs.Num() < 3)
		{
			return;
		}
		TArray<FVector2D> Lines[2];
		for (int32 Each = 0; Each < 2; ++Each)
		{
			const FDreamCityNodeLink& Link = Source.Links[OutLinks[Round[Each]]];
			const TArray<FVector>& Points = Network.SubEdges[Link.SubEdge].Points;
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				Lines[Each].Add(FVector2D(Points[Link.bLeaves ? Index : Points.Num() - 1 - Index]));
			}
		}
		if (Lines[0].Num() < 3 || Lines[1].Num() < 3)
		{
			return;
		}
		// The circle through three points, from the first of them.
		const FVector2D Here(Source.Position);
		const FVector2D A = Lines[0][Lines[0].Num() / 3] - Here;
		const FVector2D B = Lines[1][Lines[1].Num() / 3] - Here;
		const double Twice = 2.0 * FVector2D::CrossProduct(A, B);
		if (FMath::Abs(Twice) < 1.0)
		{
			return;
		}
		const FVector2D Middle = Here + FVector2D(B.Y * A.SizeSquared() - A.Y * B.SizeSquared(), A.X * B.SizeSquared() - B.X * A.SizeSquared()) / Twice;
		for (int32 Each = 0; Each < 2; ++Each)
		{
			OutLegs[Round[Each]].Ring = MoveTemp(Lines[Each]);
			OutLegs[Round[Each]].RingCenter = Middle;
		}
	}
}


TArray<TArray<FVector2D>> FDreamCityStreets::NodeSurface(const int32 Node) const
{
	using namespace DreamCityStreetsPrivate;

	TArray<TArray<FVector2D>> Out;
	if (!Junctions.IsValidIndex(Node))
	{
		return Out;
	}
	const FDreamCityJunction& Junction = Junctions[Node];
	// Where ramps meet a freeway, their tapers alone: the freeway runs on through the node.
	if (Junction.bMerge)
	{
		Out.Append(Junction.Tapers);
		return Out;
	}
	// The face as a fan round the node -- each road's mouth and each corner, a piece apiece -- so a face that crosses
	// itself, where overlapping junctions were cut short, still covers what it should.
	const FVector2D Center = NodeCenters.IsValidIndex(Node) ? NodeCenters[Node] : FVector2D::ZeroVector;
	if (!Junction.Polygon.IsEmpty())
	{
		for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
		{
			AddCounterClockwise(Out, { Center, Cut.Left, Cut.Right });
		}
		for (const TArray<FVector2D>& Line : Junction.Kerbs)
		{
			TArray<FVector2D> Piece = { Center };
			Piece.Append(Line);
			AddCounterClockwise(Out, MoveTemp(Piece));
		}
	}
	for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
	{
		// The kerb runs from one road's cut to the next; the street line behind it, back again.
		TArray<FVector2D> Piece = Junction.Kerbs[Corner];
		for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
		{
			Piece.Add(Junction.StreetLines[Corner][Index]);
		}
		AddCounterClockwise(Out, MoveTemp(Piece));
	}
	return Out;
}

TArray<TArray<FVector2D>> FDreamCityStreets::RoadSurface(const int32 SubEdge) const
{
	using namespace DreamCityStreetsPrivate;

	TArray<TArray<FVector2D>> Out;
	if (!Roads.IsValidIndex(SubEdge))
	{
		return Out;
	}
	const FDreamCityRoadSurface& Road = Roads[SubEdge];
	for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
	{
		if (!Strip->IsEmpty())
		{
			AddCounterClockwise(Out, Outline(*Strip));
		}
	}
	return Out;
}

TArray<TArray<FVector>> FDreamCityStreets::NodeRings(const int32 Node, const double Z) const
{
	TArray<TArray<FVector>> Out;
	const TArray<TArray<FVector2D>> Pieces = NodeSurface(Node);
	if (!Junctions.IsValidIndex(Node))
	{
		return Out;
	}
	const FDreamCityJunction& Junction = Junctions[Node];
	for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
	{
		// A merge's pieces are its tapers, in order.
		const TArray<double>* Heights = Junction.bMerge && Junction.TaperHeights.IsValidIndex(Piece) && Junction.TaperHeights[Piece].Num() == Pieces[Piece].Num()
			? &Junction.TaperHeights[Piece] : nullptr;
		TArray<FVector>& Ring = Out.AddDefaulted_GetRef();
		for (int32 Corner = 0; Corner < Pieces[Piece].Num(); ++Corner)
		{
			Ring.Emplace(Pieces[Piece][Corner], Heights ? (*Heights)[Corner] : FaceHeight(Node, Z, Pieces[Piece][Corner]));
		}
	}
	return Out;
}

double FDreamCityStreets::FaceHeight(const int32 Node, const double Z, const FVector2D& Point) const
{
	if (!Junctions.IsValidIndex(Node) || !NodeCenters.IsValidIndex(Node))
	{
		return Z;
	}
	return Z + FVector2D::DotProduct(Junctions[Node].Tilt, Point - NodeCenters[Node]);
}

double FDreamCityStreets::KerbOf(const int32 SubEdge, const bool bRight) const
{
	if (!Roads.IsValidIndex(SubEdge) || Roads[SubEdge].bFoot)
	{
		return 0.0;
	}
	const FDreamCityRoadStrip& Sidewalk = bRight ? Roads[SubEdge].RightSidewalk : Roads[SubEdge].LeftSidewalk;
	return Sidewalk.IsEmpty() ? 0.0 : Kerb;
}

double FDreamCityStreets::BlockKerb(const FDreamCityBlock& Block) const
{
	for (const FDreamCityBlockSide& Side : Block.Sides)
	{
		if (KerbOf(Side.SubEdge, Side.bRight) > 0.0)
		{
			return Kerb;
		}
	}
	return 0.0;
}

double FDreamCityStreets::CornerKerb(const FDreamCityNetwork& Network, const int32 Node) const
{
	if (!Network.Nodes.IsValidIndex(Node))
	{
		return 0.0;
	}
	for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
	{
		if (!Roads.IsValidIndex(Link.SubEdge) || !Roads[Link.SubEdge].bFoot)
		{
			return Kerb;
		}
	}
	return 0.0;
}

namespace DreamCityStreetsPrivate
{
	/** The middles of a strip's rows, from the end at a node outward: from its first row where the road leaves the node,
	 *  from its last where it arrives. */
	TArray<FVector> MiddlesFrom(const FDreamCityRoadStrip& Strip, const bool bLeaves)
	{
		TArray<FVector> Middles;
		for (int32 Row = 0; Row < Strip.Left.Num() && Row < Strip.Right.Num(); ++Row)
		{
			Middles.Add((Strip.Left[Row] + Strip.Right[Row]) * 0.5);
		}
		if (!bLeaves)
		{
			Algo::Reverse(Middles);
		}
		return Middles;
	}

	/** How far along a polyline a point lies, where it comes nearest, and the height there. */
	double StationOn(const TArray<FVector>& Line, const TArray<double>& Stations, const FVector2D& Point, double* OutZ = nullptr)
	{
		const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Line, false);
		if (Hit.Segment == INDEX_NONE)
		{
			if (OutZ)
			{
				*OutZ = Line.IsEmpty() ? 0.0 : Line[0].Z;
			}
			return 0.0;
		}
		if (OutZ)
		{
			*OutZ = FMath::Lerp(Line[Hit.Segment].Z, Line[Hit.Segment + 1].Z, Hit.T);
		}
		return FMath::Lerp(Stations[Hit.Segment], Stations[Hit.Segment + 1], Hit.T);
	}

	TArray<double> StationsOf(const TArray<FVector>& Line)
	{
		TArray<double> Stations;
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			Stations.Add(Index == 0 ? 0.0 : Stations.Last() + FVector2D::Distance(FVector2D(Line[Index - 1]), FVector2D(Line[Index])));
		}
		return Stations;
	}

	/** A ramp that meets a freeway (FDreamCityJunction::bMerge) is given a point of its centreline at least this often, cm, so
	 *  that its surface has the rows to keep level with the freeway out to its gore's nose and ease off it from there
	 *  (DreamCity::FitMerges). */
	constexpr double MergeRowStep = 500.0;

	/** Line with a point at least every Step between its own, in plan. */
	TArray<FVector> Densified(const TArray<FVector>& Line, const double Step)
	{
		TArray<FVector> Out;
		for (int32 Index = 0; Index < Line.Num(); ++Index)
		{
			if (Index > 0)
			{
				const int32 Steps = FMath::CeilToInt32(FVector::Dist2D(Line[Index - 1], Line[Index]) / Step);
				for (int32 Each = 1; Each < Steps; ++Each)
				{
					Out.Add(FMath::Lerp(Line[Index - 1], Line[Index], double(Each) / Steps));
				}
			}
			Out.Add(Line[Index]);
		}
		return Out;
	}

	/** Raises a road as RiseAt says at each station along Rows -- its rows' middles from the end they start from -- its
	 *  surface, its paint and its lanes. */
	void LiftRoad(FDreamCityRoadSurface& Road, const TArray<FVector>& Rows, TFunctionRef<double(double Station)> RiseAt)
	{
		const TArray<double> Stations = StationsOf(Rows);
		const auto Lift = [&Rows, &Stations, &RiseAt](TArray<FVector>& Points)
		{
			for (FVector& Point : Points)
			{
				Point.Z += RiseAt(StationOn(Rows, Stations, FVector2D(Point)));
			}
		};
		Road.ForEachStrip([&Lift](FDreamCityRoadStrip& Strip)
		{
			Lift(Strip.Left);
			Lift(Strip.Right);
		});
		for (FDreamCityRoadMarking& Marking : Road.Markings)
		{
			Lift(Marking.Points);
		}
		for (FDreamCityRoadLane& Lane : Road.Lanes)
		{
			Lift(Lane.Points);
		}
	}
}

namespace DreamCityStreetsPrivate
{
	/** A merge's freeway through its node: the middles of its rows in along one leg and out along the other, and half its
	 *  width, kerb to kerb, where it comes into the node. False where it has none. */
	bool MergeFreeway(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, const int32 Node, TArray<FVector>& OutFreeway, double& OutHalf)
	{
		const FDreamCityJunction& Junction = Streets.Junctions[Node];
		const TArray<int32>& Legs = Streets.LegLinks[Node];
		OutFreeway.Reset();
		OutHalf = 0.0;
		for (int32 Leg = 0; Leg < Legs.Num() && Leg < Junction.Cuts.Num(); ++Leg)
		{
			const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Legs[Leg]];
			if (!Streets.Roads.IsValidIndex(Link.SubEdge) || Junction.Cuts[Leg].Setback > 0)
			{
				continue;
			}
			const FDreamCityRoadStrip& Carriageway = Streets.Roads[Link.SubEdge].Carriageway;
			TArray<FVector> Rows = MiddlesFrom(Carriageway, Link.bLeaves);
			if (OutFreeway.IsEmpty())
			{
				Algo::Reverse(Rows);
				OutFreeway = MoveTemp(Rows);
				OutHalf = Carriageway.Left.IsEmpty() || Carriageway.Right.IsEmpty() ? 0.0 : FVector2D::Distance(FVector2D(Carriageway.Left[0]), FVector2D(Carriageway.Right[0])) * 0.5;
			}
			else
			{
				OutFreeway.Append(Rows);
			}
		}
		return OutFreeway.Num() >= 2;
	}

	/**
	 * How far out from its nose a ramp keeps level with the freeway it meets at Node, along Rows -- its rows' middles from the
	 * nose: to its first row past the gore's nose, where its kerb is GoreNose clear of the freeway's, its own profile from
	 * there, as a ramp's is -- a row, so that its surface turns there and not across the stretch the gore's nose lies in --
	 * and no further than half its length. 0 for a road that is no ramp at a merge there.
	 */
	double HeldOut(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, const int32 Node, const int32 SubEdge, const TArray<FVector>& Rows)
	{
		if (!Streets.Junctions.IsValidIndex(Node) || !Streets.Junctions[Node].bMerge || Rows.Num() < 2)
		{
			return 0.0;
		}
		const FDreamCityJunction& Junction = Streets.Junctions[Node];
		const TArray<int32>& Legs = Streets.LegLinks[Node];
		const int32 Leg = Legs.IndexOfByPredicate([&Network, Node, SubEdge](const int32 Link) { return Network.Nodes[Node].Links[Link].SubEdge == SubEdge; });
		TArray<FVector> Freeway;
		double FreewayHalf = 0.0;
		if (!Junction.Cuts.IsValidIndex(Leg) || Junction.Cuts[Leg].Setback <= 0 || !MergeFreeway(Network, Streets, Node, Freeway, FreewayHalf))
		{
			return 0.0;
		}
		const FDreamCityRoadStrip& Carriageway = Streets.Roads[SubEdge].Carriageway;
		const double RampHalf = FVector2D::Distance(FVector2D(Carriageway.Left[0]), FVector2D(Carriageway.Right[0])) * 0.5;
		const TArray<double> Stations = StationsOf(Rows);
		const auto Clear = [&Freeway, FreewayHalf, RampHalf](const FVector& Row)
		{
			return DreamCityGeometry::ClosestOnPolyline(FVector2D(Row), Freeway, false).Distance - FreewayHalf - RampHalf;
		};
		double Held = 0.0;
		for (int32 Row = 1; Row < Rows.Num() && Stations[Row] <= Stations.Last() * 0.5; ++Row)
		{
			Held = Stations[Row];
			if (Clear(Rows[Row]) >= DreamCity::GoreNose)
			{
				break;
			}
		}
		return Held;
	}

	/** How far in from its far end -- the end at its other node -- a road keeps level with a freeway it meets there as a ramp:
	 *  where a rise at this end eases out by. */
	double HeldAtFarEnd(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, const FDreamCityNodeLink& Link)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
		return HeldOut(Network, Streets, Link.bLeaves ? Edge.EndNode : Edge.StartNode, Link.SubEdge, MiddlesFrom(Streets.Roads[Link.SubEdge].Carriageway, !Link.bLeaves));
	}

	/** The middle of a road's rows a station along them, by straight lines between. */
	FVector RowAt(const TArray<FVector>& Rows, const TArray<double>& Stations, const double Station)
	{
		int32 Segment = 0;
		while (Segment + 2 < Stations.Num() && Stations[Segment + 1] < Station)
		{
			++Segment;
		}
		const double Span = Stations[Segment + 1] - Stations[Segment];
		return FMath::Lerp(Rows[Segment], Rows[Segment + 1], Span > 0.0 ? FMath::Clamp((Station - Stations[Segment]) / Span, 0.0, 1.0) : 0.0);
	}
}

namespace DreamCity
{
	void FitLandings(const FDreamCityNetwork& Network, FDreamCityStreets& Streets)
	{
		using namespace DreamCityStreetsPrivate;

		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num() && Node < Streets.LegLinks.Num(); ++Node)
		{
			if (Streets.Junctions[Node].bMerge)
			{
				continue;
			}
			const double Z = Network.Nodes[Node].Position.Z;
			for (const int32 LinkIndex : Streets.LegLinks[Node])
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[LinkIndex];
				if (!Streets.Roads.IsValidIndex(Link.SubEdge) || !Network.SubEdges.IsValidIndex(Link.SubEdge) || Network.SubEdges[Link.SubEdge].Layer == 0)
				{
					continue;
				}
				FDreamCityRoadSurface& Road = Streets.Roads[Link.SubEdge];
				const TArray<FVector> Rows = MiddlesFrom(Road.Carriageway, Link.bLeaves);
				if (Rows.Num() < 2)
				{
					continue;
				}
				const double Rise = Streets.FaceHeight(Node, Z, FVector2D(Rows[0])) - Rows[0].Z;
				if (FMath::Abs(Rise) >= 1.0)
				{
					// The whole rise at the cut, none where the road's far end keeps level with a freeway it merges with -- at its far
					// end where it does not -- in proportion between.
					const double Reach = FMath::Max(StationsOf(Rows).Last() - HeldAtFarEnd(Network, Streets, Link), 1.0);
					LiftRoad(Road, Rows, [Rise, Reach](const double Station) { return Rise * FMath::Clamp(1.0 - Station / Reach, 0.0, 1.0); });
				}
			}
		}
	}

	void FitMerges(const FDreamCityNetwork& Network, FDreamCityStreets& Streets)
	{
		using namespace DreamCityStreetsPrivate;

		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num() && Node < Streets.LegLinks.Num(); ++Node)
		{
			FDreamCityJunction& Junction = Streets.Junctions[Node];
			TArray<FVector> Freeway;
			double FreewayHalf = 0.0;
			if (!Junction.bMerge || !MergeFreeway(Network, Streets, Node, Freeway, FreewayHalf))
			{
				continue;
			}
			const TArray<int32>& Legs = Streets.LegLinks[Node];
			const TArray<double> FreewayStations = StationsOf(Freeway);
			const auto FreewayZ = [&Freeway, &FreewayStations](const FVector2D& Point)
			{
				double Z = 0;
				StationOn(Freeway, FreewayStations, Point, &Z);
				return Z;
			};
			const auto FreewayStation = [&Freeway, &FreewayStations](const FVector2D& Point) { return StationOn(Freeway, FreewayStations, Point); };
			// Each ramp, cut at its nose: level with the freeway, its grade the freeway's, out to its gore's nose; from there the
			// rise that brought it level easing out to none where its far end keeps level with a freeway it merges with -- at its
			// far end where it does not -- in proportion between.
			for (int32 Leg = 0; Leg < Legs.Num() && Leg < Junction.Cuts.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Legs[Leg]];
				if (Junction.Cuts[Leg].Setback <= 0 || !Streets.Roads.IsValidIndex(Link.SubEdge))
				{
					continue;
				}
				FDreamCityRoadSurface& Road = Streets.Roads[Link.SubEdge];
				const TArray<FVector> Rows = MiddlesFrom(Road.Carriageway, Link.bLeaves);
				if (Rows.Num() < 2)
				{
					continue;
				}
				const TArray<double> Stations = StationsOf(Rows);
				const double Held = HeldOut(Network, Streets, Node, Link.SubEdge, Rows);
				const double Reach = FMath::Max(Stations.Last() - HeldAtFarEnd(Network, Streets, Link), Held + 1.0);
				const auto Level = [&Rows, &Stations, &FreewayZ](const double Station)
				{
					const FVector Row = RowAt(Rows, Stations, Station);
					return FreewayZ(FVector2D(Row)) - Row.Z;
				};
				const double AtHeld = Level(Held);
				LiftRoad(Road, Rows, [&Level, Held, AtHeld, Reach](const double Station)
				{
					return Station <= Held ? Level(Station) : AtHeld * FMath::Clamp(1.0 - (Station - Held) / (Reach - Held), 0.0, 1.0);
				});
			}
			// Each taper's outline a point wherever along it the freeway has a row, each at the freeway's height where it
			// lies: a taper runs along the freeway for 90 m, over which its profile bends, and drawn from its corners alone it
			// would cut straight across that, standing above the deck where the freeway crests and sinking below it where it
			// sags. Points anywhere else would still miss each bend by a little, and open a crack along the kerb they share.
			Junction.TaperHeights.Reset();
			for (TArray<FVector2D>& Taper : Junction.Tapers)
			{
				TArray<FVector2D> Dense;
				for (int32 Corner = 0; Corner < Taper.Num(); ++Corner)
				{
					const FVector2D& A = Taper[Corner];
					const FVector2D& B = Taper[(Corner + 1) % Taper.Num()];
					Dense.Add(A);
					const double FromA = FreewayStation(A);
					const double FromB = FreewayStation(B);
					if (FMath::Abs(FromB - FromA) < 1.0)
					{
						continue;
					}
					// The two freeway roads meet in a row each at the node, one station twice.
					const bool bOnward = FromB > FromA;
					double Last = FromA;
					for (int32 Row = 0; Row < FreewayStations.Num(); ++Row)
					{
						const double Station = FreewayStations[bOnward ? Row : FreewayStations.Num() - 1 - Row];
						const double T = (Station - FromA) / (FromB - FromA);
						if (T > 0.0 && T < 1.0 && FMath::Abs(Station - Last) >= 1.0 && FMath::Abs(Station - FromB) >= 1.0)
						{
							Dense.Add(FMath::Lerp(A, B, T));
							Last = Station;
						}
					}
				}
				Taper = MoveTemp(Dense);
				TArray<double>& Heights = Junction.TaperHeights.AddDefaulted_GetRef();
				for (const FVector2D& Corner : Taper)
				{
					Heights.Add(FreewayZ(Corner));
				}
			}
		}
	}

	FDreamCityStreets ShapeStreets(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings)
	{
		using namespace DreamCityStreetsPrivate;

		FDreamCityStreets Out;
		Out.Kerb = FMath::Max(Settings.Kerb, 0.0);
		const int32 NumNodes = Network.Nodes.Num();
		const int32 NumEdges = Network.SubEdges.Num();
		Out.Junctions.SetNum(NumNodes);
		Out.LegLinks.SetNum(NumNodes);
		Out.Roads.SetNum(NumEdges);
		Out.Overlaps.Init(0.0, NumEdges);
		Out.Spare.Init(0.0, NumEdges);

		// Every node's roads, each free to reach as far as it likes.
		TArray<FDreamCityJunctionInput> Inputs;
		Inputs.SetNum(NumNodes);
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			FDreamCityJunctionInput& Input = Inputs[Node];
			Input.Node = Network.Nodes[Node].Id;
			Input.Center = FVector2D(Network.Nodes[Node].Position);
			LegsOf(Network, Settings, Node, Input.Legs, Out.LegLinks[Node]);
		}

		// What each end of each road asks for: its junction's cut, and its crossing. Shaping a junction reads nothing but its
		// input, so a junction is asked again only when a round has aimed its roads anew since.
		TArray<double> AskStart;
		TArray<double> AskEnd;
		AskStart.Init(0.0, NumEdges);
		AskEnd.Init(0.0, NumEdges);
		TArray<bool> bToAsk;
		bToAsk.Init(true, NumNodes);
		TArray<bool> bMergeAt;
		bMergeAt.Init(false, NumNodes);
		const auto Ask = [&]()
		{
			for (int32 Node = 0; Node < NumNodes; ++Node)
			{
				if (!bToAsk[Node])
				{
					continue;
				}
				bToAsk[Node] = false;
				const FDreamCityJunction Free = ShapeJunction(Inputs[Node]);
				bMergeAt[Node] = Free.bMerge;
				for (int32 Leg = 0; Leg < Inputs[Node].Legs.Num(); ++Leg)
				{
					const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Out.LegLinks[Node][Leg]];
					(Link.bLeaves ? AskStart : AskEnd)[Link.SubEdge] = Free.Cuts[Leg].Needed + Inputs[Node].Legs[Leg].CrossingDepth;
				}
			}
		};
		Ask();

		// A road that bends before its junction's cut -- a drawn road's gentle turns, a road bent where it leaves, one
		// whose node a merge moved; never a roundabout's ring -- is aimed instead at where it is a run-out past its cut and crossing, as wide as
		// its side, and its surface runs straight there from the node: the junction is shaped for the way the road
		// goes, and the road meets it where it cut it. Aiming a road anew changes what its junction asks, so again until
		// no aim moves, a few rounds at most; a road once aimed stays aimed, so no two rounds undo each other.
		TArray<double> Lengths;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			Lengths.Add(Length2D(Edge.Points));
		}
		TArray<double> AimStart;
		TArray<double> AimEnd;
		AimStart.Init(0.0, NumEdges);
		AimEnd.Init(0.0, NumEdges);
		for (int32 Round = 0; Round < 4; ++Round)
		{
			bool bAimed = false;
			for (int32 Node = 0; Node < NumNodes; ++Node)
			{
				FDreamCityJunctionInput& Input = Inputs[Node];
				for (int32 Leg = 0; Leg < Input.Legs.Num(); ++Leg)
				{
					const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Out.LegLinks[Node][Leg]];
					const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
					// A ring's junction is shaped for the ring's curve: the ring runs round it as drawn.
					if (Edge.StartNode == Edge.EndNode || !Input.Legs[Leg].Ring.IsEmpty())
					{
						continue;
					}
					const double Length = Lengths[Link.SubEdge];
					const double Here = (Link.bLeaves ? AskStart : AskEnd)[Link.SubEdge];
					const double There = (Link.bLeaves ? AskEnd : AskStart)[Link.SubEdge];
					double& Aimed = (Link.bLeaves ? AimStart : AimEnd)[Link.SubEdge];
					if (Aimed == 0 && FirstStretch(Edge, Link.bLeaves) > Here - Input.Legs[Leg].CrossingDepth)
					{
						continue;
					}
					// Within its share of the road: half of what is left between the two ends' asks, or, where they
					// overlap, its part of the road in proportion.
					const double Free = FMath::Max(Length - Here - There, 0.0);
					const double Share = Here + There > Length && Here + There > 0 ? Length * Here / (Here + There) : Here;
					const double Aim = FMath::Min(Share + FMath::Min(Edge.Width * 0.5 + Edge.Sidewalk, Free * 0.5), Length);
					TArray<FVector> FromNode = Edge.Points;
					if (!Link.bLeaves)
					{
						Algo::Reverse(FromNode);
					}
					const FVector2D Toward = FVector2D(PointAlong(FromNode, Aim)) - Input.Center;
					if (Toward.IsNearlyZero())
					{
						continue;
					}
					bAimed |= FMath::Abs(Aimed - Aim) > 1.0;
					Input.Legs[Leg].Direction = Toward.GetSafeNormal();
					bToAsk[Node] = true;
					Aimed = Aim;
				}
			}
			if (!bAimed)
			{
				break;
			}
			Ask();
		}

		// Whether a node is where a road only passes something that is not a street -- a wall's face at its gate, a shore: two
		// roads meet there and nothing else does but what is not a road.
		const auto PassesThrough = [&Network](const int32 Node)
		{
			int32 Roads = 0;
			int32 Others = 0;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				++(IsRoad(Network, Link.SubEdge) ? Roads : Others);
			}
			return Roads == 2 && Others > 0;
		};

		// A junction's road to such a node, shorter than the junction asks of it -- a riverside street's crossing a hand's
		// breadth from where the road crossing it goes onto its bridge -- carries on past the node along the road on beyond: the
		// junction takes what it asks of the two, as far as the far end of the road on beyond leaves it -- what the junction
		// there asks, or, where a junction at its far side carries on onto it too, its share of it -- and is shaped whole. The
		// node is no end of anything the streets are: nothing is there to merge, move or turn. Keyed by the road, twice over
		// and one more where the node is its end.
		struct FOnward
		{
			int32 Through = INDEX_NONE;
			int32 Beyond = INDEX_NONE;
			bool bBeyondLeaves = true;
			double Over = 0;
			double Room = 0;
		};
		TMap<int32, FOnward> Onward;
		for (int32 SubEdge = 0; SubEdge < NumEdges; ++SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			if (!IsRoad(Network, SubEdge) || Edge.StartNode == Edge.EndNode)
			{
				continue;
			}
			for (const bool bAtEnd : { true, false })
			{
				const int32 Through = bAtEnd ? Edge.EndNode : Edge.StartNode;
				const int32 From = bAtEnd ? Edge.StartNode : Edge.EndNode;
				const double Asked = bAtEnd ? AskStart[SubEdge] : AskEnd[SubEdge];
				if (!PassesThrough(Through) || PassesThrough(From) || Asked <= Lengths[SubEdge])
				{
					continue;
				}
				for (const FDreamCityNodeLink& Link : Network.Nodes[Through].Links)
				{
					if (Link.SubEdge != SubEdge && IsRoad(Network, Link.SubEdge) && Network.SubEdges[Link.SubEdge].StartNode != Network.SubEdges[Link.SubEdge].EndNode)
					{
						FOnward& Each = Onward.Add(SubEdge * 2 + (bAtEnd ? 1 : 0));
						Each.Through = Through;
						Each.Beyond = Link.SubEdge;
						Each.bBeyondLeaves = Link.bLeaves;
						Each.Over = Asked - Lengths[SubEdge];
						break;
					}
				}
			}
		}
		for (TPair<int32, FOnward>& Each : Onward)
		{
			const FOnward& Here = Each.Value;
			const FDreamCitySubEdge& Beyond = Network.SubEdges[Here.Beyond];
			const int32 Far = Here.bBeyondLeaves ? Beyond.EndNode : Beyond.StartNode;
			double There = Here.bBeyondLeaves ? AskEnd[Here.Beyond] : AskStart[Here.Beyond];
			for (const TPair<int32, FOnward>& Other : Onward)
			{
				if (Other.Key != Each.Key && Other.Value.Beyond == Here.Beyond && Other.Value.Through == Far)
				{
					There = Other.Value.Over;
				}
			}
			const double Length = Lengths[Here.Beyond];
			Each.Value.Room = Here.Over + There <= Length ? Length - There : (Here.Over + There > 0 ? Length * Here.Over / (Here.Over + There) : 0.0);
		}

		// Share each road between its ends.
		TArray<double> RoomStart;
		TArray<double> RoomEnd;
		RoomStart.Init(0.0, NumEdges);
		RoomEnd.Init(0.0, NumEdges);
		for (int32 SubEdge = 0; SubEdge < NumEdges; ++SubEdge)
		{
			if (!IsRoad(Network, SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const double Length = Length2D(Edge.Points);
			const double A = AskStart[SubEdge];
			const double B = AskEnd[SubEdge];
			Out.Spare[SubEdge] = Length - A - B;
			// A freeway between two merges, cut at neither: the lanes the ramps at each end speed up or slow down in run along
			// it from both ends, and each has half of it, so they never lie over one another.
			if (Settings.ClassOf(Edge.Class).bControlled && bMergeAt[Edge.StartNode] && bMergeAt[Edge.EndNode] && Edge.StartNode != Edge.EndNode && A + B <= Length)
			{
				RoomStart[SubEdge] = FMath::Max(Length * 0.5, A);
				RoomEnd[SubEdge] = FMath::Max(Length * 0.5, B);
				continue;
			}
			if (A + B <= Length)
			{
				RoomStart[SubEdge] = Length - B;
				RoomEnd[SubEdge] = Length - A;
				continue;
			}
			const double Share = A + B > 0 ? Length / (A + B) : 0.0;
			RoomStart[SubEdge] = A * Share;
			RoomEnd[SubEdge] = B * Share;
			// A junction that reaches a node where its road only passes through a wall's gate or over a shore -- two roads there
			// and nothing else of the streets -- is cut short against it: there is nothing there to merge it with or move it from.
			if (PassesThrough(Edge.StartNode) || PassesThrough(Edge.EndNode))
			{
				continue;
			}
			Out.Overlaps[SubEdge] = A + B - Length;
			Out.Diagnostics.Add(Diagnostic(TEXT("DCT5201"), EDreamCityDiagnosticSeverity::Warning,
				FString::Printf(TEXT("The junctions at the ends of road %s need %.0f cm of its %.0f cm: they overlap, and belong merged or moved apart."),
					*Edge.Id.ToString(), A + B, Length),
				{ Edge.Id, Network.Nodes[Edge.StartNode].Id, Network.Nodes[Edge.EndNode].Id }));
		}
		for (const TPair<int32, FOnward>& Each : Onward)
		{
			const int32 SubEdge = Each.Key / 2;
			const bool bAtEnd = Each.Key % 2 == 1;
			(bAtEnd ? RoomStart : RoomEnd)[SubEdge] = Lengths[SubEdge] + Each.Value.Room;
			(bAtEnd ? RoomEnd : RoomStart)[SubEdge] = 0.0;
		}

		// The junctions, each road cut no further than its share.
		for (int32 Node = 0; Node < NumNodes; ++Node)
		{
			FDreamCityJunctionInput& Input = Inputs[Node];
			for (int32 Leg = 0; Leg < Input.Legs.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Out.LegLinks[Node][Leg]];
				Input.Legs[Leg].Available = (Link.bLeaves ? RoomStart : RoomEnd)[Link.SubEdge];
			}
			FDreamCityJunction& Junction = Out.Junctions[Node];
			Junction = ShapeJunction(Input);
			Out.NodeCenters.Add(Input.Center);
			// Paved in colour where a road coming into it says so: a face of three roads or more, where traffic meets.
			Junction.bPaved = !Junction.bMerge && Input.Legs.Num() >= 3 && Network.Nodes[Node].Links.ContainsByPredicate([&](const FDreamCityNodeLink& Link)
			{
				return IsRoad(Network, Link.SubEdge) && Settings.ClassOf(Network.SubEdges[Link.SubEdge].Class).bJunctionPaving;
			});
			// A box nobody stops in, where a road coming into it says so: the most paint any asks for.
			if (!Junction.bMerge && Input.Legs.Num() >= 3)
			{
				for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
				{
					const FDreamCityStreetClass& Class = Settings.ClassOf(Network.SubEdges[Link.SubEdge].Class);
					if (IsRoad(Network, Link.SubEdge) && !Class.bFoot && Class.KeepClear > Junction.KeepClear)
					{
						Junction.KeepClear = Class.KeepClear;
					}
				}
			}
			for (const FDreamCityJunctionIssue& Issue : Junction.Issues)
			{
				switch (Issue.Kind)
				{
				case EDreamCityJunctionIssue::SelfIntersecting:
					// Overlapping junctions cut short are the usual cause, and their road says so too.
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5202"), EDreamCityDiagnosticSeverity::Warning, Issue.Message, { Input.Node }));
					break;
				case EDreamCityJunctionIssue::AcuteApproach:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5203"), EDreamCityDiagnosticSeverity::Info, Issue.Message, { Input.Node }));
					break;
				case EDreamCityJunctionIssue::DegenerateLeg:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5204"), EDreamCityDiagnosticSeverity::Error, Issue.Message, { Input.Node }));
					break;
				case EDreamCityJunctionIssue::Clamped:
					break; // the road's overlap says it
				}
			}
		}

		// Where a junction carried on past such a node, its road hands over to the road on beyond after the junction's cut and
		// crossing -- a metre past its cut at the least, so it keeps its lanes -- measured from the junction: the road's surface
		// runs on that far along the road on beyond, and the road on beyond's starts there, across both alike.
		constexpr double LeastCarried = 100.0;
		TMap<int32, double> Carried;
		for (const TPair<int32, FOnward>& Each : Onward)
		{
			const int32 SubEdge = Each.Key / 2;
			const bool bAtEnd = Each.Key % 2 == 1;
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const int32 Junction = bAtEnd ? Edge.StartNode : Edge.EndNode;
			const TArray<int32>& Legs = Out.LegLinks[Junction];
			for (int32 Leg = 0; Leg < Legs.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Junction].Links[Legs[Leg]];
				if (Link.SubEdge != SubEdge || Link.bLeaves != bAtEnd)
				{
					continue;
				}
				const double Cut = Out.Junctions[Junction].Cuts[Leg].Setback;
				const double Crossing = Inputs[Junction].Legs[Leg].CrossingDepth;
				if (Cut + Crossing > Lengths[SubEdge] - LeastCarried)
				{
					Carried.Add(Each.Key, FMath::Max(Lengths[SubEdge], FMath::Min(Cut + FMath::Max(Crossing, LeastCarried), Lengths[SubEdge] + Each.Value.Room)));
				}
			}
		}
		// A cut square across a road at a point, Ahead the way its leg leaves the node it is a cut of.
		const auto CutAcross = [](const FVector& At, const FVector2D& Ahead, const double Half, const double Walk, const double Setback)
		{
			FDreamCityJunctionCut Cut;
			const FVector2D N(-Ahead.Y, Ahead.X);
			const FVector2D Here(At);
			Cut.Setback = Setback;
			Cut.Needed = Setback;
			Cut.Left = Here - N * Half;
			Cut.Right = Here + N * Half;
			Cut.StreetLeft = Here - N * (Half + Walk);
			Cut.StreetRight = Here + N * (Half + Walk);
			return Cut;
		};
		// The way a polyline runs at a distance along it.
		const auto WayAt = [](const TArray<FVector>& Points, const double Distance)
		{
			const FVector2D Way = FVector2D(PointAlong(Points, Distance + 50.0) - PointAlong(Points, FMath::Max(Distance - 50.0, 0.0)));
			return Way.GetSafeNormal();
		};

		// Each road between its junctions' cuts.
		const auto CutOf = [&Network, &Out, &Inputs](const int32 Node, const int32 SubEdge, const bool bLeaves, double& OutCrossing, FVector2D& OutDirection) -> const FDreamCityJunctionCut*
		{
			const TArray<int32>& Legs = Out.LegLinks[Node];
			for (int32 Leg = 0; Leg < Legs.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[Legs[Leg]];
				if (Link.SubEdge == SubEdge && Link.bLeaves == bLeaves)
				{
					OutCrossing = Inputs[Node].Legs[Leg].CrossingDepth;
					OutDirection = Inputs[Node].Legs[Leg].Direction;
					return &Out.Junctions[Node].Cuts[Leg];
				}
			}
			return nullptr;
		};
		for (int32 SubEdge = 0; SubEdge < NumEdges; ++SubEdge)
		{
			if (!IsRoad(Network, SubEdge))
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			const FDreamCityStreetClass& Class = Settings.ClassOf(Edge.Class);
			FDreamCityRoadSurfaceInput Input;
			Input.SubEdge = Edge.Id;
			Input.Centerline = AimStart[SubEdge] > 0 || AimEnd[SubEdge] > 0 ? AimedCentreline(Edge.Points, AimStart[SubEdge], AimEnd[SubEdge]) : Edge.Points;
			Input.Profile.LeftHalfWidth = Edge.Width * 0.5;
			Input.Profile.RightHalfWidth = Edge.Width * 0.5;
			// A roundabout's ring: no sidewalk on its island's side, and no crossing over it between its junctions.
			Input.Profile.LeftSidewalk = Edge.bRoundabout && Settings.bKeepRight ? 0.0 : Edge.Sidewalk;
			Input.Profile.RightSidewalk = Edge.bRoundabout && !Settings.bKeepRight ? 0.0 : Edge.Sidewalk;
			// A road's own lanes and median, given by hand, over its class's.
			Input.Profile.ForwardLanes = Edge.ForwardLanes >= 0 ? Edge.ForwardLanes : Class.ForwardLanes;
			Input.Profile.BackwardLanes = Edge.BackwardLanes >= 0 ? Edge.BackwardLanes : Class.BackwardLanes;
			Input.Profile.Median = Edge.Median >= 0 ? Edge.Median : Class.Median;
			Input.Profile.LeftParking = Class.Parking;
			Input.Profile.RightParking = Class.Parking;
			Input.Profile.bKeepRight = Settings.bKeepRight;
			Input.Profile.bBusLanes = Class.bBusLane;
			Input.Profile.CentreLine = Class.CentreLine;
			Input.Profile.LaneLine = Class.LaneLine;
			Input.Profile.Shoulder = Class.bFoot ? 0.0 : Class.Shoulder;
			Input.Profile.BikeLane = Class.bFoot ? 0.0 : Class.BikeLane;
			Input.Profile.bDiamonds = Class.bDiamonds && !Class.bFoot;
			Input.Profile.Tactile = Class.bFoot ? 0.0 : Class.Tactile;
			Input.Profile.bHumps = Class.bHumps && !Class.bFoot;
			Input.Profile.NoParking = Class.bFoot ? EDreamCityNoParking::None : Class.NoParking;
			if (!Class.bFoot && !Edge.bRoundabout && Edge.Layer == 0 && Edge.Sidewalk > 0.0)
			{
				Input.Profile.Midblock = Class.Midblock;
				Input.Profile.MidblockDepth = Class.CrossingDepth;
			}
			double StartCrossing = 0;
			double EndCrossing = 0;
			FVector2D StartDirection = FVector2D::ZeroVector;
			FVector2D EndDirection = FVector2D::ZeroVector;
			const FDreamCityJunctionCut* JunctionStart = CutOf(Edge.StartNode, SubEdge, true, StartCrossing, StartDirection);
			const FDreamCityJunctionCut* JunctionEnd = CutOf(Edge.EndNode, SubEdge, false, EndCrossing, EndDirection);
			if (!JunctionStart || !JunctionEnd)
			{
				continue;
			}
			FDreamCityJunctionCut StartCut = *JunctionStart;
			FDreamCityJunctionCut EndCut = *JunctionEnd;
			const FDreamCityJunctionCut* Start = &StartCut;
			const FDreamCityJunctionCut* End = &EndCut;
			// A road a junction carried on past the node it passes over a shore at: on along the road on beyond to where it
			// hands over, its own end there.
			for (const bool bAtEnd : { true, false })
			{
				const double* Over = Carried.Find(SubEdge * 2 + (bAtEnd ? 1 : 0));
				if (!Over)
				{
					continue;
				}
				const FOnward& Each = Onward[SubEdge * 2 + (bAtEnd ? 1 : 0)];
				TArray<FVector> Beyond = Network.SubEdges[Each.Beyond].Points;
				if (!Each.bBeyondLeaves)
				{
					Algo::Reverse(Beyond);
				}
				TArray<FVector> Whole;
				if (bAtEnd)
				{
					Whole = Input.Centerline;
					Whole.Append(Beyond.GetData() + 1, Beyond.Num() - 1);
				}
				else
				{
					Algo::Reverse(Beyond);
					Whole = Beyond;
					Whole.Pop();
					Whole.Append(Input.Centerline);
				}
				const double Total = Length2D(Whole);
				const double At = bAtEnd ? *Over : Total - *Over;
				const FVector2D Way = WayAt(Whole, At);
				Input.Centerline = Whole;
				if (bAtEnd)
				{
					EndCut = CutAcross(PointAlong(Whole, At), -Way, Edge.Width * 0.5, Edge.Sidewalk, Total - At);
					EndCrossing = 0;
				}
				else
				{
					StartCut = CutAcross(PointAlong(Whole, At), Way, Edge.Width * 0.5, Edge.Sidewalk, At);
					StartCrossing = 0;
				}
			}
			// The road on beyond such a road: from where that hands over to it.
			for (const TPair<int32, double>& Over : Carried)
			{
				const FOnward& Each = Onward[Over.Key];
				if (Each.Beyond != SubEdge)
				{
					continue;
				}
				const double Past = Over.Value - Lengths[Over.Key / 2];
				if (Each.bBeyondLeaves)
				{
					StartCut = CutAcross(PointAlong(Input.Centerline, Past), WayAt(Input.Centerline, Past), Edge.Width * 0.5, Edge.Sidewalk, Past);
					StartCrossing = 0;
				}
				else
				{
					const double Length = Length2D(Input.Centerline);
					EndCut = CutAcross(PointAlong(Input.Centerline, Length - Past), -WayAt(Input.Centerline, Length - Past), Edge.Width * 0.5, Edge.Sidewalk, Past);
					EndCrossing = 0;
				}
			}
			Input.Start = { *Start, StartCrossing, StartCrossing > 0 };
			Input.End = { *End, EndCrossing, EndCrossing > 0 };
			if ((Out.Junctions[Edge.StartNode].bMerge && Start->Setback > 0) || (Out.Junctions[Edge.EndNode].bMerge && End->Setback > 0))
			{
				Input.Centerline = Densified(Input.Centerline, MergeRowStep);
			}
			FDreamCityRoadSurface& Road = Out.Roads[SubEdge];
			Road = BuildRoadSurface(Input);
			// An end its junction cut off its centreline -- its cut and crossing reaching past where the road runs straight from
			// the node, aimed at a run-out past a cut that grew as its junction was shaped again, a chord short of the bend it
			// was aimed along -- runs straight on that far the way its junction was shaped for, and a run-out past, as wide as
			// its side where it has the room: it meets the junction where the junction cut it.
			const FDreamCityRoadStrip& Drawn = Road.Carriageway;
			const bool bStartOff = !Drawn.IsEmpty() && (!FVector2D(Drawn.Left[0]).Equals(Start->Left, 0.5) || !FVector2D(Drawn.Right[0]).Equals(Start->Right, 0.5));
			const bool bEndOff = !Drawn.IsEmpty() && (!FVector2D(Drawn.Left.Last()).Equals(End->Right, 0.5) || !FVector2D(Drawn.Right.Last()).Equals(End->Left, 0.5));
			if (bStartOff || bEndOff)
			{
				const double StartReach = Start->Setback + StartCrossing;
				const double EndReach = End->Setback + EndCrossing;
				const double RunOut = FMath::Clamp((Length2D(Input.Centerline) - StartReach - EndReach) * 0.5, 0.0, Edge.Width * 0.5 + Edge.Sidewalk);
				const TArray<FVector> Was = Input.Centerline;
				if (bStartOff)
				{
					Input.Centerline = StraightFrom(Input.Centerline, StartDirection, StartReach, RunOut);
				}
				if (bEndOff)
				{
					Algo::Reverse(Input.Centerline);
					Input.Centerline = StraightFrom(Input.Centerline, EndDirection, EndReach, RunOut);
					Algo::Reverse(Input.Centerline);
				}
				if (Input.Centerline != Was)
				{
					Road = BuildRoadSurface(Input);
				}
			}
			Road.PierSpacing = Edge.Layer > 0 ? FMath::Max(Class.PierSpacing, 0.0) : 0.0;
			Road.bGuides = Class.bGuides && !Class.bFoot;
			Road.bChannelize = Class.bChannelize && !Class.bFoot;
			if (Class.bFoot)
			{
				// No traffic and no paint on a way for people on foot.
				Road.bFoot = true;
				Road.Moving = FMath::Max(Class.Moving, 0.0);
				Road.Lanes.Reset();
				Road.Markings.Reset();
			}
			for (const FDreamCityRoadIssue& Issue : Road.Issues)
			{
				switch (Issue.Kind)
				{
				case EDreamCityRoadIssue::Degenerate:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5205"), EDreamCityDiagnosticSeverity::Error, Issue.Message, { Edge.Id }));
					break;
				case EDreamCityRoadIssue::NoRoom:
					break; // the road's overlap says it
				case EDreamCityRoadIssue::CutOffCentreline:
					Out.Diagnostics.Add(Diagnostic(TEXT("DCT5206"), EDreamCityDiagnosticSeverity::Warning, Issue.Message, { Edge.Id }));
					break;
				}
			}
		}
		FitMerges(Network, Out);
		FitLandings(Network, Out);
		return Out;
	}
}

namespace DreamCityStreetsPrivate
{
	/** A network's junctions as the merge planner takes them. */
	struct FNearJunctions
	{
		TArray<FDreamCityJunctionSite> Sites;
		TArray<FDreamCityJunctionLink> Links;

		/** The sub-edge each link is. */
		TArray<int32> SubEdgeOfLink;

		/** The nodes that are no site's to merge: a road meets the edge of the land there, or ends there. */
		TArray<bool> bFixed;
	};

	FNearJunctions GatherNearJunctions(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings)
	{
		FNearJunctions Near;
		TArray<FDreamCityJunctionSite>& Sites = Near.Sites;
		TArray<FDreamCityJunctionLink>& Links = Near.Links;
		// Every node is a site; every road between two different nodes is a link between them -- except at a node
		// on the city boundary, where a road meets the edge of the land and is merged with nothing, at a road's
		// loose end, which asks nothing of the road: a junction near it is simply cut there, and where a road of
		// another level joins the ground, which is left where the join is made.
		TArray<bool>& bFixed = Near.bFixed;
		TArray<int32> Degree;
		bFixed.Init(false, Network.Nodes.Num());
		Degree.Init(0, Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				const bool bRoad = IsRoad(Network, Link.SubEdge);
				bFixed[Node] |= !bRoad || Network.SubEdges[Link.SubEdge].Layer != Network.Nodes[Node].Layer;
				Degree[Node] += bRoad ? 1 : 0;
			}
			bFixed[Node] |= Degree[Node] <= 1;
		}
		TArray<int32> LinkOf;
		LinkOf.Init(INDEX_NONE, Network.SubEdges.Num());
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			if (IsRoad(Network, SubEdge) && Edge.StartNode != Edge.EndNode && !bFixed[Edge.StartNode] && !bFixed[Edge.EndNode])
			{
				LinkOf[SubEdge] = Links.Num();
				Near.SubEdgeOfLink.Add(SubEdge);
				Links.Add({ Edge.StartNode, Edge.EndNode, Length2D(Edge.Points) });
			}
		}
		for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
		{
			FDreamCityJunctionSite& Site = Sites.AddDefaulted_GetRef();
			Site.Node = Network.Nodes[Node].Id;
			Site.Center = FVector2D(Network.Nodes[Node].Position);
			TArray<int32> LegLinks;
			LegsOf(Network, Settings, Node, Site.Legs, LegLinks);
			// A road a hand bent, or whose junction a hand moved (FDreamCityParentEdge::bHeld), leaves the junction toward its next,
			// as it runs for its block: the way the first stretch the hand gave it leaves would change what the roads round it ask
			// of each other, and part junctions that met as one before the hand, or merge ones that stood apart.
			for (int32 Leg = 0; Leg < Site.Legs.Num() && Leg < LegLinks.Num(); ++Leg)
			{
				const FDreamCityNodeLink& Link = Network.Nodes[Node].Links[LegLinks[Leg]];
				const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
				if (Network.ParentEdges.IsValidIndex(Edge.ParentIndex) && Network.ParentEdges[Edge.ParentIndex].bHeld && !Edge.bRoundabout && Edge.StartNode != Edge.EndNode
					&& Edge.Points.Num() >= 2)
				{
					const FVector2D Chord = Link.bLeaves ? FVector2D(Edge.Points.Last() - Edge.Points[0]) : FVector2D(Edge.Points[0] - Edge.Points.Last());
					if (!Chord.IsNearlyZero())
					{
						Site.Legs[Leg].Direction = Chord.GetSafeNormal();
					}
				}
			}
			int32 Rank = 0;
			for (const int32 LinkIndex : LegLinks)
			{
				const int32 SubEdge = Network.Nodes[Node].Links[LinkIndex].SubEdge;
				Site.LegLinks.Add(LinkOf[SubEdge]);
				Site.LegStraight.Add(LinkOf[SubEdge] != INDEX_NONE && Network.SubEdges[SubEdge].Points.Num() == 2);
				Rank = FMath::Max(Rank, Settings.ClassOf(Network.SubEdges[SubEdge].Class).Rank);
			}
			// Its roads' class first, then how many meet there: a merged junction stands where the most important
			// roads crossed, never dragged towards a bend in one of them.
			Site.ClassRank = Rank * 8 + FMath::Min(Degree[Node], 7);
		}

		return Near;
	}
}

namespace DreamCityStreetsPrivate
{
	/** Two junctions that ask more of the road between them than it has: the road, and the nodes that stand at each end of it. */
	struct FPair
	{
		TArray<int32> Members;

		/** For each member, the end of the road between them that its junction stands at. */
		TMap<int32, int32> EndOf;
		int32 Between = INDEX_NONE;
	};

	/**
	 * The roads a fill laid to leave out to part these junctions: of each pair the road between them if a fill laid it, else
	 * the road a fill laid at either end that asks most of it -- the lowest class, the one that meets the road between them at
	 * the sharpest angle, the shorter, the larger identity. Where one road serves a pair, the pairs that share a node with it
	 * are left to the next round. Ascending.
	 */
	TArray<int32> VictimsOf(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const TArray<FPair>& Pairs)
	{
		struct FCandidate
		{
			int32 SubEdge = INDEX_NONE;
			int32 Rank = 0;
			double Angle = 0;
			double Length = 0;
		};
		TSet<int32> Served;
		TArray<int32> Victims;
		for (const FPair& Pair : Pairs)
		{
			if (Pair.Members.ContainsByPredicate([&Served](const int32 Node) { return Served.Contains(Node); }))
			{
				continue;
			}

			// The road between the two junctions, if a fill laid it; else the road a fill laid at either end that asks most of it.
			int32 Victim = INDEX_NONE;
			if (IsLaid(Network, Pair.Between))
			{
				Victim = Pair.Between;
			}
			else
			{
				const FDreamCitySubEdge& Road = Network.SubEdges[Pair.Between];
				TOptional<FCandidate> Best;
				for (const int32 Node : Pair.Members)
				{
					// The way the road between them leaves the end that Node belongs to.
					const FVector2D Along = LeavingDirection(Road, Pair.EndOf[Node] == Road.StartNode);
					for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
					{
						const FDreamCitySubEdge& Edge = Network.SubEdges[Link.SubEdge];
						if (Link.SubEdge == Pair.Between || !IsLaid(Network, Link.SubEdge) || (Pair.Members.Contains(Edge.StartNode) && Pair.Members.Contains(Edge.EndNode)))
						{
							continue;
						}
						FCandidate Candidate;
						Candidate.SubEdge = Link.SubEdge;
						Candidate.Rank = Settings.ClassOf(Edge.Class).Rank;
						Candidate.Angle = FMath::Acos(FMath::Clamp(FVector2D::DotProduct(LeavingDirection(Edge, Link.bLeaves), Along), -1.0, 1.0));
						Candidate.Length = Length2D(Edge.Points);
						const bool bBetter = !Best.IsSet() || (Candidate.Rank != Best->Rank ? Candidate.Rank < Best->Rank
							: Candidate.Angle != Best->Angle ? Candidate.Angle < Best->Angle
							: Candidate.Length != Best->Length ? Candidate.Length < Best->Length
							: Best->SubEdge != Link.SubEdge && Network.SubEdges[Best->SubEdge].Id < Edge.Id);
						if (bBetter)
						{
							Best = Candidate;
						}
					}
				}
				if (Best.IsSet())
				{
					Victim = Best->SubEdge;
				}
			}
			if (Victim != INDEX_NONE)
			{
				Victims.AddUnique(Victim);
				Served.Append(Pair.Members);
			}
		}
		Victims.Sort();
		return Victims;
	}
}

namespace DreamCity
{
	int32 MergeNearJunctions(FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const bool bRecordRecipes,
		TArray<FDreamCityDiagnostic>& OutDiagnostics, TArray<FDreamCityIdentityRecord>& OutIdentities)
	{
		using namespace DreamCityStreetsPrivate;

		const FNearJunctions Near = GatherNearJunctions(Network, Settings);
		const TArray<FDreamCityJunctionSite>& Sites = Near.Sites;
		const TArray<FDreamCityJunctionLink>& Links = Near.Links;
		const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());
		static const TCHAR* Reasons[] = { TEXT("it would make a junction of too many roads"), TEXT("two of its roads would leave almost together"), TEXT("they are too far apart") };
		for (const FDreamCityJunctionConflict& Conflict : Plan.Conflicts)
		{
			const FDreamCityId A = Sites[Plan.Groups[Conflict.GroupA][0]].Node;
			const FDreamCityId B = Sites[Plan.Groups[Conflict.GroupB][0]].Node;
			FDreamCityDiagnostic& Diagnostic = OutDiagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = TEXT("DCT5207");
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
			Diagnostic.Message = FString::Printf(TEXT("Junctions %s and %s overlap but are not merged: %s. Move them apart or re-route a road."),
				*A.ToString(), *B.ToString(), Reasons[static_cast<int32>(Conflict.Refusal)]);
			Diagnostic.Ids = { A, B };
		}
		int32 Merged = 0;
		for (const TArray<int32>& Group : Plan.Groups)
		{
			Merged += Group.Num() > 1 ? 1 : 0;
		}
		if (Merged == 0)
		{
			return 0;
		}

		// One node per group: a single node as it was, a merged one at the group's centre, named by every parent
		// edge that meets there.
		TArray<int32> NewIndexOf;
		NewIndexOf.Init(INDEX_NONE, Network.Nodes.Num());
		TArray<bool> bMoved;
		TArray<FDreamCityNode> Nodes;
		// Each merged node, and the smallest identity of the nodes it was merged from.
		TArray<TPair<int32, FDreamCityId>> MergedNodes;
		for (int32 GroupIndex = 0; GroupIndex < Plan.Groups.Num(); ++GroupIndex)
		{
			const TArray<int32>& Group = Plan.Groups[GroupIndex];
			for (const int32 Member : Group)
			{
				NewIndexOf[Member] = Nodes.Num();
			}
			if (Group.Num() == 1)
			{
				Nodes.Add(Network.Nodes[Group[0]]);
				bMoved.Add(false);
				continue;
			}
			FDreamCityNode& Node = Nodes.AddDefaulted_GetRef();
			bMoved.Add(true);
			const FDreamCityNode& First = Network.Nodes[Group[0]];
			Node.Layer = First.Layer;
			Node.Kind = EDreamCityNodeKind::Junction;
			Node.Position = FVector(Plan.Centers[GroupIndex], First.Position.Z);
			for (const int32 Member : Group)
			{
				for (const FDreamCityId& Parent : Network.Nodes[Member].Parents)
				{
					Node.Parents.AddUnique(Parent);
				}
			}
			Node.Parents.Sort();
			FDreamCityId Smallest = First.Id;
			for (const int32 Member : Group)
			{
				Smallest = Network.Nodes[Member].Id < Smallest ? Network.Nodes[Member].Id : Smallest;
			}
			MergedNodes.Emplace(Nodes.Num() - 1, Smallest);
		}

		// Two merged where the same roads meet -- a road that crosses another twice, each crossing merged with a node beside
		// it -- are told apart by an ordinal, in the order of the smallest node each was merged from.
		TMap<FDreamCityId, TArray<int32>> SameRoads;
		for (int32 Index = 0; Index < MergedNodes.Num(); ++Index)
		{
			SameRoads.FindOrAdd(DreamCityIds::JunctionNode(Nodes[MergedNodes[Index].Key].Parents, INDEX_NONE, false).Id).Add(Index);
		}
		TArray<int32> Ordinals;
		Ordinals.Init(INDEX_NONE, MergedNodes.Num());
		for (TPair<FDreamCityId, TArray<int32>>& Set : SameRoads)
		{
			if (Set.Value.Num() < 2)
			{
				continue;
			}
			Set.Value.Sort([&MergedNodes](const int32 A, const int32 B) { return MergedNodes[A].Value < MergedNodes[B].Value; });
			for (int32 Ordinal = 0; Ordinal < Set.Value.Num(); ++Ordinal)
			{
				Ordinals[Set.Value[Ordinal]] = Ordinal;
			}
		}
		for (int32 Index = 0; Index < MergedNodes.Num(); ++Index)
		{
			FDreamCityNode& Node = Nodes[MergedNodes[Index].Key];
			const DreamCityIds::FMade Made = DreamCityIds::JunctionNode(Node.Parents, Ordinals[Index], bRecordRecipes);
			Node.Id = Made.Id;
			OutIdentities.Add(DreamCityIds::Record(Made));
		}

		// The roads between merged nodes go; the others are re-ended on the merged nodes and renamed by their new ends.
		TArray<FDreamCitySubEdge> SubEdges;
		for (const FDreamCitySubEdge& Old : Network.SubEdges)
		{
			const int32 Start = NewIndexOf[Old.StartNode];
			const int32 End = NewIndexOf[Old.EndNode];
			if (Start == End && Old.StartNode != Old.EndNode)
			{
				continue;
			}
			FDreamCitySubEdge& Edge = SubEdges.Add_GetRef(Old);
			Edge.StartNode = Start;
			Edge.EndNode = End;
			if (bMoved[Start])
			{
				Edge.Points[0] = FVector(FVector2D(Nodes[Start].Position), Edge.Points[0].Z);
			}
			if (bMoved[End])
			{
				Edge.Points.Last() = FVector(FVector2D(Nodes[End].Position), Edge.Points.Last().Z);
			}
		}
		// Names, with an ordinal only where one parent edge now runs twice between the same two nodes.
		TMap<TTuple<FDreamCityId, FDreamCityId, FDreamCityId>, TArray<int32>> Keys;
		for (int32 Index = 0; Index < SubEdges.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = SubEdges[Index];
			const FDreamCityId& A = Nodes[Edge.StartNode].Id;
			const FDreamCityId& B = Nodes[Edge.EndNode].Id;
			Keys.FindOrAdd(MakeTuple(Edge.Parent, A < B ? A : B, A < B ? B : A)).Add(Index);
		}
		for (TPair<TTuple<FDreamCityId, FDreamCityId, FDreamCityId>, TArray<int32>>& Key : Keys)
		{
			const bool bTouched = Key.Value.ContainsByPredicate([&](const int32 Index) { return bMoved[SubEdges[Index].StartNode] || bMoved[SubEdges[Index].EndNode]; });
			if (!bTouched)
			{
				continue;
			}
			Key.Value.Sort([&SubEdges](const int32 A, const int32 B) { return SubEdges[A].StartParam < SubEdges[B].StartParam; });
			for (int32 Ordinal = 0; Ordinal < Key.Value.Num(); ++Ordinal)
			{
				FDreamCitySubEdge& Edge = SubEdges[Key.Value[Ordinal]];
				const DreamCityIds::FMade Made = DreamCityIds::SubEdge(Edge.Parent, Key.Key.Get<1>(), Key.Key.Get<2>(), Key.Value.Num() > 1 ? Ordinal : INDEX_NONE, bRecordRecipes);
				Edge.Id = Made.Id;
				OutIdentities.Add(DreamCityIds::Record(Made, Edge.Parent));
			}
		}

		// In identity order again, and linked again.
		TArray<int32> Order;
		for (int32 Index = 0; Index < Nodes.Num(); ++Index)
		{
			Order.Add(Index);
		}
		Order.Sort([&Nodes](const int32 A, const int32 B) { return Nodes[A].Id != Nodes[B].Id ? Nodes[A].Id < Nodes[B].Id : Nodes[A].Position.X < Nodes[B].Position.X; });
		TArray<int32> Rank;
		Rank.SetNum(Order.Num());
		Network.Nodes.Reset();
		for (int32 Position = 0; Position < Order.Num(); ++Position)
		{
			Rank[Order[Position]] = Position;
			Network.Nodes.Add(MoveTemp(Nodes[Order[Position]]));
		}
		for (FDreamCitySubEdge& Edge : SubEdges)
		{
			Edge.StartNode = Rank[Edge.StartNode];
			Edge.EndNode = Rank[Edge.EndNode];
		}
		SubEdges.Sort([](const FDreamCitySubEdge& A, const FDreamCitySubEdge& B)
		{
			return A.Id != B.Id ? A.Id < B.Id : A.StartParam < B.StartParam;
		});
		Network.SubEdges = MoveTemp(SubEdges);
		LinkNodes(Network);
		return Merged;
	}
	TMap<int32, double> JunctionAsks(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const int32 Node)
	{
		using namespace DreamCityStreetsPrivate;

		FDreamCityJunctionInput Input;
		Input.Center = FVector2D(Network.Nodes[Node].Position);
		TArray<int32> LegLinks;
		LegsOf(Network, Settings, Node, Input.Legs, LegLinks);
		for (FDreamCityJunctionLeg& Leg : Input.Legs)
		{
			Leg.Available = TNumericLimits<double>::Max();
		}
		const FDreamCityJunction Free = ShapeJunction(Input);
		TMap<int32, double> Out;
		for (int32 Leg = 0; Leg < Input.Legs.Num(); ++Leg)
		{
			Out.Add(Network.Nodes[Node].Links[LegLinks[Leg]].SubEdge, Free.Cuts[Leg].Needed + Input.Legs[Leg].CrossingDepth);
		}
		return Out;
	}

	double JunctionNeed(const FDreamCityStreetSettings& Settings, const FDreamCityJunctionRoad& Through, const FVector2D& Along, const FDreamCityJunctionRoad& Joining,
		const FVector2D& Way)
	{
		// The legs a T of the three would have, as LegsOf takes them from a network: Through both ways, Joining one.
		const FDreamCityStreetClass& ThroughClass = Settings.ClassOf(Through.Class);
		const FDreamCityStreetClass& JoiningClass = Settings.ClassOf(Joining.Class);
		const bool bControlled = ThroughClass.bControlled || JoiningClass.bControlled;
		FDreamCityJunctionInput Input;
		const auto Leg = [&Input, bControlled](const uint64 Id, const FDreamCityJunctionRoad& Road, const FDreamCityStreetClass& Class, const FVector2D& Direction)
		{
			FDreamCityJunctionLeg& Out = Input.Legs.AddDefaulted_GetRef();
			Out.SubEdge = FDreamCityId(EDreamCityIdKind::Edge, Id);
			Out.Direction = Direction.GetSafeNormal();
			Out.LeftHalfWidth = Out.RightHalfWidth = Road.Width * 0.5;
			Out.LeftSidewalk = Out.RightSidewalk = Road.Sidewalk;
			Out.CornerRadius = Class.CornerRadius;
			Out.bControlled = Class.bControlled;
			Out.CrossingDepth = !bControlled && !Class.bFoot ? Class.CrossingDepth : 0.0;
		};
		Leg(1, Through, ThroughClass, Along);
		Leg(2, Through, ThroughClass, -Along);
		Leg(3, Joining, JoiningClass, Way);
		const FDreamCityJunction Shaped = ShapeJunction(Input);
		double Need = 0;
		for (const FDreamCityJunctionCut& Cut : Shaped.Cuts)
		{
			if (Cut.SubEdge.Value == 1 || Cut.SubEdge.Value == 2)
			{
				Need = FMath::Max(Need, Cut.Needed + Input.Legs[Cut.SubEdge.Value - 1].CrossingDepth);
			}
		}
		return Need;
	}

	TArray<int32> JunctionsToPart(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const double Slack)
	{
		using namespace DreamCityStreetsPrivate;

		const FNearJunctions Near = GatherNearJunctions(Network, Settings);
		const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Near.Sites, Near.Links, FDreamCityJunctionMergeSettings());

		// What the junction at a node asks of each of its roads, with the crossing: as ShapeStreets asks, before any road is aimed.
		TMap<int32, TMap<int32, double>> Asks;
		const auto AskOf = [&Network, &Settings, &Asks](const int32 Node, const int32 SubEdge)
		{
			if (!Asks.Contains(Node))
			{
				Asks.Add(Node, JunctionAsks(Network, Settings, Node));
			}
			return Asks[Node].FindRef(SubEdge);
		};

		// The pairs of junctions to part: those the merge planner refuses, and the roads between a node nothing merges at and another
		// that need more of them than they have.
		TArray<FPair> Pairs;
		for (const FDreamCityJunctionConflict& Conflict : Plan.Conflicts)
		{
			if (Conflict.Needed - Conflict.Length > Slack)
			{
				FPair& Pair = Pairs.AddDefaulted_GetRef();
				Pair.Between = Near.SubEdgeOfLink[Conflict.Link];
				const FDreamCitySubEdge& Road = Network.SubEdges[Pair.Between];
				const bool bStartInA = Plan.Groups[Conflict.GroupA].Contains(Road.StartNode);
				for (const int32 Node : Plan.Groups[Conflict.GroupA])
				{
					Pair.Members.Add(Node);
					Pair.EndOf.Add(Node, bStartInA ? Road.StartNode : Road.EndNode);
				}
				for (const int32 Node : Plan.Groups[Conflict.GroupB])
				{
					Pair.Members.Add(Node);
					Pair.EndOf.Add(Node, bStartInA ? Road.EndNode : Road.StartNode);
				}
			}
		}
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			if (!IsRoad(Network, SubEdge) || Edge.StartNode == Edge.EndNode || (!Near.bFixed[Edge.StartNode] && !Near.bFixed[Edge.EndNode]))
			{
				continue;
			}
			if (AskOf(Edge.StartNode, SubEdge) + AskOf(Edge.EndNode, SubEdge) - Length2D(Edge.Points) > Slack)
			{
				FPair& Pair = Pairs.AddDefaulted_GetRef();
				Pair.Members = { Edge.StartNode, Edge.EndNode };
				Pair.EndOf.Add(Edge.StartNode, Edge.StartNode);
				Pair.EndOf.Add(Edge.EndNode, Edge.EndNode);
				Pair.Between = SubEdge;
			}
		}
		// And two roads ending on the town's edge -- no road, where no junction is shaped nor merged -- nearer than they take of
		// it: each as much of it as its half width and sidewalk over the sine of the angle it meets it at, where it leans toward
		// the other, else as its half width and sidewalk.
		constexpr double LeastSine = 0.05;
		const auto TakesOfEdge = [&Network](const int32 Node, const FVector2D& Along)
		{
			double Most = -1.0;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (!IsRoad(Network, Link.SubEdge))
				{
					continue;
				}
				const FDreamCitySubEdge& Road = Network.SubEdges[Link.SubEdge];
				const double Reach = Road.Width * 0.5 + FMath::Max(Road.Sidewalk, 0.0);
				const double Cos = FVector2D::DotProduct(LeavingDirection(Road, Link.bLeaves), Along);
				const double Sin = FMath::Sqrt(FMath::Max(1.0 - Cos * Cos, 0.0));
				Most = FMath::Max(Most, Cos > 0 ? Reach / FMath::Max(Sin, LeastSine) : Reach);
			}
			return Most;
		};
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			if (!Network.ParentEdges.IsValidIndex(Edge.ParentIndex) || Network.ParentEdges[Edge.ParentIndex].Kind != EDreamCityRoadKind::Boundary
				|| Edge.StartNode == Edge.EndNode || Edge.Points.Num() < 2)
			{
				continue;
			}
			const double AtStart = TakesOfEdge(Edge.StartNode, LeavingDirection(Edge, true));
			const double AtEnd = TakesOfEdge(Edge.EndNode, LeavingDirection(Edge, false));
			if (AtStart >= 0 && AtEnd >= 0 && AtStart + AtEnd - Length2D(Edge.Points) > Slack)
			{
				FPair& Pair = Pairs.AddDefaulted_GetRef();
				Pair.Members = { Edge.StartNode, Edge.EndNode };
				Pair.EndOf.Add(Edge.StartNode, Edge.StartNode);
				Pair.EndOf.Add(Edge.EndNode, Edge.EndNode);
				Pair.Between = SubEdge;
			}
		}

		return VictimsOf(Network, Settings, Pairs);
	}

	TArray<int32> OverlapsToPart(const FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const FDreamCityStreets& Streets, const double Slack)
	{
		using namespace DreamCityStreetsPrivate;

		TArray<FPair> Pairs;
		for (int32 SubEdge = 0; SubEdge < Streets.Overlaps.Num() && SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			if (Streets.Overlaps[SubEdge] <= Slack || !IsRoad(Network, SubEdge) || Network.SubEdges[SubEdge].StartNode == Network.SubEdges[SubEdge].EndNode)
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
			FPair& Pair = Pairs.AddDefaulted_GetRef();
			Pair.Members = { Edge.StartNode, Edge.EndNode };
			Pair.EndOf.Add(Edge.StartNode, Edge.StartNode);
			Pair.EndOf.Add(Edge.EndNode, Edge.EndNode);
			Pair.Between = SubEdge;
		}
		return VictimsOf(Network, Settings, Pairs);
	}

	TArray<FDreamCityRoadsOverlap> RoadsLyingOnEachOther(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets)
	{
		using namespace DreamCityStreetsPrivate;
		using DreamCityGeometry::FPolygon;

		// What is driven on -- each road's carriageway, each junction's face -- and what each road takes of the ground: its
		// carriageway and its sidewalks.
		struct FTaken
		{
			TArray<FPolygon> Carriageway;
			TArray<FPolygon> All;
			FBox2D Box = FBox2D(ForceInit);
			int32 Layer = 0;
		};
		TArray<FTaken> Roads;
		Roads.SetNum(Network.SubEdges.Num());
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num() && SubEdge < Streets.Roads.Num(); ++SubEdge)
		{
			if (!IsRoad(Network, SubEdge))
			{
				continue;
			}
			const FDreamCityRoadSurface& Road = Streets.Roads[SubEdge];
			FTaken& Taken = Roads[SubEdge];
			Taken.Layer = Network.SubEdges[SubEdge].Layer;
			for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
			{
				TArray<TArray<FVector2D>> Ring;
				if (!Strip->IsEmpty())
				{
					AddCounterClockwise(Ring, Outline(*Strip));
				}
				for (const TArray<FVector2D>& Each : Ring)
				{
					const FPolygon Polygon = DreamCityGeometry::RingPolygon(Each);
					Taken.All.Add(Polygon);
					if (Strip == &Road.Carriageway)
					{
						Taken.Carriageway.Add(Polygon);
					}
					for (const FVector2D& Point : Each)
					{
						Taken.Box += Point;
					}
				}
			}
		}
		struct FFace
		{
			TArray<FPolygon> Face;
			FBox2D Box = FBox2D(ForceInit);
		};
		TArray<FFace> Faces;
		Faces.SetNum(Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			TArray<TArray<FVector2D>> Pieces;
			if (Junction.bMerge)
			{
				Pieces = Junction.Tapers;
			}
			else if (!Junction.Polygon.IsEmpty())
			{
				// The face as NodeSurface fans it round the node, but its corners' sidewalks.
				const FVector2D Center = Streets.NodeCenters.IsValidIndex(Node) ? Streets.NodeCenters[Node] : FVector2D::ZeroVector;
				for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
				{
					AddCounterClockwise(Pieces, { Center, Cut.Left, Cut.Right });
				}
				for (const TArray<FVector2D>& Line : Junction.Kerbs)
				{
					TArray<FVector2D> Piece = { Center };
					Piece.Append(Line);
					AddCounterClockwise(Pieces, MoveTemp(Piece));
				}
			}
			TArray<FPolygon> Polygons;
			for (const TArray<FVector2D>& Piece : Pieces)
			{
				if (Piece.Num() >= 3)
				{
					Polygons.Add(DreamCityGeometry::RingPolygon(Piece));
					for (const FVector2D& Point : Piece)
					{
						Faces[Node].Box += Point;
					}
				}
			}
			Faces[Node].Face = Polygons.IsEmpty() ? Polygons : DreamCityGeometry::Union(Polygons);
		}

		// Which of them lie near which: by squares of 50 m.
		constexpr double Square = 5000.0;
		TMap<FIntPoint, TArray<int32>> RoadsIn;
		TMap<FIntPoint, TArray<int32>> FacesIn;
		const auto ForSquares = [](const FBox2D& Box, const TFunctionRef<void(const FIntPoint&)> Visit)
		{
			for (int32 X = FMath::FloorToInt32(Box.Min.X / Square); X <= FMath::FloorToInt32(Box.Max.X / Square); ++X)
			{
				for (int32 Y = FMath::FloorToInt32(Box.Min.Y / Square); Y <= FMath::FloorToInt32(Box.Max.Y / Square); ++Y)
				{
					Visit(FIntPoint(X, Y));
				}
			}
		};
		for (int32 Road = 0; Road < Roads.Num(); ++Road)
		{
			if (Roads[Road].Box.bIsValid)
			{
				ForSquares(Roads[Road].Box, [&](const FIntPoint& At) { RoadsIn.FindOrAdd(At).Add(Road); });
			}
		}
		for (int32 Node = 0; Node < Faces.Num(); ++Node)
		{
			if (!Faces[Node].Face.IsEmpty())
			{
				ForSquares(Faces[Node].Box, [&](const FIntPoint& At) { FacesIn.FindOrAdd(At).Add(Node); });
			}
		}

		// How much one lies under the other, and the largest piece of it.
		const auto Under = [](TConstArrayView<FPolygon> A, TConstArrayView<FPolygon> B, double& InOutLargest, FVector2D& InOutAt)
		{
			double Sum = 0.0;
			if (A.IsEmpty() || B.IsEmpty())
			{
				return Sum;
			}
			for (const FPolygon& Piece : DreamCityGeometry::Intersection(A, B))
			{
				const double Area = DreamCityGeometry::PolygonArea(Piece);
				Sum += Area;
				if (Area > InOutLargest)
				{
					InOutLargest = Area;
					InOutAt = DreamCityGeometry::PolygonBounds(Piece).GetCenter();
				}
			}
			return Sum;
		};
		TArray<FDreamCityRoadsOverlap> Out;
		for (int32 Road = 0; Road < Roads.Num(); ++Road)
		{
			const FTaken& Taken = Roads[Road];
			if (!Taken.Box.bIsValid)
			{
				continue;
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[Road];
			TSet<int32> Others;
			TSet<int32> Nodes;
			ForSquares(Taken.Box, [&](const FIntPoint& At)
			{
				if (const TArray<int32>* Near = RoadsIn.Find(At))
				{
					Others.Append(*Near);
				}
				if (const TArray<int32>* Near = FacesIn.Find(At))
				{
					Nodes.Append(*Near);
				}
			});
			TArray<int32> Sorted = Others.Array();
			Sorted.Sort();
			for (const int32 Other : Sorted)
			{
				const FDreamCitySubEdge& OtherEdge = Network.SubEdges[Other];
				// Each pair once; and not two that meet, nor two on different layers, one over the other.
				if (Other <= Road || OtherEdge.Layer != Taken.Layer || !Roads[Other].Box.Intersect(Taken.Box)
					|| OtherEdge.StartNode == Edge.StartNode || OtherEdge.StartNode == Edge.EndNode || OtherEdge.EndNode == Edge.StartNode || OtherEdge.EndNode == Edge.EndNode)
				{
					continue;
				}
				double Largest = 0.0;
				FVector2D At = FVector2D::ZeroVector;
				const double Both = Under(Taken.Carriageway, Roads[Other].Carriageway, Largest, At);
				const double Area = Under(Taken.Carriageway, Roads[Other].All, Largest, At) + Under(Roads[Other].Carriageway, Taken.All, Largest, At) - Both;
				if (Area >= RoadsOverlapLeast)
				{
					Out.Add({ Road, Other, INDEX_NONE, Area, At });
				}
			}
			Sorted = Nodes.Array();
			Sorted.Sort();
			for (const int32 Node : Sorted)
			{
				if (Node == Edge.StartNode || Node == Edge.EndNode || Network.Nodes[Node].Layer != Taken.Layer || !Faces[Node].Box.Intersect(Taken.Box))
				{
					continue;
				}
				double Largest = 0.0;
				FVector2D At = FVector2D::ZeroVector;
				const double Area = Under(Faces[Node].Face, Taken.All, Largest, At);
				if (Area >= RoadsOverlapLeast)
				{
					Out.Add({ Road, INDEX_NONE, Node, Area, At });
				}
			}
		}
		return Out;
	}

	void SayRoadsLyingOnEachOther(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		using namespace DreamCityStreetsPrivate;

		for (const FDreamCityRoadsOverlap& Overlap : RoadsLyingOnEachOther(Network, Streets))
		{
			const FDreamCityId& Road = Network.SubEdges[Overlap.Road].Id;
			if (Overlap.Other != INDEX_NONE)
			{
				const FDreamCityId& Other = Network.SubEdges[Overlap.Other].Id;
				OutDiagnostics.Add(Diagnostic(TEXT("DCT5209"), EDreamCityDiagnosticSeverity::Warning,
					FString::Printf(TEXT("Roads %s and %s do not meet, yet lie on each other: %.1f m2 of a carriageway under the other road, about (%.0f m, %.0f m)."),
						*Road.ToString(), *Other.ToString(), Overlap.Area / 1.0e4, Overlap.At.X / 100.0, Overlap.At.Y / 100.0),
					{ Road, Other }));
			}
			else
			{
				const FDreamCityId& Node = Network.Nodes[Overlap.Node].Id;
				OutDiagnostics.Add(Diagnostic(TEXT("DCT5209"), EDreamCityDiagnosticSeverity::Warning,
					FString::Printf(TEXT("Road %s lies on the face of junction %s, which it does not end at: %.1f m2 of it, about (%.0f m, %.0f m)."),
						*Road.ToString(), *Node.ToString(), Overlap.Area / 1.0e4, Overlap.At.X / 100.0, Overlap.At.Y / 100.0),
					{ Road, Node }));
			}
		}
	}
}
