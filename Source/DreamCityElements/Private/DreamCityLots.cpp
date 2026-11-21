// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLots.h"

#include "Algo/BinarySearch.h"
#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "DreamCityBlocks.h"
#include "DreamCityFootprint.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityLotMesh.h"
#include "DreamCityLotTidy.h"
#include "DreamCityRandom.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
#include "DreamCityViaducts.h"
#include "Hash/xxhash.h"
#include "Serialization/MemoryWriter.h"

namespace DreamCityLotsPrivate
{
	using DreamCityGeometry::FPolygon;

	/** An edge of buildable land runs along a street when both its ends lie the street's surface radius from
	 *  its centreline, within this much... */
	constexpr double LabelSlack = 1.0;

	/** ...plus this share of the radius: round road ends are polygons, and where two of them cross the corner
	 *  lies inside both arcs. */
	constexpr double LabelArcShare = 0.004;

	/** How far inside the frontage the unclaimed stretches are looked for and a lot's own point is put, cm. */
	constexpr double ProbeInset = 50.0;

	/** Cut cells reach this far past the frontage into the street, so clipping them never grazes the edge. */
	constexpr double FrontageOverhang = 100.0;

	/** Unclaimed stretches closer than this are one, and shorter ones are none, cm. */
	constexpr double StretchSlack = 10.0;

	/** Lot corners closer than this are made one corner once the lots are cut, and a lot edge is matched to a street to
	 *  within it, cm. */
	constexpr double MatchTolerance = 1.0;

	/** An edge of a lot runs along open ground when its ends and its middle lie this close to the ring that bounds it, cm. */
	constexpr double OpenSlack = 2.0;

	/** A lot corner this close to the line through its neighbours is no corner, cm. */
	constexpr double StraightDeviation = 0.05;

	/** Land left between lots smaller than this is a hairline of the arithmetic, not a scrap, cm2. */
	constexpr double ScrapMinArea = 2500.0;

	/** A lot takes a scrap only if it stays at least this share of its convex hull. */
	constexpr double ScrapHullShare = 0.85;

	/** A notch a lot taking a hairline may not gain, where the rules name no notch size, cm. */
	constexpr double HairlineNotch = 200.0;

	/** A cut between two lots is turned onto a corner of land claimed before that turns by this much at least, degrees... */
	constexpr double LandingCornerTurn = 5.0;

	/** ...by this much at most, degrees... */
	constexpr double LandingMaxTurn = 15.0;

	/** ...and not where that makes a lot thinner that is less than this wider than MinWidth, cm. */
	constexpr double LandingWidthMargin = 100.0;

	/** Land among lots left open smaller than this is a gap between them, no courtyard (EDreamCityOpenLandWhy::Gap), cm2... */
	constexpr double GapArea = 20.0e4;

	/** ...and so is land narrower than this somewhere, with lots all round it, or along this share of its edges at least, cm. */
	constexpr double GapWidth = 200.0;
	constexpr double GapAlongLots = 0.6;

	/** Land that loses less than this to having its thin arms taken off keeps its outline as it is, cm2. */
	constexpr double ArmMinArea = 10000.0;

	/** Land this near land kept out lies beside it, cm. */
	constexpr double BesideKept = 5.0;

	/** Inner lots are ordered by centroids quantised to this, cm. */
	constexpr double TieQuantum = 100.0;

	/** The ground under a raised road is kept open this far to either side of its deck, cm. */
	constexpr double OverpassMargin = 300.0;

	struct FStreet
	{
		int32 SubEdge = INDEX_NONE;
		int32 Parent = INDEX_NONE;
		FDreamCityId ParentId;
		FDreamCityId SubEdgeId;
		double Radius = 0;
		double Tolerance = 0;

		/** A street a lot can face; the city boundary is not one. */
		bool bFrontage = false;

		/** A face of a town wall: what lies along it is tagged "wall". */
		bool bWall = false;

		/** A shore: what lies along it faces the water and its bank. */
		bool bWater = false;
		TArray<FVector2D> Points;
		FBox2D Bounds = FBox2D(ForceInit);

		/** With shaped streets, the street lines land along this street ends on: its own on both sides, and its
		 *  junctions' corners on either side of it. Land then faces the street where it lies on one of them. */
		TArray<TArray<FVector2D>> Lines;
		FBox2D LineBounds = FBox2D(ForceInit);

		/** Near a dead end in the block, land along the street ends on its corridor instead, Radius out from the
		 *  centreline, until the dead end carves its junction out. */
		bool bCorridor = false;
	};

	/** How far a point is from where land along the street ends. */
	double LineError(const FStreet& Street, const FVector2D& Point)
	{
		if (Street.Lines.IsEmpty())
		{
			return FMath::Abs(DreamCityGeometry::ClosestOnPolyline(Point, Street.Points, false).Distance - Street.Radius);
		}
		double Best = Street.bCorridor ? FMath::Abs(DreamCityGeometry::ClosestOnPolyline(Point, Street.Points, false).Distance - Street.Radius) : TNumericLimits<double>::Max();
		for (const TArray<FVector2D>& Line : Street.Lines)
		{
			Best = FMath::Min(Best, DreamCityGeometry::ClosestOnPolyline(Point, Line, false).Distance);
		}
		return Best;
	}

	FBox2D ReachOf(const FStreet& Street)
	{
		if (Street.Lines.IsEmpty())
		{
			return Street.Bounds.ExpandBy(Street.Radius + Street.Tolerance);
		}
		FBox2D Reach = Street.LineBounds.ExpandBy(Street.Tolerance);
		if (Street.bCorridor)
		{
			Reach += Street.Bounds.ExpandBy(Street.Radius + Street.Tolerance);
		}
		return Reach;
	}

	FStreet MakeStreet(const FDreamCityNetwork& Network, const int32 SubEdgeIndex)
	{
		const FDreamCitySubEdge& SubEdge = Network.SubEdges[SubEdgeIndex];
		const FDreamCityParentEdge& Parent = Network.ParentEdges[SubEdge.ParentIndex];
		FStreet Street;
		Street.SubEdge = SubEdgeIndex;
		Street.Parent = SubEdge.ParentIndex;
		Street.ParentId = SubEdge.Parent;
		Street.SubEdgeId = SubEdge.Id;
		Street.bFrontage = Parent.Kind == EDreamCityRoadKind::Road;
		Street.bWall = Parent.Kind == EDreamCityRoadKind::Wall;
		Street.bWater = Parent.Kind == EDreamCityRoadKind::Water;
		Street.Radius = Street.bFrontage ? SubEdge.Width * 0.5 + SubEdge.Sidewalk : 0.0;
		Street.Tolerance = LabelSlack + Street.Radius * LabelArcShare;
		for (const FVector& Point : SubEdge.Points)
		{
			Street.Points.Emplace(Point.X, Point.Y);
			Street.Bounds += FVector2D(Point.X, Point.Y);
		}
		return Street;
	}

	/** How far past its radius a street within its radius of a block's bounds is still gathered for the block, from the
	 *  block's land itself, cm: its junctions' faces and the sidewalks round their corners reach past its radius, and what
	 *  lies along it is matched within a tolerance. Nothing further off is cut back from or faced: a block cuts the same
	 *  lots without it. */
	constexpr double ReachSlack = 5000.0;

	/** The square of the distance between segments AB and CD in plan: none where they cross. */
	double SegmentsDistSquared(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::Abs(Denominator) > UE_SMALL_NUMBER)
		{
			const double T = FVector2D::CrossProduct(C - A, S) / Denominator;
			const double U = FVector2D::CrossProduct(C - A, R) / Denominator;
			if (T >= 0.0 && T <= 1.0 && U >= 0.0 && U <= 1.0)
			{
				return 0.0;
			}
		}
		const auto ToSegment = [](const FVector2D& P, const FVector2D& X, const FVector2D& Y)
		{
			const FVector2D Along = Y - X;
			const double Length = Along.SizeSquared();
			const double T = Length > UE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(P - X, Along) / Length, 0.0, 1.0) : 0.0;
			return FVector2D::DistSquared(P, X + Along * T);
		};
		return FMath::Min(FMath::Min(ToSegment(A, C, D), ToSegment(B, C, D)), FMath::Min(ToSegment(C, A, B), ToSegment(D, A, B)));
	}

	/** Whether the street MakeStreet makes of a sub-edge lies within its radius of a block's bounds, and within ReachSlack
	 *  past that of the block's land -- the outlines of its areas, holes and all -- found without making it: most of a
	 *  network is far from any one block, and a block shaped as a ring or a long arc holds in its bounds most of the
	 *  streets it is nowhere near, each a street to cut its land back from and a change anywhere to cut it again. */
	bool ReachesLand(const FDreamCityNetwork& Network, const int32 SubEdgeIndex, const FBox2D& BlockBounds, const TConstArrayView<FDreamCityArea> Shape)
	{
		const FDreamCitySubEdge& SubEdge = Network.SubEdges[SubEdgeIndex];
		if (Network.ParentEdges[SubEdge.ParentIndex].Kind != EDreamCityRoadKind::Road || SubEdge.Points.IsEmpty())
		{
			return false;
		}
		const double Reach = SubEdge.Width * 0.5 + SubEdge.Sidewalk;
		const double Radius = Reach + ReachSlack;
		FBox2D Bounds(ForceInit);
		for (const FVector& Point : SubEdge.Points)
		{
			Bounds += FVector2D(Point.X, Point.Y);
		}
		if (!Bounds.ExpandBy(Reach).Intersect(BlockBounds))
		{
			return false;
		}
		// On the land: a point of it inside an area and in none of its holes.
		const FVector2D First(SubEdge.Points[0].X, SubEdge.Points[0].Y);
		for (const FDreamCityArea& Area : Shape)
		{
			if (DreamCityGeometry::PointInRing(First, Area.Outer.Points) && !Area.Holes.ContainsByPredicate([&First](const FDreamCityRing& Hole) { return DreamCityGeometry::PointInRing(First, Hole.Points); }))
			{
				return true;
			}
		}
		// Else within its radius of an outline, or crossing one: no piece of it nearer than that, none reaches the land.
		const double Within = Radius * Radius;
		const auto Near = [&SubEdge, Within](const TArray<FVector2D>& Ring)
		{
			for (int32 Edge = 0; Edge < Ring.Num(); ++Edge)
			{
				const FVector2D& C = Ring[Edge];
				const FVector2D& D = Ring[(Edge + 1) % Ring.Num()];
				for (int32 Index = 0; Index + 1 < SubEdge.Points.Num() || (SubEdge.Points.Num() == 1 && Index == 0); ++Index)
				{
					const FVector2D A(SubEdge.Points[Index].X, SubEdge.Points[Index].Y);
					const FVector2D B = SubEdge.Points.IsValidIndex(Index + 1) ? FVector2D(SubEdge.Points[Index + 1].X, SubEdge.Points[Index + 1].Y) : A;
					if (SegmentsDistSquared(A, B, C, D) <= Within)
					{
						return true;
					}
				}
			}
			return false;
		};
		for (const FDreamCityArea& Area : Shape)
		{
			if (Near(Area.Outer.Points))
			{
				return true;
			}
			for (const FDreamCityRing& Hole : Area.Holes)
			{
				if (Near(Hole.Points))
				{
					return true;
				}
			}
		}
		return false;
	}

	TArray<FPolygon> Surface(const FStreet& Street)
	{
		return DreamCityGeometry::Buffer(Street.Points, /*bClosed=*/false, Street.Radius);
	}

	/** The street an edge of land runs along, or INDEX_NONE. Equally good fits go to the smaller parent edge. */
	int32 StreetAlong(const FVector2D& A, const FVector2D& B, const TConstArrayView<FStreet> Streets)
	{
		int32 Best = INDEX_NONE;
		double BestError = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Streets.Num(); ++Index)
		{
			const FStreet& Street = Streets[Index];
			const FBox2D Reach = ReachOf(Street);
			if (!Reach.IsInside(A) || !Reach.IsInside(B))
			{
				continue;
			}
			const double ErrorA = LineError(Street, A);
			const double ErrorB = LineError(Street, B);
			if (ErrorA > Street.Tolerance || ErrorB > Street.Tolerance)
			{
				continue;
			}
			const double Error = ErrorA + ErrorB;
			bool bBetter = Best == INDEX_NONE || Error < BestError - LabelSlack;
			if (!bBetter && Error <= BestError + LabelSlack)
			{
				const FStreet& Current = Streets[Best];
				bBetter = Street.ParentId != Current.ParentId ? Street.ParentId < Current.ParentId : Street.SubEdgeId < Current.SubEdgeId;
			}
			if (bBetter)
			{
				Best = Index;
				BestError = Error;
			}
		}
		return Best;
	}

	/** A stretch of buildable land's edge along one parent edge, in that edge's direction. */
	struct FRun
	{
		int32 Parent = INDEX_NONE;
		FDreamCityId ParentId;
		TArray<FVector2D> Points;
		TArray<double> Arc;

		/** The land lies to the left, looking along the run. */
		bool bInsideLeft = true;
		double StartParam = 0;

		/** The corner the land makes at the run's first and last point, degrees: 180 where it makes none. */
		double StartCorner = 180.0;
		double EndCorner = 180.0;

		double Length() const
		{
			return Arc.IsEmpty() ? 0.0 : Arc.Last();
		}

		int32 SegmentAt(const double S) const
		{
			for (int32 Segment = 0; Segment + 1 < Points.Num(); ++Segment)
			{
				if (S < Arc[Segment + 1])
				{
					return Segment;
				}
			}
			return Points.Num() - 2;
		}

		FVector2D PointAt(const double S) const
		{
			const int32 Segment = SegmentAt(S);
			const double Span = Arc[Segment + 1] - Arc[Segment];
			const double T = Span > 0 ? FMath::Clamp((S - Arc[Segment]) / Span, 0.0, 1.0) : 0.0;
			return FMath::Lerp(Points[Segment], Points[Segment + 1], T);
		}

		FVector2D Inward(const int32 Segment) const
		{
			const FVector2D Along = (Points[Segment + 1] - Points[Segment]).GetSafeNormal();
			const FVector2D Left(-Along.Y, Along.X);
			return bInsideLeft ? Left : -Left;
		}

		FVector2D InwardAtVertex(const int32 Vertex) const
		{
			const int32 Last = Points.Num() - 2;
			const FVector2D Before = Inward(FMath::Clamp(Vertex - 1, 0, Last));
			const FVector2D After = Inward(FMath::Clamp(Vertex, 0, Last));
			const FVector2D Mean = (Before + After).GetSafeNormal();
			return Mean.IsNearlyZero() ? After : Mean;
		}

		double ArcOf(const FVector2D& Point) const
		{
			const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Points, false);
			return Arc[Hit.Segment] + Hit.T * (Arc[Hit.Segment + 1] - Arc[Hit.Segment]);
		}
	};

	double ParamOnParent(const FDreamCityParentEdge& Parent, const FVector2D& Point)
	{
		return DreamCityGeometry::ClosestOnPolyline(Point, Parent.Points, Parent.bClosed).Param();
	}

	void FinishRun(FRun& Run, const FDreamCityNetwork& Network)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Run.Parent];
		const double Period = Parent.bClosed ? Parent.Points.Num() : 0.0;
		double Sum = 0;
		double Previous = ParamOnParent(Parent, Run.Points[0]);
		for (int32 Index = 1; Index < Run.Points.Num(); ++Index)
		{
			const double Current = ParamOnParent(Parent, Run.Points[Index]);
			double Delta = Current - Previous;
			if (Period > 0)
			{
				Delta = FMath::Fmod(Delta + Period * 1.5, Period) - Period * 0.5;
			}
			Sum += Delta;
			Previous = Current;
		}
		if (Sum < 0)
		{
			Algo::Reverse(Run.Points);
			Run.bInsideLeft = false;
			Swap(Run.StartCorner, Run.EndCorner);
		}
	}

	/** The corner land makes at B, between A before it and C after it, degrees: under 180 where it juts out. */
	double CornerOfLand(const FVector2D& A, const FVector2D& B, const FVector2D& C, const bool bInsideLeft)
	{
		const FVector2D In = (B - A).GetSafeNormal();
		const FVector2D Out = (C - B).GetSafeNormal();
		const double Turn = FMath::RadiansToDegrees(FMath::Atan2(FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
		return bInsideLeft ? 180.0 - Turn : 180.0 + Turn;
	}

	void MeasureRun(FRun& Run, const FDreamCityNetwork& Network)
	{
		Run.StartParam = ParamOnParent(Network.ParentEdges[Run.Parent], Run.Points[0]);
		Run.Arc.SetNum(Run.Points.Num());
		Run.Arc[0] = 0;
		for (int32 Index = 1; Index < Run.Points.Num(); ++Index)
		{
			Run.Arc[Index] = Run.Arc[Index - 1] + FVector2D::Distance(Run.Points[Index - 1], Run.Points[Index]);
		}
	}

	/** A run turning more sharply than this is cut there: each side of a corner is walked on its own, as two
	 *  streets meeting at a corner are, though the ordinals still count along the one parent edge. */
	constexpr double SharpTurnDegrees = 40.0;

	void AddRun(FRun&& Run, const FDreamCityNetwork& Network, TArray<FRun>& OutRuns)
	{
		FinishRun(Run, Network);
		const double SharpCos = FMath::Cos(FMath::DegreesToRadians(SharpTurnDegrees));
		int32 PieceStart = 0;
		for (int32 Vertex = 1; Vertex < Run.Points.Num(); ++Vertex)
		{
			bool bCut = Vertex == Run.Points.Num() - 1;
			if (!bCut)
			{
				const FVector2D In = (Run.Points[Vertex] - Run.Points[Vertex - 1]).GetSafeNormal();
				const FVector2D Out = (Run.Points[Vertex + 1] - Run.Points[Vertex]).GetSafeNormal();
				bCut = FVector2D::DotProduct(In, Out) < SharpCos;
			}
			if (!bCut)
			{
				continue;
			}
			FRun& Piece = OutRuns.AddDefaulted_GetRef();
			Piece.Parent = Run.Parent;
			Piece.ParentId = Run.ParentId;
			Piece.bInsideLeft = Run.bInsideLeft;
			Piece.StartCorner = PieceStart == 0 ? Run.StartCorner
				: CornerOfLand(Run.Points[PieceStart - 1], Run.Points[PieceStart], Run.Points[PieceStart + 1], Run.bInsideLeft);
			Piece.EndCorner = Vertex == Run.Points.Num() - 1 ? Run.EndCorner
				: CornerOfLand(Run.Points[Vertex - 1], Run.Points[Vertex], Run.Points[Vertex + 1], Run.bInsideLeft);
			for (int32 Index = PieceStart; Index <= Vertex; ++Index)
			{
				Piece.Points.Add(Run.Points[Index]);
			}
			MeasureRun(Piece, Network);
			PieceStart = Vertex;
		}
	}

	/** A ring that runs along one street all the way round, opened into a run that starts and ends across from the
	 *  street's start: where the ring is first crossed by the line through that start square to the street, through the
	 *  middle of the turn a closed street makes there; behind it, along the street, for a street with ends. Not at the
	 *  corner nearest the start: round it a whole arc of the ring's corners lies as near, and which of them came first
	 *  would be whichever a boolean happened to list first. Empty if the line misses the ring. */
	TArray<FVector2D> OpenAtStreetStart(const TArray<FVector2D>& Ring, const FDreamCityParentEdge& Parent)
	{
		const TArray<FVector>& Points = Parent.Points;
		if (Points.Num() < 2 || Ring.Num() < 3)
		{
			return {};
		}
		const FVector2D Start(Points[0]);
		const FVector2D Out = (FVector2D(Points[1]) - Start).GetSafeNormal();
		FVector2D Along = -Out;
		if (Parent.bClosed)
		{
			const FVector2D In = (Start - FVector2D(Points.Last())).GetSafeNormal();
			const FVector2D Turn = In + Out;
			Along = Turn.IsNearlyZero() ? In : FVector2D(-Turn.Y, Turn.X).GetSafeNormal();
		}
		if (Along.IsNearlyZero())
		{
			return {};
		}
		// A crossing this near a corner is that corner, as a fraction of the edge.
		constexpr double AtCorner = 1e-9;
		int32 Edge = INDEX_NONE;
		double Fraction = 0;
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D Side = Ring[(Index + 1) % Ring.Num()] - A;
			const double Denominator = FVector2D::CrossProduct(Along, Side);
			if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			const double Distance = FVector2D::CrossProduct(A - Start, Side) / Denominator;
			const double U = FVector2D::CrossProduct(A - Start, Along) / Denominator;
			if (U < -AtCorner || U > 1.0 + AtCorner || (!Parent.bClosed && Distance < 0))
			{
				continue;
			}
			// Across a closed street the line runs both ways: the ring lies on one side of the street or the other.
			if (FMath::Abs(Distance) < Nearest)
			{
				Nearest = FMath::Abs(Distance);
				Edge = Index;
				Fraction = U;
			}
		}
		if (Edge == INDEX_NONE)
		{
			return {};
		}
		const int32 Count = Ring.Num();
		TArray<FVector2D> Run;
		if (Fraction <= AtCorner || Fraction >= 1.0 - AtCorner)
		{
			const int32 First = Fraction <= AtCorner ? Edge : (Edge + 1) % Count;
			for (int32 Offset = 0; Offset <= Count; ++Offset)
			{
				Run.Add(Ring[(First + Offset) % Count]);
			}
			return Run;
		}
		const FVector2D Opening = FMath::Lerp(Ring[Edge], Ring[(Edge + 1) % Count], Fraction);
		Run.Add(Opening);
		for (int32 Offset = 1; Offset <= Count; ++Offset)
		{
			Run.Add(Ring[(Edge + Offset) % Count]);
		}
		Run.Add(Opening);
		return Run;
	}

	/** The frontage runs of one ring of buildable land (counter-clockwise outer or clockwise hole: the land
	 *  lies to the left of the ring's direction either way). */
	void RunsOfRing(const TArray<FVector2D>& Ring, const TConstArrayView<FStreet> Streets, const FDreamCityNetwork& Network, TArray<FRun>& OutRuns)
	{
		const int32 Count = Ring.Num();
		if (Count < 3)
		{
			return;
		}
		TArray<int32> Owner;
		TArray<double> Corner;
		Owner.SetNum(Count);
		Corner.SetNum(Count);
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Street = StreetAlong(Ring[Index], Ring[(Index + 1) % Count], Streets);
			Owner[Index] = Street != INDEX_NONE && Streets[Street].bFrontage ? Streets[Street].Parent : INDEX_NONE;
			Corner[Index] = CornerOfLand(Ring[(Index + Count - 1) % Count], Ring[Index], Ring[(Index + 1) % Count], /*bInsideLeft=*/true);
		}

		int32 Start = INDEX_NONE;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (Owner[Index] != Owner[(Index + Count - 1) % Count])
			{
				Start = Index;
				break;
			}
		}

		if (Start == INDEX_NONE)
		{
			if (Owner[0] == INDEX_NONE)
			{
				return;
			}
			// One street all the way round: open the ring across from the street's start.
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Owner[0]];
			FRun Run;
			Run.Parent = Owner[0];
			Run.ParentId = Parent.Id;
			Run.Points = OpenAtStreetStart(Ring, Parent);
			if (Run.Points.IsEmpty())
			{
				// The line misses the ring: where it comes closest to the street's start.
				int32 First = 0;
				double FirstParam = TNumericLimits<double>::Max();
				for (int32 Index = 0; Index < Count; ++Index)
				{
					const double Param = ParamOnParent(Parent, Ring[Index]);
					if (Param < FirstParam)
					{
						FirstParam = Param;
						First = Index;
					}
				}
				for (int32 Offset = 0; Offset <= Count; ++Offset)
				{
					Run.Points.Add(Ring[(First + Offset) % Count]);
				}
			}
			AddRun(MoveTemp(Run), Network, OutRuns);
			return;
		}

		for (int32 Offset = 0; Offset < Count;)
		{
			const int32 Index = (Start + Offset) % Count;
			if (Owner[Index] == INDEX_NONE)
			{
				++Offset;
				continue;
			}
			FRun Run;
			Run.Parent = Owner[Index];
			Run.ParentId = Network.ParentEdges[Run.Parent].Id;
			Run.Points.Add(Ring[Index]);
			Run.StartCorner = Corner[Index];
			while (Offset < Count && Owner[(Start + Offset) % Count] == Run.Parent)
			{
				Run.Points.Add(Ring[(Start + Offset + 1) % Count]);
				++Offset;
			}
			Run.EndCorner = Corner[(Start + Offset) % Count];
			AddRun(MoveTemp(Run), Network, OutRuns);
		}
	}

	/** What a lot draws, from a stream of its own seeded by its identity alone: the city seed stays out, so a
	 *  new seed never changes how many lots a street has. */
	struct FLotDraw
	{
		double Width = 0;
		bool bWide = false;
		double Angle = 0;
	};

	FLotDraw DrawLot(const FDreamCityId& Slot, const FDreamCityLotRules& Rules)
	{
		FDreamCityRandom Random(FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(Slot).Text(TEXT("subdivide")).Build().Value);
		FLotDraw Draw;
		// Always all three, in this order, so adding a rule never shifts another's draw.
		const double U = Random.Fraction();
		const double WideRoll = Random.Fraction();
		const double AngleRoll = Random.Fraction();
		Draw.Width = Rules.FrontageMin + (Rules.FrontageMax - Rules.FrontageMin) * FMath::Pow(U, FMath::Max(Rules.FrontageSkew, UE_DOUBLE_SMALL_NUMBER));
		Draw.bWide = WideRoll < Rules.Wide;
		if (Draw.bWide)
		{
			Draw.Width *= Rules.WideFactor;
		}
		Draw.Angle = FMath::DegreesToRadians(Rules.Angle * (2.0 * AngleRoll - 1.0));
		return Draw;
	}

	FVector2D Rotate(const FVector2D& Vector, const double Radians)
	{
		const double Cos = FMath::Cos(Radians);
		const double Sin = FMath::Sin(Radians);
		return FVector2D(Vector.X * Cos - Vector.Y * Sin, Vector.X * Sin + Vector.Y * Cos);
	}

	bool SegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, FVector2D& OutPoint)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		const double T = FVector2D::CrossProduct(C - A, S) / Denominator;
		const double U = FVector2D::CrossProduct(C - A, R) / Denominator;
		if (T < 0 || T > 1 || U < 0 || U > 1)
		{
			return false;
		}
		OutPoint = A + R * T;
		return true;
	}

	/** The land a lot between S0 and S1 along a run may take: bounded by the frontage (pushed out into the street),
	 *  the two cuts, and the depth. */
	FPolygon MakeCell(const FRun& Run, const double S0, const double S1, const double Angle0, const double Angle1, const double Depth)
	{
		const int32 Segment0 = Run.SegmentAt(S0);
		const int32 Segment1 = Run.SegmentAt(S1);
		const FVector2D C0 = Run.PointAt(S0);
		const FVector2D C1 = Run.PointAt(S1);
		const FVector2D N0 = Run.Inward(Segment0);
		const FVector2D N1 = Run.Inward(Segment1);
		const FVector2D F0 = C0 + Rotate(N0, Angle0) * Depth;
		const FVector2D F1 = C1 + Rotate(N1, Angle1) * Depth;

		TArray<FVector2D> Ring;
		Ring.Add(C0 - N0 * FrontageOverhang);
		for (int32 Vertex = Segment0 + 1; Vertex <= Segment1; ++Vertex)
		{
			Ring.Add(Run.Points[Vertex] - Run.InwardAtVertex(Vertex) * FrontageOverhang);
		}
		Ring.Add(C1 - N1 * FrontageOverhang);
		FVector2D Meet;
		if (SegmentsCross(C0, F0, C1, F1, Meet))
		{
			Ring.Add(Meet);
		}
		else
		{
			Ring.Add(F1);
			Ring.Add(F0);
		}
		return DreamCityGeometry::RingPolygon(Ring);
	}

	/** The stretches of a run whose land is still unclaimed, as arc lengths along it. */
	TArray<TPair<double, double>> Unclaimed(const FRun& Run, const TArray<FPolygon>& Available)
	{
		TArray<FVector2D> Line;
		for (int32 Vertex = 0; Vertex < Run.Points.Num(); ++Vertex)
		{
			Line.Add(Run.Points[Vertex] + Run.InwardAtVertex(Vertex) * ProbeInset);
		}
		TArray<TPair<double, double>> Stretches;
		for (const TArray<FVector2D>& Piece : DreamCityGeometry::ClipPolylines({ Line }, Available))
		{
			if (Piece.Num() < 2)
			{
				continue;
			}
			const double A = Run.ArcOf(Piece[0]);
			const double B = Run.ArcOf(Piece.Last());
			Stretches.Emplace(FMath::Min(A, B), FMath::Max(A, B));
		}
		Stretches.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
		TArray<TPair<double, double>> Merged;
		for (const TPair<double, double>& Stretch : Stretches)
		{
			if (!Merged.IsEmpty() && Stretch.Key <= Merged.Last().Value + StretchSlack)
			{
				Merged.Last().Value = FMath::Max(Merged.Last().Value, Stretch.Value);
			}
			else
			{
				Merged.Add(Stretch);
			}
		}
		Merged.RemoveAll([](const TPair<double, double>& Stretch) { return Stretch.Value - Stretch.Key < StretchSlack; });
		return Merged;
	}

	using DreamCityGeometry::WithoutHoles;

	/** Land less its arms narrower than Width -- what a circle that wide rolled about inside it never reaches: each part, holes
	 *  kept as WithoutHoles keeps them. Land that loses less than ArmMinArea so is itself, as it is. */
	TArray<FPolygon> WithoutArms(const FPolygon& Land, const double Width)
	{
		if (Width <= 0.0)
		{
			return { Land };
		}
		const TArray<FPolygon> Opened = DreamCityGeometry::Intersection(
			DreamCityGeometry::Offset(DreamCityGeometry::Offset({ Land }, -Width * 0.5), Width * 0.5), { Land });
		if (DreamCityGeometry::PolygonArea(Land) - DreamCityGeometry::PolygonsArea(Opened) < ArmMinArea)
		{
			return { Land };
		}
		TArray<FPolygon> Parts;
		for (const FPolygon& Each : Opened)
		{
			Parts.Append(WithoutHoles(Each));
		}
		return Parts;
	}

	/** How far a ray goes before it meets the boundary of any of the polygons; Max when it meets none. */
	double RayDistance(const FVector2D& From, const FVector2D& Direction, const TArray<FPolygon>& Polygons)
	{
		double Nearest = TNumericLimits<double>::Max();
		const auto Test = [&](const TArray<FVector2D>& Ring)
		{
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D A = Ring[Index];
				const FVector2D Edge = Ring[(Index + 1) % Ring.Num()] - A;
				const double Denominator = FVector2D::CrossProduct(Direction, Edge);
				if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = FVector2D::CrossProduct(A - From, Edge) / Denominator;
				const double U = FVector2D::CrossProduct(A - From, Direction) / Denominator;
				if (T > MatchTolerance && U >= 0 && U <= 1)
				{
					Nearest = FMath::Min(Nearest, T);
				}
			}
		};
		for (const FPolygon& Polygon : Polygons)
		{
			Test(Polygon.GetOuter().GetVertices());
			for (const UE::Geometry::FPolygon2d& Hole : Polygon.GetHoles())
			{
				Test(Hole.GetVertices());
			}
		}
		return Nearest;
	}

	/** How deep the land is behind a run's frontage at S, square to it: none where it is thinner than ProbeInset. */
	double DepthBehind(const FRun& Run, const double S, const TArray<FPolygon>& Land)
	{
		const FVector2D Inward = Run.Inward(Run.SegmentAt(S));
		const FVector2D From = Run.PointAt(S) + Inward * ProbeInset;
		if (!Land.ContainsByPredicate([&From](const FPolygon& Piece) { return DreamCityGeometry::PointInPolygon(From, Piece); }))
		{
			return 0.0;
		}
		const double Hit = RayDistance(From, Inward, Land);
		return Hit == TNumericLimits<double>::Max() ? Hit : Hit + ProbeInset;
	}

	/** Frontage is looked along for where the land behind it grows thin this far apart, cm... */
	constexpr double ThinStep = 50.0;

	/** ...and where it does, found to within ThinStep halved this many times. */
	constexpr int32 ThinHalvings = 6;

	/**
	 * A stretch of a run drawn in at either end to where the land behind it is MinWidth deep, where it grows thinner on to that
	 * end: a street opposite coming within MinWidth of the frontage, or a tip of the land sharper than MinCorner. A lot run on
	 * there ends in a tail too thin to build on, and its depth, taken in the middle of its frontage, is taken where the street
	 * opposite is near. Within a corner of the land MinCorner or wider the land is thin by the corner alone: the corner lot
	 * takes it. A stretch with no land MinWidth deep behind it anywhere is left as it is. Says which ends it drew in.
	 */
	TPair<double, double> DrawnIn(const FRun& Run, const TPair<double, double>& Stretch, const TArray<FPolygon>& Land, const double MinWidth,
		const double MinCorner, bool& bOutStart, bool& bOutEnd)
	{
		bOutStart = false;
		bOutEnd = false;
		if (MinWidth <= 0.0)
		{
			return Stretch;
		}
		// How far from a run's end its corner keeps the land thinner than MinWidth, where it is a corner and no tip -- and ProbeInset
		// more at any such end: the land is looked at from that far inside the frontage, on the corner's other edge where it is square.
		const auto CornerReach = [MinWidth, MinCorner](const double Corner)
		{
			if (Corner < MinCorner)
			{
				return -1.0;
			}
			return (Corner < 90.0 ? MinWidth / FMath::Tan(FMath::DegreesToRadians(FMath::Max(Corner, 1.0))) : 0.0) + ProbeInset + StretchSlack;
		};
		const double StartReach = CornerReach(Run.StartCorner);
		const double EndReach = CornerReach(Run.EndCorner);
		const auto Deep = [&](const double S)
		{
			return S <= StartReach || S >= Run.Length() - EndReach || DepthBehind(Run, S, Land) >= MinWidth - MatchTolerance;
		};
		// The first deep point from From towards To, found to within ThinStep halved ThinHalvings times; To where there is none.
		const auto FirstDeep = [&](const double From, const double To)
		{
			const double Way = To >= From ? 1.0 : -1.0;
			double Thin = From;
			double At = From;
			while (Way * (To - At) > 0.0)
			{
				At = Way > 0.0 ? FMath::Min(At + ThinStep, To) : FMath::Max(At - ThinStep, To);
				if (Deep(At))
				{
					for (int32 Halving = 0; Halving < ThinHalvings; ++Halving)
					{
						const double Middle = (Thin + At) * 0.5;
						if (Deep(Middle))
						{
							At = Middle;
						}
						else
						{
							Thin = Middle;
						}
					}
					return At;
				}
				Thin = At;
			}
			return To;
		};
		TPair<double, double> Out = Stretch;
		if (!Deep(Out.Key))
		{
			const double First = FirstDeep(Out.Key, Out.Value);
			if (First >= Out.Value && !Deep(Out.Value))
			{
				return Stretch;
			}
			Out.Key = First;
			bOutStart = true;
		}
		if (!Deep(Out.Value))
		{
			Out.Value = FirstDeep(Out.Value, Out.Key);
			bOutEnd = true;
		}
		return Out;
	}

	/**
	 * The angle a cut between two lots leans by, from the frontage at S along a run, turned onto a corner of the land already
	 * claimed, or of the buildable land's edge, within Notch of where it would land on it: two cuts, this and the one that made
	 * that corner, then meet at one point, and leave no short wall between two corners where three lots meet. Only onto a corner
	 * that turns by LandingCornerTurn or more -- a cut ending on a straight back line beside another is no step -- that the
	 * turned cut reaches before anything else of that land, within its depth, by no more than MaxTurn (radians), and where the
	 * corners it makes there either side of it are no sharper than MinCorner, or than the drawn cut's: the nearest such corner,
	 * else the angle as drawn. A cut that reaches its depth on land no one has claimed lands on nothing.
	 *
	 * And a cut that would land sharper than MinCorner -- leaving a tip that tidying cuts off across and leaves open between the
	 * lots -- turns to land at MinCorner, or onto such a corner where the corners it makes there are no sharper than MinCorner,
	 * whichever turns it less, by no more than MaxTurn: else it is left to tidying.
	 */
	double LandOnCorner(const FRun& Run, const double S, const double Angle, const double Depth, const TArray<FPolygon>& Available, const double Notch,
		const double MaxTurn, const double MinCorner)
	{
		const FVector2D From = Run.PointAt(S);
		const FVector2D Normal = Run.Inward(Run.SegmentAt(S));
		const auto Degrees = [](const FVector2D& A, const FVector2D& B)
		{
			return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector2D::DotProduct(A.GetSafeNormal(), B.GetSafeNormal()), -1.0, 1.0)));
		};
		const auto EachRing = [&Available](const auto& Visit)
		{
			for (const FPolygon& Polygon : Available)
			{
				Visit(Polygon.GetOuter().GetVertices());
				for (const UE::Geometry::FPolygon2d& Hole : Polygon.GetHoles())
				{
					Visit(Hole.GetVertices());
				}
			}
		};
		// Where a cut leaning by an angle lands, short of its depth, and how sharp the corners are it makes there -- the lots either
		// side of it -- with the edge it lands on; false where it reaches its depth first.
		const auto LandAt = [&](const double Lean, FVector2D& OutLanding, double& OutSharpest, FVector2D& OutAlong)
		{
			const FVector2D Direction = Rotate(Normal, Lean);
			const double Reach = RayDistance(From + Direction * ProbeInset, Direction, Available) + ProbeInset;
			if (Reach >= Depth - MatchTolerance)
			{
				return false;
			}
			OutLanding = From + Direction * Reach;
			OutSharpest = 90.0;
			EachRing([&](const TArray<FVector2D>& Ring)
			{
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					double T = 0;
					const FVector2D& A = Ring[Index];
					const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
					if (DreamCityGeometry::DistanceToSegment(OutLanding, A, B, T) < MatchTolerance)
					{
						const double Across = Degrees(Direction, B - A);
						if (FMath::Min(Across, 180.0 - Across) < OutSharpest)
						{
							OutSharpest = FMath::Min(Across, 180.0 - Across);
							OutAlong = (B - A).GetSafeNormal();
						}
					}
				}
			});
			return true;
		};
		FVector2D Landing = FVector2D::ZeroVector;
		FVector2D Along = FVector2D::ZeroVector;
		double DrawnSharpest = 90.0;
		if (!LandAt(Angle, Landing, DrawnSharpest, Along))
		{
			return Angle;
		}
		const bool bSharp = MinCorner > 0.0 && DrawnSharpest < MinCorner;
		if (Notch <= 0.0 && !bSharp)
		{
			return Angle;
		}
		// Onto a corner: the nearest; for a sharp landing, the one that turns the cut least and cures it.
		double Best = bSharp ? MaxTurn : Notch;
		double Lean = Angle;
		EachRing([&](const TArray<FVector2D>& Ring)
		{
			const int32 Count = Ring.Num();
			for (int32 Index = 0; Index < Count && Notch > 0.0; ++Index)
			{
				const FVector2D& Corner = Ring[Index];
				const double Distance = FVector2D::Distance(Corner, Landing);
				if (Distance >= Notch)
				{
					continue;
				}
				const FVector2D& Before = Ring[(Index + Count - 1) % Count];
				const FVector2D& After = Ring[(Index + 1) % Count];
				if (Degrees(Corner - Before, After - Corner) < LandingCornerTurn)
				{
					continue;
				}
				const FVector2D Onto = (Corner - From).GetSafeNormal();
				const double Turned = FMath::Atan2(FVector2D::CrossProduct(Normal, Onto), FVector2D::DotProduct(Normal, Onto));
				const double Length = FVector2D::Distance(From, Corner);
				// The corners the turned cut makes there, either side of it, no sharper than MinCorner or than the drawn cut's.
				const double Sharpest = FMath::Min(Degrees(From - Corner, Before - Corner), Degrees(From - Corner, After - Corner));
				const double Measure = bSharp ? FMath::Abs(Turned - Angle) : Distance;
				if (Measure >= Best || FMath::Abs(Turned - Angle) > MaxTurn || Length > Depth + MatchTolerance
					|| Sharpest < (bSharp ? MinCorner : FMath::Min(MinCorner, DrawnSharpest))
					|| RayDistance(From + Onto * ProbeInset, Onto, Available) + ProbeInset < Length - MatchTolerance)
				{
					continue;
				}
				Best = Measure;
				Lean = Turned;
			}
		});
		if (bSharp)
		{
			// Or turned away from the edge it lands on until it meets that at MinCorner, where that turns it less.
			const FVector2D Direction = Rotate(Normal, Angle);
			const FVector2D Nearer = FVector2D::DotProduct(Direction, Along) > 0.0 ? Along : -Along;
			const double Turn = FMath::DegreesToRadians(MinCorner - DrawnSharpest) * (FVector2D::CrossProduct(Nearer, Direction) > 0.0 ? 1.0 : -1.0);
			FVector2D Then = FVector2D::ZeroVector;
			FVector2D ThenAlong = FVector2D::ZeroVector;
			double ThenSharpest = 90.0;
			const bool bLands = LandAt(Angle + Turn, Then, ThenSharpest, ThenAlong);
			if (FMath::Abs(Turn) < (Lean != Angle ? FMath::Abs(Lean - Angle) : MaxTurn + UE_DOUBLE_SMALL_NUMBER) && (!bLands || ThenSharpest >= MinCorner - 0.01))
			{
				Lean = Angle + Turn;
			}
		}
		return Lean;
	}

	int32 PieceHolding(const TArray<FPolygon>& Pieces, const FVector2D& Probe)
	{
		int32 Largest = INDEX_NONE;
		double LargestArea = 0;
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			if (DreamCityGeometry::PointInPolygon(Probe, Pieces[Index]))
			{
				return Index;
			}
			const double Area = DreamCityGeometry::PolygonArea(Pieces[Index]);
			if (Area > LargestArea)
			{
				LargestArea = Area;
				Largest = Index;
			}
		}
		return Largest;
	}

	/** A lot while a block is being cut. */
	struct FWorkLot
	{
		TArray<FVector2D> Ring;
		bool bInner = false;
		/** An inner lot that reaches a street through a pole. */
		bool bFlag = false;
		int32 SlotParent = INDEX_NONE;
		FDreamCityId Id;
		FDreamCityId FrontageEdge;
		int32 FrontageParent = INDEX_NONE;
		int32 Ordinal = 0;
		FVector2D Centroid = FVector2D::ZeroVector;

		/** A piece of a building a way passes through, other than the piece that keeps the lot's identity: the lot it was cut
		 *  from (FDreamCityLot::Building). */
		FDreamCityId Building;

		/** The piece under the way, which stands under it and over it. */
		bool bColumn = false;

		// Per edge of Ring, once the lots are final.
		TArray<int32> NeighborLot;
		TArray<int32> NeighborEdge;
		TArray<int32> Street;

		/** The kind of open public ground an edge with nothing but air across it faces, as its tag; none for the rest. */
		TArray<FName> Open;

		/** Whether a gap between lots is across it (EDreamCityOpenLandWhy::Gap). */
		TArray<bool> Gap;
	};

	FBox2D RingBounds(const TArray<FVector2D>& Ring)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Ring)
		{
			Box += Point;
		}
		return Box;
	}

	/** The convex hull of a ring's points, counter-clockwise (Andrew's monotone chain). */
	TArray<FVector2D> ConvexHull(TArray<FVector2D> Points)
	{
		Points.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		if (Points.Num() < 3)
		{
			return Points;
		}
		const auto Turn = [](const FVector2D& O, const FVector2D& A, const FVector2D& B) { return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X); };
		TArray<FVector2D> Hull;
		for (int32 Pass = 0; Pass < 2; ++Pass)
		{
			const int32 Floor = Hull.Num();
			for (int32 Step = 0; Step < Points.Num(); ++Step)
			{
				const FVector2D& Point = Points[Pass == 0 ? Step : Points.Num() - 1 - Step];
				while (Hull.Num() >= Floor + 2 && Turn(Hull[Hull.Num() - 2], Hull.Last(), Point) <= 0)
				{
					Hull.Pop();
				}
				Hull.Add(Point);
			}
			Hull.Pop();
		}
		return Hull;
	}

	/** A piece's outer ring, counter-clockwise, every corner the booleans made kept but a hair -- out from a corner and back
	 *  less than a centimetre beside itself, along the edge of a street or of the piece beside it, which covers no land -- so
	 *  that pieces cut from one another go on sharing their corners and edges to the last bit. Nothing that moves a corner is
	 *  done to one lot alone: once the lots are cut it is done on the mesh of them all (FDreamCityLotMesh), for whatever lies
	 *  on either side at once. */
	TArray<FVector2D> OuterRing(const FPolygon& Polygon)
	{
		TArray<FVector2D> Ring = Polygon.GetOuter().GetVertices();
		if (DreamCityGeometry::SignedArea(Ring) < 0)
		{
			Algo::Reverse(Ring);
		}
		return DreamCityGeometry::RemoveCracks(Ring, MatchTolerance);
	}

	/** The outline a lot is judged by while the block is cut -- which streets it faces, where along them, which of its edges
	 *  are long enough for a pole: its ring without corners nearer each other than a centimetre or within StraightDeviation of
	 *  the line through their neighbours. Its ring itself keeps every corner (OuterRing): an edge a few millimetres long that a
	 *  boolean leaves or not as a point moves by a hair would otherwise change what a lot faces, and its name. */
	TArray<FVector2D> Outline(const TArray<FVector2D>& Ring)
	{
		TArray<FVector2D> Current = Ring;
		for (int32 Pass = 0; Pass < 16; ++Pass)
		{
			TArray<FVector2D> Next = DreamCityGeometry::RemoveCracks(DreamCityGeometry::SimplifyRing(Current, MatchTolerance, StraightDeviation), MatchTolerance);
			if (Next.Num() == Current.Num())
			{
				return Next;
			}
			Current = MoveTemp(Next);
		}
		return Current;
	}

	/** The largest outer ring of the pieces, or an empty one. */
	TArray<FVector2D> LargestRing(const TArray<FPolygon>& Pieces)
	{
		TArray<FVector2D> Best;
		double BestArea = 0;
		for (const FPolygon& Piece : Pieces)
		{
			for (const FPolygon& Part : WithoutHoles(Piece))
			{
				const double Area = DreamCityGeometry::PolygonArea(Part);
				if (Area > BestArea)
				{
					BestArea = Area;
					Best = OuterRing(Part);
				}
			}
		}
		return Best;
	}

	/**
	 * A ring cut in two across the longer side of its smallest bounding rectangle, through that rectangle's middle:
	 * the larger piece on either side of the cut. False when a side keeps nothing.
	 */
	bool Halve(const TArray<FVector2D>& Ring, TArray<FVector2D>& OutBefore, TArray<FVector2D>& OutAfter)
	{
		const TArray<FVector2D> Hull = ConvexHull(Ring);
		if (Hull.Num() < 3)
		{
			return false;
		}
		// The smallest rectangle has a side along an edge of the hull.
		double BestArea = TNumericLimits<double>::Max();
		FVector2D Long = FVector2D::ZeroVector;
		double LongMin = 0;
		double LongMax = 0;
		for (int32 Edge = 0; Edge < Hull.Num(); ++Edge)
		{
			const FVector2D U = (Hull[(Edge + 1) % Hull.Num()] - Hull[Edge]).GetSafeNormal();
			if (U.IsNearlyZero())
			{
				continue;
			}
			const FVector2D V(-U.Y, U.X);
			FVector2D MinUV(TNumericLimits<double>::Max());
			FVector2D MaxUV(TNumericLimits<double>::Lowest());
			for (const FVector2D& Point : Hull)
			{
				const FVector2D UV(FVector2D::DotProduct(Point, U), FVector2D::DotProduct(Point, V));
				MinUV = FVector2D::Min(MinUV, UV);
				MaxUV = FVector2D::Max(MaxUV, UV);
			}
			const FVector2D Size = MaxUV - MinUV;
			if (Size.X * Size.Y < BestArea - 1.0)
			{
				BestArea = Size.X * Size.Y;
				const bool bAlongU = Size.X >= Size.Y;
				Long = bAlongU ? U : V;
				LongMin = bAlongU ? MinUV.X : MinUV.Y;
				LongMax = bAlongU ? MaxUV.X : MaxUV.Y;
			}
		}
		if (Long.IsNearlyZero())
		{
			return false;
		}

		// The land before the middle and after it: rectangles reaching past the ring.
		const FVector2D Across(-Long.Y, Long.X);
		const FBox2D Bounds = RingBounds(Ring);
		const double Reach = Bounds.GetSize().Size() + 100.0;
		const FVector2D Centre = Long * ((LongMin + LongMax) * 0.5) + Across * FVector2D::DotProduct(Bounds.GetCenter(), Across);
		const FPolygon Lot = DreamCityGeometry::RingPolygon(Ring);
		const auto Side = [&](const double Sign)
		{
			const FVector2D Far = Long * (Sign * Reach);
			TArray<FVector2D> Box = { Centre - Across * Reach, Centre - Across * Reach + Far, Centre + Across * Reach + Far, Centre + Across * Reach };
			if (DreamCityGeometry::SignedArea(Box) < 0)
			{
				Algo::Reverse(Box);
			}
			return LargestRing(DreamCityGeometry::Intersection({ Lot }, { DreamCityGeometry::RingPolygon(Box) }));
		};
		OutBefore = Side(-1.0);
		OutAfter = Side(1.0);
		return OutBefore.Num() >= 3 && OutAfter.Num() >= 3;
	}

	/**
	 * A region of the mesh cut in two from one of its corners along a direction (of length one), to where that first meets the
	 * region's ring again -- a corner made there, on every ring that edge belongs to, or the corner within a centimetre of it:
	 * the new region's index, of no lot. INDEX_NONE where the line leaves the region or a piece is smaller than MinPiece; the
	 * mesh is then left as it is or with a corner more on a straight edge, so it is cut on a copy.
	 */
	int32 CutRegion(FDreamCityLotMesh& Mesh, const int32 Region, const int32 Corner, const FVector2D& Direction, const double MinPiece)
	{
		const TArray<int32> Ring = Mesh.Regions[Region].Ring;
		const FVector2D From = Mesh.Points[Corner];
		double Nearest = TNumericLimits<double>::Max();
		int32 HitFrom = INDEX_NONE;
		int32 HitTo = INDEX_NONE;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const int32 U = Ring[Index];
			const int32 V = Ring[(Index + 1) % Ring.Num()];
			if (U == Corner || V == Corner)
			{
				continue;
			}
			const FVector2D A = Mesh.Points[U];
			const FVector2D Edge = Mesh.Points[V] - A;
			const double Denominator = FVector2D::CrossProduct(Direction, Edge);
			if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			const double T = FVector2D::CrossProduct(A - From, Edge) / Denominator;
			const double S = FVector2D::CrossProduct(A - From, Direction) / Denominator;
			if (T > MatchTolerance && S >= 0.0 && S <= 1.0 && T < Nearest)
			{
				Nearest = T;
				HitFrom = U;
				HitTo = V;
			}
		}
		if (HitFrom == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		const FVector2D Point = From + Direction * Nearest;
		const int32 To = FVector2D::Distance(Point, Mesh.Points[HitFrom]) < MatchTolerance ? HitFrom
			: FVector2D::Distance(Point, Mesh.Points[HitTo]) < MatchTolerance ? HitTo : Mesh.InsertCorner(HitFrom, HitTo, Point);
		const int32 Made = Mesh.Split(Region, Corner, To, INDEX_NONE);
		if (Made == INDEX_NONE || Mesh.AreaOf(Region) < MinPiece || Mesh.AreaOf(Made) < MinPiece)
		{
			return INDEX_NONE;
		}
		return Made;
	}

	/**
	 * What a block's fingerprint reads of each sub-edge and each parent edge of the network, hashed once for all the blocks
	 * of a cut: a street is read by the blocks on either side of it, and every block that reaches a parent edge reads
	 * all of it. A struct as reflection writes it -- every field, whatever is added to it later -- with what indexes the
	 * network's arrays cleared first: those say where, not what.
	 */
	struct FNetworkHashes
	{
		FNetworkHashes() = default;

		explicit FNetworkHashes(const FDreamCityNetwork& Network)
		{
			SubEdges.SetNumUninitialized(Network.SubEdges.Num());
			ParallelFor(Network.SubEdges.Num(), [this, &Network](const int32 Index)
			{
				FDreamCitySubEdge Edge = Network.SubEdges[Index];
				Edge.ParentIndex = INDEX_NONE;
				Edge.StartNode = INDEX_NONE;
				Edge.EndNode = INDEX_NONE;
				SubEdges[Index] = HashOf(FDreamCitySubEdge::StaticStruct(), &Edge);
			});
			Parents.SetNumUninitialized(Network.ParentEdges.Num());
			ParallelFor(Network.ParentEdges.Num(), [this, &Network](const int32 Index)
			{
				FDreamCityParentEdge Parent = Network.ParentEdges[Index];
				Parent.Road = INDEX_NONE;
				Parents[Index] = HashOf(FDreamCityParentEdge::StaticStruct(), &Parent);
			});
		}

		TArray<uint64> SubEdges;
		TArray<uint64> Parents;

	private:
		static uint64 HashOf(UScriptStruct* Type, void* Data)
		{
			TArray<uint8> Bytes;
			FMemoryWriter Writer(Bytes);
			Type->SerializeBin(Writer, Data);
			return FXxHash64::HashBuffer(Bytes.GetData(), Bytes.Num()).Hash;
		}
	};

	/** Cuts one block. */
	class FBlockCutter
	{
	public:
		FBlockCutter(const FDreamCityNetwork& InNetwork, const FDreamCityBlock& InBlock, const FDreamCityLotRules& InRules, const uint64 InSeedRoot, const bool bInRecord,
			const FDreamCityStreets* InStreets)
			: Network(InNetwork)
			, Block(InBlock)
			, Rules(InRules)
			, SeedRoot(InSeedRoot)
			, bRecord(bInRecord)
			, Shaped(InStreets)
		{
		}

		void Cut(FDreamCityLotsResult& Result);

		/** Gathers the streets the block is cut back from; Cut does it first when nothing has. */
		void GatherStreets();

		/** A fingerprint of everything cutting the block reads, once its streets are gathered (FDreamCityLotCache). */
		uint64 Fingerprint(const FNetworkHashes& Hashes) const;

	private:
		/** Whether a point on the buildable land's edge lies along a street (not the boundary, not open ground). */
		bool FacesStreet(const FVector2D& Point) const
		{
			for (const FStreet& Street : Streets)
			{
				if (Street.bFrontage && LineError(Street, Point) <= Street.Tolerance + MatchTolerance)
				{
					return true;
				}
			}
			return false;
		}

		/**
		 * What a street paves and walks on: its shaped surface and its two junctions' when there are shaped streets.
		 * A junction where a dead end in this block meets the street is left to the dead end, which carves it out
		 * once the lots are cut, so the lots along the street are cut as if the dead end were not there; the
		 * street's own corridor, grown from its centreline, stands in for it until then. bAsShaped asks for the shaped
		 * surfaces whatever the dead ends.
		 */
		TArray<FPolygon> SurfaceOf(const FStreet& Street, const bool bAsShaped = false) const
		{
			if (!Shaped || !Shaped->Roads.IsValidIndex(Street.SubEdge))
			{
				return Surface(Street);
			}
			const FDreamCitySubEdge& Edge = Network.SubEdges[Street.SubEdge];
			const bool bSpike = Block.Spikes.Contains(Street.SubEdge);
			TArray<TArray<FVector2D>> Rings = Shaped->RoadSurface(Street.SubEdge);
			bool bCorridor = false;
			for (const int32 Node : { Edge.StartNode, Edge.EndNode })
			{
				if (!bSpike && !bAsShaped && SpikeNodes.Contains(Node))
				{
					bCorridor = true;
				}
				else
				{
					Rings.Append(Shaped->NodeSurface(Node));
				}
			}
			TArray<FPolygon> Polygons = bCorridor ? Surface(Street) : TArray<FPolygon>();
			for (const TArray<FVector2D>& Ring : Rings)
			{
				// A piece of a junction's fan can cross itself where the kerb turns back on the node. Alone it covers both
				// its lobes, but beside another piece its backward lobe winds the other way and cancels what that piece
				// covers: so each piece is made simple first.
				Polygons.Append(DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(Ring) }));
			}
			return Polygons;
		}

		/** Where land along a street ends, from the shaped streets. */
		void AttachLines(FStreet& Street) const
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Street.SubEdge];
			const FDreamCityRoadSurface& Road = Shaped->Roads[Street.SubEdge];
			const auto Add = [&Street](TArray<FVector2D> Line)
			{
				if (Line.Num() >= 2)
				{
					for (const FVector2D& Point : Line)
					{
						Street.LineBounds += Point;
					}
					Street.Lines.Add(MoveTemp(Line));
				}
			};
			const auto Flat = [](const TArray<FVector>& Points)
			{
				TArray<FVector2D> Line;
				for (const FVector& Point : Points)
				{
					Line.Emplace(Point.X, Point.Y);
				}
				return Line;
			};
			Add(Flat(Road.RightSidewalk.IsEmpty() ? Road.Carriageway.Right : Road.RightSidewalk.Right));
			Add(Flat(Road.LeftSidewalk.IsEmpty() ? Road.Carriageway.Left : Road.LeftSidewalk.Left));
			for (const TPair<int32, bool> End : { TPair<int32, bool>(Edge.StartNode, true), TPair<int32, bool>(Edge.EndNode, false) })
			{
				if (!Shaped->Junctions.IsValidIndex(End.Key))
				{
					continue;
				}
				const FDreamCityJunction& Junction = Shaped->Junctions[End.Key];
				const TArray<int32>& Legs = Shaped->LegLinks[End.Key];
				for (int32 Leg = 0; Leg < Legs.Num(); ++Leg)
				{
					const FDreamCityNodeLink& Link = Network.Nodes[End.Key].Links[Legs[Leg]];
					if (Link.SubEdge != Street.SubEdge || Link.bLeaves != End.Value)
					{
						continue;
					}
					// The corners on either side of this road: one starts at its cut, the other ends there. Each road
					// takes its half of a corner, up to the corner point, so land along the other road beyond it is
					// never taken for this one's; a corner cut straight across belongs to both.
					const FDreamCityJunctionCut& Cut = Junction.Cuts[Leg];
					for (const TArray<FVector2D>& Line : Junction.StreetLines)
					{
						if (Line.Num() < 2)
						{
							continue;
						}
						const int32 Middle = Line.Num() / 2;
						if (Line[0] == Cut.StreetRight)
						{
							Add(Line.Num() == 2 ? Line : TArray<FVector2D>(Line.GetData(), Middle + 1));
						}
						if (Line.Last() == Cut.StreetLeft)
						{
							Add(Line.Num() == 2 ? Line : TArray<FVector2D>(Line.GetData() + Middle, Line.Num() - Middle));
						}
					}
				}
			}
			Street.Tolerance = LabelSlack + MatchTolerance;
			Street.bCorridor = !Block.Spikes.Contains(Street.SubEdge) && (SpikeNodes.Contains(Edge.StartNode) || SpikeNodes.Contains(Edge.EndNode));
		}

		/** Whether two lots build the wall between them once, a shared wall: where the district builds its lots against each
		 *  other, and always between the pieces of one building. */
		bool SharesWall(const int32 A, const int32 B) const
		{
			const auto BuildingOf = [](const FWorkLot& Lot) -> const FDreamCityId& { return Lot.Building.IsValid() ? Lot.Building : Lot.Id; };
			return Rules.bPartyWalls || BuildingOf(Lots[A]) == BuildingOf(Lots[B]);
		}

		/** Whether any edge of a ring runs along a street a lot can face. */
		bool FacesFrontage(const TArray<FVector2D>& Lot) const
		{
			const TArray<FVector2D> Ring = Outline(Lot);
			for (int32 Edge = 0; Edge < Ring.Num(); ++Edge)
			{
				const int32 Street = StreetAlong(Ring[Edge], Ring[(Edge + 1) % Ring.Num()], Streets);
				if (Street != INDEX_NONE && Streets[Street].bFrontage)
				{
					return true;
				}
			}
			return false;
		}

		/** The tag of the kind of open public ground an edge runs along, or none: both its ends and its middle lie on the ring of
		 *  ground the block's rules keep clear for the lots round it to face. */
		FName OpenAlong(const FVector2D& A, const FVector2D& B) const
		{
			const FVector2D Middle = (A + B) * 0.5;
			for (const FDreamCityOpenGround& Ground : Rules.OpenGround)
			{
				if (Ground.Ring.Num() < 3)
				{
					continue;
				}
				bool bAlong = true;
				for (const FVector2D& Point : { A, Middle, B })
				{
					bAlong = bAlong && DreamCityGeometry::ClosestOnPolyline(Point, Ground.Ring, /*bClosed=*/true).Distance <= OpenSlack;
				}
				if (bAlong)
				{
					return DreamCity::OpenTag(Ground.Kind);
				}
			}
			return NAME_None;
		}

		/**
		 * The ground under a raised road that reaches into the block: its deck, sidewalks included, grown by its class's
		 * clearance (FDreamCityLotRules::RaisedClearance), OverpassMargin unless it says, on each side, is kept open for its piers. The lots are cut as they would be and the open ground
		 * carved out of them afterwards, as a dead end's surface is, so they keep their identities. A road of a class that
		 * passes through the buildings (FDreamCityLotRules::Through) keeps that ground for the pieces of the buildings it
		 * passes through instead.
		 */
		void GatherOverpass(const FDreamCitySubEdge& SubEdge, const FBox2D& BlockBounds)
		{
			if (SubEdge.Width <= 0 || !Network.ParentEdges.IsValidIndex(SubEdge.ParentIndex) || Network.ParentEdges[SubEdge.ParentIndex].Kind != EDreamCityRoadKind::Road)
			{
				return;
			}
			if (SubEdge.Layer < 0)
			{
				GatherCutting(SubEdge, BlockBounds);
				return;
			}
			const double* Clearance = Rules.RaisedClearance.Find(SubEdge.Class);
			const double Radius = SubEdge.Width * 0.5 + FMath::Max(SubEdge.Sidewalk, 0.0) + (Clearance ? *Clearance : OverpassMargin);
			TArray<FVector2D> Centreline;
			FBox2D Bounds(ForceInit);
			for (const FVector& Point : SubEdge.Points)
			{
				Centreline.Emplace(Point.X, Point.Y);
				Bounds += Centreline.Last();
			}
			if (Bounds.ExpandBy(Radius).Intersect(BlockBounds))
			{
				(Rules.Through.Contains(SubEdge.Class) ? Throughs : Overpasses).Append(DreamCityGeometry::Buffer(Centreline, /*bClosed=*/false, Radius));
			}
		}

		/**
		 * The land a sunken road takes where it is open to the sky: its surface out to the outsides of its walls, and a metre
		 * more, along each stretch less deep than a tunnel's headroom and roof below the ground -- the height of the ground road
		 * nearest it. Where it is deeper it is covered over, and the land above is the block's. Carved out of the lots as an
		 * overpass's ground is.
		 */
		void GatherCutting(const FDreamCitySubEdge& SubEdge, const FBox2D& BlockBounds)
		{
			const double Radius = SubEdge.Width * 0.5 + FMath::Max(SubEdge.Sidewalk, 0.0) + DreamCity::TunnelWall + 100.0;
			FBox2D Bounds(ForceInit);
			for (const FVector& Point : SubEdge.Points)
			{
				Bounds += FVector2D(Point);
			}
			if (!Bounds.ExpandBy(Radius).Intersect(BlockBounds))
			{
				return;
			}
			const auto GroundAt = [this](const FVector2D& Point)
			{
				if (Rules.GroundAt)
				{
					return Rules.GroundAt(Point);
				}
				double Nearest = TNumericLimits<double>::Max();
				double Z = 0.0;
				for (const FDreamCitySubEdge& Edge : Network.SubEdges)
				{
					if (Edge.Layer != 0 || !Network.ParentEdges.IsValidIndex(Edge.ParentIndex) || Network.ParentEdges[Edge.ParentIndex].Kind != EDreamCityRoadKind::Road)
					{
						continue;
					}
					const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Edge.Points, false);
					if (Hit.Distance < Nearest)
					{
						Nearest = Hit.Distance;
						Z = DreamCityGeometry::PointAtParam(Edge.Points, false, Hit.Param()).Z;
					}
				}
				return Z;
			};
			TArray<FVector2D> Run;
			const auto Flush = [this, &Run, Radius]()
			{
				if (Run.Num() >= 2)
				{
					Overpasses.Append(DreamCityGeometry::Buffer(Run, /*bClosed=*/false, Radius));
				}
				Run.Reset();
			};
			// Its line, a point at most SunkenRowStep apart.
			TArray<FVector> Points;
			for (int32 Index = 0; Index < SubEdge.Points.Num(); ++Index)
			{
				if (Index > 0)
				{
					const FVector& From = SubEdge.Points[Index - 1];
					const FVector& To = SubEdge.Points[Index];
					const int32 Steps = FMath::CeilToInt32(FVector2D::Distance(FVector2D(From), FVector2D(To)) / DreamCity::SunkenRowStep);
					for (int32 Step = 1; Step < Steps; ++Step)
					{
						Points.Add(FMath::Lerp(From, To, double(Step) / Steps));
					}
				}
				Points.Add(SubEdge.Points[Index]);
			}
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				const FVector& Point = Points[Index];
				const bool bOpen = GroundAt(FVector2D(Point)) - Point.Z < DreamCity::TunnelHeadroom + DreamCity::TunnelRoof;
				if (bOpen)
				{
					// From where it was covered, out of the mouth.
					if (Run.IsEmpty() && Index > 0)
					{
						Run.Add(FVector2D(Points[Index - 1]));
					}
					Run.Add(FVector2D(Point));
				}
				else if (!Run.IsEmpty())
				{
					Run.Add(FVector2D(Point));
					Flush();
				}
			}
			Flush();
		}

		void CutFrontages(const TArray<FPolygon>& Buildable, TArray<FPolygon>& Available);
		void SplitLarge();
		void AddFlags();
		void AbsorbScraps(const TArray<FPolygon>& Scraps);
		TArray<FPolygon> SpikeSurfaces() const;
		TArray<FPolygon> StreetSurfaces() const;
		void AssignIdentities(FDreamCityLotsResult& Result);
		void Carve();
		void PassThrough(FDreamCityLotsResult& Result);
		void BuildMesh();
		void AbsorbLeftovers();

		/** Whether a lot joined to land beside it (Joined, counter-clockwise) is no worse a shape than it was (Was): as near its
		 *  convex hull as a lot that takes a scrap must be, or as it was; no corner sharper than MinCorner, or than its own
		 *  sharpest; no notch or step it did not have, edge by edge. */
		bool KeepsShape(const TArray<FVector2D>& Joined, const TArray<FVector2D>& Was) const;

		/** Whether a region of the mesh has a lot across all its boundary, to a centimetre. */
		bool AmongLots(const FDreamCityLotMesh& InMesh, int32 Region) const;

		/** Joins a region of no lot to a lot beside it, the one it shares the most boundary with first, however little, whose
		 *  shape is no worse for it (KeepsShape). False where none is. */
		bool JoinBeside(FDreamCityLotMesh& InMesh, int32 Region) const;

		/**
		 * A scrap among lots no lot takes whole, shared among them: each lot round it, the one sharing the most first, takes its own
		 * column of it -- cut off along the two edges of the lot that leave its boundary with the scrap, carried on across it --
		 * where its shape is no worse for it (KeepsShape); a piece left between two lots that meet at a corner of it without a
		 * boundary between them is cut across that corner's bisector and each part given to a lot beside it (JoinBeside). What no
		 * lot takes is one piece of open ground again. Done only where it leaves less open.
		 */
		bool ShareScrap(int32 Region);

		void Tidy();
		void FinishMesh();

		/** Which regions of no lot are gaps between lots (EDreamCityOpenLandWhy::Gap), once the lots are finished: Gaps. */
		void FindGaps();

		void Classify(FDreamCityLotsResult& Result);
		void KeepOpenLand(FDreamCityLotsResult& Result) const;
		void KeepBlockLand(FDreamCityLotsResult& Result) const;

		const FDreamCityNetwork& Network;
		const FDreamCityBlock& Block;
		const FDreamCityLotRules& Rules;
		uint64 SeedRoot = 0;
		bool bRecord = false;
		const FDreamCityStreets* Shaped = nullptr;

		/** Nodes a dead end in this block starts or ends at. */
		TSet<int32> SpikeNodes;
		bool bGathered = false;

		/** Streets the block's land is cut back from: its boundary and every road reaching into it, its own dead
		 *  ends and loose roads aside. */
		TArray<FStreet> Streets;

		/** The block's dead ends and loose roads, carved out of the lots afterwards. */
		TArray<FStreet> Spikes;

		/** The ground under the raised roads that reach into the block, cut to its frame: carved out of the lots afterwards. */
		TArray<FPolygon> Overpasses;

		/** The ground under the raised ways that pass through the buildings of the block, out to their clearance, cut to the
		 *  frame: the lots it lies in are cut into the pieces of their buildings beside it and under it afterwards. */
		TArray<FPolygon> Throughs;

		TArray<FWorkLot> Lots;
		double Depth = 0;

		/** The lots once they are cut, and the block's land among them no lot holds: the region of lot I is owned by I. */
		FDreamCityLotMesh Mesh;

		/** Each lot's region in the mesh, once FinishMesh has read the lots back from it. */
		TArray<int32> LotRegions;

		/** By region of the mesh, whether it is a gap between lots, once FindGaps has found them. */
		TArray<bool> Gaps;

		/** The block and well past it: ground the lots keep clear of that reaches further -- a raised road's, a landmark's -- is
		 *  cut to it, so no boolean of the block carries the rest. */
		FBox2D Frame = FBox2D(ForceInit);

		/** The block's land, and what of it landmarks keep. */
		TArray<FPolygon> Land;
		TArray<FPolygon> KeptOut;
	};

	void FBlockCutter::GatherStreets()
	{
		if (bGathered)
		{
			return;
		}
		bGathered = true;
		FBox2D BlockBounds(ForceInit);
		for (const FDreamCityArea& Area : Block.Shape)
		{
			for (const FVector2D& Point : Area.Outer.Points)
			{
				BlockBounds += Point;
			}
		}
		for (const FDreamCityOverhead& Over : Rules.Overhead)
		{
			TArray<FVector2D> Centreline;
			FBox2D Bounds(ForceInit);
			for (const FVector& Point : Over.Line)
			{
				Centreline.Emplace(Point.X, Point.Y);
				Bounds += Centreline.Last();
			}
			const double Radius = Over.HalfWidth + Over.Margin;
			if (Centreline.Num() >= 2 && Bounds.ExpandBy(Radius).Intersect(BlockBounds))
			{
				(Over.bThrough ? Throughs : Overpasses).Append(DreamCityGeometry::Buffer(Centreline, Over.bClosed, Radius));
			}
		}
		for (int32 SubEdgeIndex = 0; SubEdgeIndex < Network.SubEdges.Num(); ++SubEdgeIndex)
		{
			const FDreamCitySubEdge& SubEdge = Network.SubEdges[SubEdgeIndex];
			if (SubEdge.Layer != 0)
			{
				GatherOverpass(SubEdge, BlockBounds);
				continue;
			}
			const bool bSide = Block.Sides.ContainsByPredicate([SubEdgeIndex](const FDreamCityBlockSide& Side) { return Side.SubEdge == SubEdgeIndex; });
			if (Block.Spikes.Contains(SubEdgeIndex))
			{
				if (!bSide)
				{
					Spikes.Add(MakeStreet(Network, SubEdgeIndex));
				}
				continue;
			}
			if (bSide || ReachesLand(Network, SubEdgeIndex, BlockBounds, Block.Shape))
			{
				Streets.Add(MakeStreet(Network, SubEdgeIndex));
			}
		}
		if (Shaped)
		{
			for (const int32 Spike : Block.Spikes)
			{
				SpikeNodes.Add(Network.SubEdges[Spike].StartNode);
				SpikeNodes.Add(Network.SubEdges[Spike].EndNode);
			}
			for (FStreet& Street : Streets)
			{
				if (Street.bFrontage && Shaped->Roads.IsValidIndex(Street.SubEdge))
				{
					AttachLines(Street);
				}
			}
			for (FStreet& Spike : Spikes)
			{
				if (Spike.bFrontage && Shaped->Roads.IsValidIndex(Spike.SubEdge))
				{
					AttachLines(Spike);
				}
			}
		}
		Depth = Rules.MaxDepth > 0 ? Rules.MaxDepth : BlockBounds.GetSize().Size() + 1.0;
		Frame = BlockBounds.ExpandBy(Depth + 10000.0);
		for (TArray<FPolygon>* Corridors : { &Overpasses, &Throughs })
		{
			if (Corridors->IsEmpty())
			{
				continue;
			}
			// Cut to the block's frame: what lies further off is no business of its lots.
			const FPolygon FrameBox = DreamCityGeometry::RingPolygon({ Frame.Min, FVector2D(Frame.Max.X, Frame.Min.Y), Frame.Max, FVector2D(Frame.Min.X, Frame.Max.Y) });
			TArray<FPolygon> Clipped;
			for (const FPolygon& Corridor : *Corridors)
			{
				Clipped.Append(DreamCityGeometry::Intersection({ Corridor }, { FrameBox }));
			}
			*Corridors = MoveTemp(Clipped);
		}
	}

	void FBlockCutter::CutFrontages(const TArray<FPolygon>& Buildable, TArray<FPolygon>& Available)
	{
		TArray<FRun> Runs;
		for (const FPolygon& Part : Buildable)
		{
			const FDreamCityArea Area = DreamCityGeometry::ToArea(Part);
			RunsOfRing(Area.Outer.Points, Streets, Network, Runs);
			for (const FDreamCityRing& Hole : Area.Holes)
			{
				RunsOfRing(Hole.Points, Streets, Network, Runs);
			}
		}
		// The smaller parent edge claims first, so a corner goes to the street the corner lot is named after.
		Runs.Sort([](const FRun& A, const FRun& B)
		{
			if (A.ParentId != B.ParentId)
			{
				return A.ParentId < B.ParentId;
			}
			return A.StartParam != B.StartParam ? A.StartParam < B.StartParam : A.Length() > B.Length();
		});

		const double ShortestLot = Rules.FrontageMin * 0.5;
		const double Margin = Depth * FMath::Tan(FMath::DegreesToRadians(FMath::Abs(Rules.Angle))) + FrontageOverhang;
		// Each lot's cell along its frontage, for growing it deeper once every frontage has been cut.
		struct FColumn
		{
			int32 Lot = INDEX_NONE;
			const FRun* Run = nullptr;
			double Start = 0;
			double End = 0;
			double AngleStart = 0;
			double AngleEnd = 0;
		};
		TArray<FColumn> Columns;
		// Back to back: where another street lies across a frontage less than two lots deep, and nothing has claimed the land
		// between yet, a lot takes half and leaves the rest to the street opposite. Land already claimed across is taken up to;
		// land backing onto no street is taken whole.
		const auto DepthOf = [&](const FRun& Run, const double S, const double E, const TArray<FPolygon>& Free)
		{
			if (Rules.MaxDepth <= 0)
			{
				return Depth;
			}
			const double Middle = (S + E) * 0.5;
			const FVector2D Inward = Run.Inward(Run.SegmentAt(Middle));
			const FVector2D From = Run.PointAt(Middle) + Inward * ProbeInset;
			const double Hit = RayDistance(From, Inward, Buildable);
			const double Across = Hit + ProbeInset;
			const double Open = RayDistance(From, Inward, Free) + ProbeInset;
			return Open >= Across - MatchTolerance && Across < 2.0 * Rules.MaxDepth && FacesStreet(From + Inward * Hit) ? Across * 0.5 : Depth;
		};
		// What of the land still free a lot's cell would take, as the lot keeps it: false where that is less than a lot may be.
		const auto Take = [&](const FRun& Run, const FPolygon& Cell, const double S, const double E, const TArray<FPolygon>& Free, FPolygon& OutPart)
		{
			const FVector2D Inside = Run.PointAt((S + E) * 0.5) + Run.Inward(Run.SegmentAt((S + E) * 0.5)) * ProbeInset;
			const TArray<FPolygon> Pieces = DreamCityGeometry::Intersection({ Cell }, Free);
			const int32 Chosen = PieceHolding(Pieces, Inside);
			if (Chosen == INDEX_NONE)
			{
				return false;
			}
			const TArray<FPolygon> Parts = WithoutHoles(Pieces[Chosen]);
			const int32 Kept = PieceHolding(Parts, Inside);
			if (Kept == INDEX_NONE || DreamCityGeometry::PolygonArea(Parts[Kept]) < Rules.MinArea)
			{
				return false;
			}
			OutPart = Parts[Kept];
			return true;
		};
		int32 CurrentParent = INDEX_NONE;
		int32 Slot = 0;
		for (const FRun& Run : Runs)
		{
			if (Run.Parent != CurrentParent)
			{
				CurrentParent = Run.Parent;
				Slot = 0;
			}
			if (Run.Length() < ShortestLot)
			{
				continue;
			}
			for (const TPair<double, double>& Free : Unclaimed(Run, Available))
			{
				bool bDrawnInStart = false;
				bool bDrawnInEnd = false;
				const TPair<double, double> Stretch = DrawnIn(Run, Free, Buildable, Rules.MinWidth, Rules.MinCorner, bDrawnInStart, bDrawnInEnd);
				if (Stretch.Value - Stretch.Key < ShortestLot)
				{
					continue;
				}
				double S = Stretch.Key;
				bool bFirst = true;
				// The angle the cut before this lot was turned to, where the lot before it was taken.
				TOptional<double> Turned;
				while (S < Stretch.Value - StretchSlack)
				{
					const FDreamCityId SlotId = DreamCityIds::FrontageLot(Block.Id, Run.ParentId, Slot, false).Id;
					const FLotDraw Draw = DrawLot(SlotId, Rules);
					double E = S + Draw.Width;
					const bool bLast = Stretch.Value - E < ShortestLot;
					if (bLast)
					{
						E = Stretch.Value;
					}
					// The cut between two lots leans by the angle the later one drew; the stretch's own ends stand
					// square and reach a little past it, so no sliver is left beside land claimed before -- save an end
					// drawn in where the land grew thin, which stands where it was drawn in.
					const double CellStart = bFirst && !bDrawnInStart ? FMath::Max(0.0, S - Margin) : S;
					const double CellEnd = bLast && !bDrawnInEnd ? FMath::Min(Run.Length(), E + Margin) : E;
					const double AngleStart = bFirst ? 0.0 : Turned.Get(Draw.Angle);
					const double DrawnEnd = bLast ? 0.0 : DrawLot(DreamCityIds::FrontageLot(Block.Id, Run.ParentId, Slot + 1, false).Id, Rules).Angle;
					const double CellDepth = DepthOf(Run, S, E, Available);
					// Where the cut to the next lot would land on land claimed before within Notch of a corner of it, it is
					// turned onto that corner, and the next lot starts along the same line -- where that takes no lot away and
					// makes none, of this lot or the next: lots are counted along their street, so one more or less would
					// name every lot after it otherwise; nor makes either thinner where it is near MinWidth.
					double AngleEnd = DrawnEnd;
					if (!bLast)
					{
						const double Landed = LandOnCorner(Run, E, DrawnEnd, CellDepth, Available, Rules.Notch, FMath::DegreesToRadians(LandingMaxTurn), Rules.MinCorner);
						if (Landed != DrawnEnd)
						{
							// A lot within LandingWidthMargin of MinWidth is made no thinner: what is cut now is carved and tidied yet.
							const auto Thinned = [this](const FPolygon& Was, const FPolygon& Now)
							{
								const double Width = DreamCity::FootprintWidth(OuterRing(Now));
								return Rules.MinWidth > 0.0 && Width < Rules.MinWidth + LandingWidthMargin && Width < DreamCity::FootprintWidth(OuterRing(Was)) - MatchTolerance;
							};
							FPolygon Drawn;
							FPolygon Turning;
							const bool bDrawn = Take(Run, MakeCell(Run, CellStart, CellEnd, AngleStart, DrawnEnd, CellDepth), S, E, Available, Drawn);
							bool bSame = bDrawn && bDrawn == Take(Run, MakeCell(Run, CellStart, CellEnd, AngleStart, Landed, CellDepth), S, E, Available, Turning)
								&& !Thinned(Drawn, Turning);
							if (bSame)
							{
								// The next lot as it would be cut either way, its own far cut as drawn.
								const FLotDraw Next = DrawLot(DreamCityIds::FrontageLot(Block.Id, Run.ParentId, Slot + 1, false).Id, Rules);
								const double NextEnd = Stretch.Value - (E + Next.Width) < ShortestLot ? Stretch.Value : E + Next.Width;
								const bool bNextLast = NextEnd >= Stretch.Value;
								const double NextCellEnd = bNextLast && !bDrawnInEnd ? FMath::Min(Run.Length(), NextEnd + Margin) : NextEnd;
								const double NextAngle = bNextLast ? 0.0 : DrawLot(DreamCityIds::FrontageLot(Block.Id, Run.ParentId, Slot + 2, false).Id, Rules).Angle;
								const TArray<FPolygon> AfterDrawn = DreamCityGeometry::Difference(Available, { Drawn });
								const TArray<FPolygon> AfterTurning = DreamCityGeometry::Difference(Available, { Turning });
								FPolygon NextDrawn;
								FPolygon NextTurning;
								const bool bNextDrawn = Take(Run, MakeCell(Run, E, NextCellEnd, DrawnEnd, NextAngle, DepthOf(Run, E, NextEnd, AfterDrawn)), E, NextEnd, AfterDrawn,
									NextDrawn);
								bSame = bNextDrawn == Take(Run, MakeCell(Run, E, NextCellEnd, Landed, NextAngle, DepthOf(Run, E, NextEnd, AfterTurning)), E, NextEnd,
									AfterTurning, NextTurning) && !(bNextDrawn && Thinned(NextDrawn, NextTurning));
							}
							AngleEnd = bSame ? Landed : DrawnEnd;
						}
					}
					const FPolygon Cell = MakeCell(Run, CellStart, CellEnd, AngleStart, AngleEnd, CellDepth);

					const FVector2D Probe = Run.PointAt((S + E) * 0.5) + Run.Inward(Run.SegmentAt((S + E) * 0.5)) * ProbeInset;
					TArray<FPolygon> Pieces = DreamCityGeometry::Intersection({ Cell }, Available);
					const int32 Chosen = PieceHolding(Pieces, Probe);
					if (Chosen != INDEX_NONE)
					{
						// A lot never keeps a hole; what the cut leaves beside the frontage stays available.
						TArray<FPolygon> Parts = WithoutHoles(Pieces[Chosen]);
						const int32 Kept = PieceHolding(Parts, Probe);
						if (Kept != INDEX_NONE && DreamCityGeometry::PolygonArea(Parts[Kept]) >= Rules.MinArea)
						{
							Columns.Add({ Lots.Num(), &Run, CellStart, CellEnd, AngleStart, AngleEnd });
							FWorkLot& Lot = Lots.AddDefaulted_GetRef();
							Lot.Ring = OuterRing(Parts[Kept]);
							Lot.SlotParent = Run.Parent;
							Available = DreamCityGeometry::Difference(Available, { Parts[Kept] });
							++Slot;
							Turned = AngleEnd;
						}
						else
						{
							Turned.Reset();
						}
					}
					else
					{
						Turned.Reset();
					}
					S = E;
					bFirst = false;
					if (bLast)
					{
						break;
					}
				}
			}
		}

		// Merging inner land: each lot, in the order they were cut, grows along its own cell into what no frontage
		// reached, to the middle of the block where a street lies opposite and to its far side where none does.
		if (Rules.Inner != EDreamCityInnerLand::Merge)
		{
			return;
		}
		for (const FColumn& Column : Columns)
		{
			const FRun& Run = *Column.Run;
			const double Middle = (Column.Start + Column.End) * 0.5;
			const FVector2D Inward = Run.Inward(Run.SegmentAt(Middle));
			const FVector2D From = Run.PointAt(Middle) + Inward * ProbeInset;
			const double Hit = RayDistance(From, Inward, Buildable);
			if (Hit == TNumericLimits<double>::Max())
			{
				continue;
			}
			const double Across = Hit + ProbeInset;
			const double Reach = FacesStreet(From + Inward * Hit) ? Across * 0.5 : Across + FrontageOverhang;
			const FPolygon Cell = MakeCell(Run, Column.Start, Column.End, Column.AngleStart, Column.AngleEnd, Reach);
			FWorkLot& Lot = Lots[Column.Lot];
			for (const FPolygon& Piece : DreamCityGeometry::Intersection({ Cell }, Available))
			{
				for (const FPolygon& Part : WithoutHoles(Piece))
				{
					if (DreamCityGeometry::PolygonArea(Part) < ScrapMinArea)
					{
						continue;
					}
					const TArray<FPolygon> Joined = DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(Lot.Ring), Part });
					if (Joined.Num() == 1 && !Joined[0].HasHoles())
					{
						Lot.Ring = OuterRing(Joined[0]);
						Available = DreamCityGeometry::Difference(Available, { Part });
					}
				}
			}
		}
	}

	void FBlockCutter::SplitLarge()
	{
		if (Rules.MaxArea <= 0)
		{
			return;
		}
		// Halves of halves, a few times at most: a lot sixteen times too large is a block, not a lot.
		constexpr int32 MaxHalvings = 4;
		TArray<TPair<FWorkLot, int32>> Pending;
		for (FWorkLot& Lot : Lots)
		{
			Pending.Emplace(MoveTemp(Lot), 0);
		}
		Lots.Reset();
		Algo::Reverse(Pending);
		while (!Pending.IsEmpty())
		{
			TPair<FWorkLot, int32> Item = Pending.Pop(EAllowShrinking::No);
			TArray<FVector2D> Before;
			TArray<FVector2D> After;
			if (Item.Value >= MaxHalvings || DreamCityGeometry::SignedArea(Item.Key.Ring) <= Rules.MaxArea || !Halve(Item.Key.Ring, Before, After)
				|| DreamCityGeometry::SignedArea(Before) < Rules.MinArea || DreamCityGeometry::SignedArea(After) < Rules.MinArea)
			{
				Lots.Add(MoveTemp(Item.Key));
				continue;
			}
			// Depth first, the half before the cut first, so the order lots come out in is the land's.
			for (TArray<FVector2D>* Half : { &After, &Before })
			{
				FWorkLot Part;
				Part.Ring = MoveTemp(*Half);
				Part.bInner = Item.Key.bInner || !FacesFrontage(Part.Ring);
				Part.SlotParent = Part.bInner ? INDEX_NONE : Item.Key.SlotParent;
				Pending.Emplace(MoveTemp(Part), Item.Value + 1);
			}
		}
	}

	void FBlockCutter::AddFlags()
	{
		if (Rules.Flag <= 0)
		{
			return;
		}
		for (int32 InnerIndex = 0; InnerIndex < Lots.Num(); ++InnerIndex)
		{
			FWorkLot& Inner = Lots[InnerIndex];
			if (!Inner.bInner || FacesFrontage(Inner.Ring))
			{
				continue;
			}
			const FPolygon InnerPolygon = DreamCityGeometry::RingPolygon(Inner.Ring);
			const TArray<FPolygon> InnerReach = DreamCityGeometry::Offset({ InnerPolygon }, 5.0);
			const FBox2D InnerBounds = RingBounds(Inner.Ring).ExpandBy(5.0);

			// The shortest pole: along either end of the street edge of a frontage lot beside the inner lot, from the
			// street until past the inner lot's edge, inside that frontage lot.
			int32 BestLot = INDEX_NONE;
			double BestArea = TNumericLimits<double>::Max();
			TArray<FPolygon> BestPole;
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				const FWorkLot& Front = Lots[Index];
				if (Front.bInner || !RingBounds(Front.Ring).Intersect(InnerBounds))
				{
					continue;
				}
				const FPolygon FrontPolygon = DreamCityGeometry::RingPolygon(Front.Ring);
				if (DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection(InnerReach, { FrontPolygon })) < Rules.Flag * 5.0)
				{
					continue;
				}
				const TArray<FVector2D> FrontOutline = Outline(Front.Ring);
				for (int32 Edge = 0; Edge < FrontOutline.Num(); ++Edge)
				{
					const FVector2D& A = FrontOutline[Edge];
					const FVector2D& B = FrontOutline[(Edge + 1) % FrontOutline.Num()];
					const int32 Street = StreetAlong(A, B, Streets);
					if (Street == INDEX_NONE || !Streets[Street].bFrontage || FVector2D::Distance(A, B) < 2.0 * Rules.Flag)
					{
						continue;
					}
					// Counter-clockwise, the lot lies to the left of its edges.
					const FVector2D Along = (B - A).GetSafeNormal();
					const FVector2D Inward(-Along.Y, Along.X);
					double Reach = 0;
					for (const TArray<FVector2D>* Ring : { &Front.Ring, static_cast<const TArray<FVector2D>*>(&Inner.Ring) })
					{
						for (const FVector2D& Point : *Ring)
						{
							Reach = FMath::Max(Reach, FVector2D::DotProduct(Point - A, Inward));
						}
					}
					for (const FVector2D& Base : { A, B - Along * Rules.Flag })
					{
						// From a little out in the street, so the pole takes the whole of its stretch of frontage.
						const TArray<FVector2D> Box = { Base - Inward * FrontageOverhang, Base + Along * Rules.Flag - Inward * FrontageOverhang,
							Base + Along * Rules.Flag + Inward * Reach, Base + Inward * Reach };
						const TArray<FPolygon> Pole = DreamCityGeometry::Intersection({ FrontPolygon }, { DreamCityGeometry::RingPolygon(Box) });
						if (Pole.Num() != 1 || Pole[0].HasHoles())
						{
							continue;
						}
						// It must open onto the inner lot, and leave the frontage lot whole and big enough.
						const TArray<FPolygon> Opening = DreamCityGeometry::Intersection(DreamCityGeometry::Offset(Pole, 5.0), { InnerPolygon });
						const TArray<FPolygon> Left = DreamCityGeometry::Difference({ FrontPolygon }, Pole);
						const double Area = DreamCityGeometry::PolygonArea(Pole[0]);
						if (DreamCityGeometry::PolygonsArea(Opening) < Rules.Flag * 4.0 || Left.Num() != 1 || Left[0].HasHoles()
							|| DreamCityGeometry::PolygonArea(Left[0]) < Rules.MinArea || Area >= BestArea - 1.0)
						{
							continue;
						}
						BestLot = Index;
						BestArea = Area;
						BestPole = Pole;
					}
				}
			}
			if (BestLot == INDEX_NONE)
			{
				continue;
			}
			const TArray<FPolygon> Joined = DreamCityGeometry::Union({ InnerPolygon, BestPole[0] });
			if (Joined.Num() != 1 || Joined[0].HasHoles())
			{
				continue;
			}
			Lots[BestLot].Ring = LargestRing(DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Lots[BestLot].Ring) }, BestPole));
			Inner.Ring = OuterRing(Joined[0]);
			Inner.bFlag = true;
		}
	}

	void FBlockCutter::AbsorbScraps(const TArray<FPolygon>& Scraps)
	{
		// The land no frontage reached, grown into the lots round it while the block is still being cut (Inner = Merge).
		// How far a piece is grown to find what it touches: past the booleans' snapping, short of reaching across a street.
		constexpr double Reach = 5.0;
		// The largest first, then by where it lies, not in the order a boolean happened to leave them: one a lot takes changes
		// what the next can join.
		struct FScrap
		{
			FPolygon Polygon;
			double Area = 0;
			FVector2D Min = FVector2D::ZeroVector;
		};
		TArray<FScrap> Ordered;
		for (const FPolygon& Each : Scraps)
		{
			const TArray<FVector2D> Ring = OuterRing(Each);
			if (Ring.Num() >= 3)
			{
				const FPolygon Scrap = DreamCityGeometry::RingPolygon(Ring);
				Ordered.Add({ Scrap, DreamCityGeometry::PolygonArea(Scrap), DreamCityGeometry::PolygonBounds(Scrap).Min });
			}
		}
		Ordered.Sort([](const FScrap& A, const FScrap& B)
		{
			if (FMath::Abs(A.Area - B.Area) > 1.0)
			{
				return A.Area > B.Area;
			}
			return A.Min.X != B.Min.X ? A.Min.X < B.Min.X : A.Min.Y < B.Min.Y;
		});
		for (const FScrap& Each : Ordered)
		{
			const FPolygon& Scrap = Each.Polygon;
			const TArray<FPolygon> Grown = DreamCityGeometry::Offset({ Scrap }, Reach);
			const FBox2D Bounds = DreamCityGeometry::PolygonBounds(Scrap).ExpandBy(Reach);
			int32 Best = INDEX_NONE;
			double BestShared = 0;
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				if (!RingBounds(Lots[Index].Ring).Intersect(Bounds))
				{
					continue;
				}
				// Overlap of the grown scrap with the lot: about the length they share times the reach.
				const double Shared = DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection(Grown, { DreamCityGeometry::RingPolygon(Lots[Index].Ring) }));
				if (Shared > BestShared)
				{
					Best = Index;
					BestShared = Shared;
				}
			}
			// Touching at a corner is not sharing a side: half a metre at least.
			if (Best == INDEX_NONE || BestShared < Reach * 50.0)
			{
				continue;
			}
			const TArray<FPolygon> Joined = DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(Lots[Best].Ring), Scrap });
			if (Joined.Num() != 1 || !Joined[0].GetHoles().IsEmpty())
			{
				continue;
			}
			// A lot keeps a shape a building fits: a scrap that would leave it with a notch or a tail stays open ground.
			const TArray<FVector2D> Ring = OuterRing(Joined[0]);
			if (DreamCityGeometry::SignedArea(Ring) >= ScrapHullShare * DreamCityGeometry::SignedArea(ConvexHull(Ring)))
			{
				Lots[Best].Ring = Ring;
			}
		}
	}

	void FBlockCutter::AssignIdentities(FDreamCityLotsResult& Result)
	{
		// The streets each lot faces, before anything is carved out of it.
		TArray<int32> FrontLots;
		TArray<int32> InnerLots;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			FWorkLot& Lot = Lots[Index];
			Lot.Centroid = DreamCityGeometry::Centroid(Lot.Ring);
			if (Lot.bInner)
			{
				InnerLots.Add(Index);
				continue;
			}
			int32 Smallest = INDEX_NONE;
			const TArray<FVector2D> Edges = Outline(Lot.Ring);
			for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
			{
				const int32 Street = StreetAlong(Edges[Edge], Edges[(Edge + 1) % Edges.Num()], Streets);
				if (Street != INDEX_NONE && Streets[Street].bFrontage
					&& (Smallest == INDEX_NONE || Network.ParentEdges[Streets[Street].Parent].Id < Network.ParentEdges[Smallest].Id))
				{
					Smallest = Streets[Street].Parent;
				}
			}
			// A lot always faces the street it was cut from; should rounding hide it, that street names it.
			Lot.FrontageParent = Smallest != INDEX_NONE ? Smallest : Lot.SlotParent;
			Lot.FrontageEdge = Network.ParentEdges[Lot.FrontageParent].Id;
			FrontLots.Add(Index);
		}

		// Ordinals count along the frontage parent edge, in its direction, from where each lot's frontage starts.
		TArray<double> Position;
		Position.Init(TNumericLimits<double>::Max(), Lots.Num());
		for (const int32 Index : FrontLots)
		{
			FWorkLot& Lot = Lots[Index];
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Lot.FrontageParent];
			const TArray<FVector2D> Edges = Outline(Lot.Ring);
			for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
			{
				const FVector2D& A = Edges[Edge];
				const FVector2D& B = Edges[(Edge + 1) % Edges.Num()];
				const int32 Street = StreetAlong(A, B, Streets);
				if (Street != INDEX_NONE && Streets[Street].Parent == Lot.FrontageParent)
				{
					Position[Index] = FMath::Min(Position[Index], ParamOnParent(Parent, (A + B) * 0.5));
				}
			}
			if (Position[Index] == TNumericLimits<double>::Max())
			{
				Position[Index] = ParamOnParent(Parent, Lot.Centroid);
			}
		}
		FrontLots.Sort([this, &Position](const int32 A, const int32 B)
		{
			if (Lots[A].FrontageEdge != Lots[B].FrontageEdge)
			{
				return Lots[A].FrontageEdge < Lots[B].FrontageEdge;
			}
			return Position[A] != Position[B] ? Position[A] < Position[B] : A < B;
		});
		for (int32 Rank = 0; Rank < FrontLots.Num(); ++Rank)
		{
			FWorkLot& Lot = Lots[FrontLots[Rank]];
			Lot.Ordinal = Rank > 0 && Lots[FrontLots[Rank - 1]].FrontageEdge == Lot.FrontageEdge ? Lots[FrontLots[Rank - 1]].Ordinal + 1 : 0;
			// A block taken whole is no block cut into lots: its parts are named apart from the lots a cut would make there.
			const DreamCityIds::FMade Made = Rules.bWhole ? DreamCityIds::WholeLot(Block.Id, Lot.FrontageEdge, Lot.Ordinal, bRecord)
				: DreamCityIds::FrontageLot(Block.Id, Lot.FrontageEdge, Lot.Ordinal, bRecord);
			Lot.Id = Made.Id;
			Result.Identities.Add(DreamCityIds::Record(Made, Block.Id));
		}

		InnerLots.Sort([this](const int32 A, const int32 B)
		{
			const FVector2D& CA = Lots[A].Centroid;
			const FVector2D& CB = Lots[B].Centroid;
			const int64 QAX = FMath::RoundToInt64(CA.X / TieQuantum);
			const int64 QBX = FMath::RoundToInt64(CB.X / TieQuantum);
			if (QAX != QBX)
			{
				return QAX < QBX;
			}
			const int64 QAY = FMath::RoundToInt64(CA.Y / TieQuantum);
			const int64 QBY = FMath::RoundToInt64(CB.Y / TieQuantum);
			if (QAY != QBY)
			{
				return QAY < QBY;
			}
			return CA.X != CB.X ? CA.X < CB.X : CA.Y < CB.Y;
		});
		for (int32 Rank = 0; Rank < InnerLots.Num(); ++Rank)
		{
			FWorkLot& Lot = Lots[InnerLots[Rank]];
			Lot.Ordinal = Rank;
			const DreamCityIds::FMade Made = Rules.bWhole ? DreamCityIds::WholeLot(Block.Id, FDreamCityId(), Rank, bRecord) : DreamCityIds::InnerLot(Block.Id, Rank, bRecord);
			Lot.Id = Made.Id;
			Result.Identities.Add(DreamCityIds::Record(Made, Block.Id, /*bPositionAnchored=*/true));
		}
	}

	TArray<FPolygon> FBlockCutter::SpikeSurfaces() const
	{
		TArray<FPolygon> Surfaces;
		for (const FStreet& Spike : Spikes)
		{
			if (Spike.bFrontage)
			{
				Surfaces.Append(SurfaceOf(Spike));
			}
		}
		return Surfaces;
	}

	TArray<FPolygon> FBlockCutter::StreetSurfaces() const
	{
		// What the block's streets and its dead ends pave and walk on, as they are shaped: its junctions' surfaces too.
		TArray<FPolygon> Surfaces;
		for (const TArray<FStreet>* Group : { &Streets, &Spikes })
		{
			for (const FStreet& Street : *Group)
			{
				if (Street.bFrontage)
				{
					Surfaces.Append(SurfaceOf(Street, /*bAsShaped=*/true));
				}
			}
		}
		return Surfaces;
	}

	void FBlockCutter::BuildMesh()
	{
		// The lots, and what the streets, as they are shaped, and the lots leave of the block: scraps beside a frontage too
		// short for a lot, pieces a dead end cut off a lot, the land between a corridor that stood in for a junction and the
		// junction itself. Each cut from the others by the booleans, on their one grid: they meet corner to corner.
		TArray<FPolygon> Taken = KeptOut;
		Taken.Append(Overpasses);
		Taken.Append(StreetSurfaces());
		TArray<TArray<FVector2D>> Rings;
		TArray<int32> Owners;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			Taken.Add(DreamCityGeometry::RingPolygon(Lots[Index].Ring));
			Rings.Add(Lots[Index].Ring);
			Owners.Add(Index);
		}
		for (const FPolygon& Piece : DreamCityGeometry::Difference(Land, Taken))
		{
			for (const FPolygon& Part : WithoutHoles(Piece))
			{
				// A hairline between a lot and a street's edge drawn two ways is no land: left out, it puts no corner on them.
				if (DreamCityGeometry::PolygonArea(Part) >= ScrapMinArea)
				{
					Rings.Add(OuterRing(Part));
					Owners.Add(INDEX_NONE);
				}
			}
		}
		// Corners closer than a centimetre are one corner, and one that near another's edge lies on it: lots grown each its own
		// way into the land behind them can meet a hair apart.
		Mesh = FDreamCityLotMesh::Build(Rings, Owners, nullptr, MatchTolerance);
	}

	void FBlockCutter::AbsorbLeftovers()
	{
		// The scraps too small to be lots and big enough to be land join the lot they share the most boundary with -- half a
		// metre of it at least, else they only touch -- where it keeps a shape a building fits, no notch or tail. The largest
		// first, then by where they lie: one a lot takes changes what the next can join.
		struct FScrap
		{
			int32 Region = INDEX_NONE;
			double Area = 0;
			FVector2D Min = FVector2D::ZeroVector;
		};
		TArray<FScrap> Ordered;
		for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
		{
			if (!Mesh.IsLive(Region) || Mesh.Regions[Region].Owner != INDEX_NONE)
			{
				continue;
			}
			const double Area = Mesh.AreaOf(Region);
			if (Area >= ScrapMinArea && Area < Rules.MinArea)
			{
				Ordered.Add({ Region, Area, RingBounds(Mesh.RingOf(Region)).Min });
			}
		}
		Ordered.Sort([](const FScrap& A, const FScrap& B)
		{
			if (FMath::Abs(A.Area - B.Area) > 1.0)
			{
				return A.Area > B.Area;
			}
			return A.Min.X != B.Min.X ? A.Min.X < B.Min.X : A.Min.Y < B.Min.Y;
		});
		constexpr double LeastShared = 50.0;
		for (const FScrap& Scrap : Ordered)
		{
			int32 Best = INDEX_NONE;
			double BestShared = LeastShared;
			for (const TPair<int32, double>& Across : Mesh.Neighbours(Scrap.Region))
			{
				if (Lots.IsValidIndex(Mesh.Regions[Across.Key].Owner) && Across.Value >= BestShared && (Best == INDEX_NONE || Across.Value > BestShared))
				{
					Best = Across.Key;
					BestShared = Across.Value;
				}
			}
			TArray<int32> Joined;
			if (Best == INDEX_NONE || !Mesh.JoinedRing(Best, Scrap.Region, Joined))
			{
				continue;
			}
			TArray<FVector2D> Ring;
			for (const int32 Corner : Joined)
			{
				Ring.Add(Mesh.Points[Corner]);
			}
			if (DreamCityGeometry::SignedArea(Ring) >= ScrapHullShare * DreamCityGeometry::SignedArea(ConvexHull(Ring)))
			{
				Mesh.Join(Best, Scrap.Region);
			}
		}

		// A scrap among lots that no lot takes whole is shared among them (ShareScrap). The largest first again.
		for (const FScrap& Scrap : Ordered)
		{
			if (Mesh.IsLive(Scrap.Region) && Mesh.Regions[Scrap.Region].Owner == INDEX_NONE && AmongLots(Mesh, Scrap.Region))
			{
				ShareScrap(Scrap.Region);
			}
		}

		// A hairline with a lot across every edge is no land either: a tip of a lot's ring that the mesh pinched off it, making
		// two of its corners a centimetre apart one corner, or a hairline a scrap's ring left so. It cannot go back to the lot it
		// was cut from -- they touch at a point -- so it joins a lot beside it (JoinBeside).
		TArray<FScrap> Hairlines;
		for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
		{
			if (!Mesh.IsLive(Region) || Mesh.Regions[Region].Owner != INDEX_NONE)
			{
				continue;
			}
			const double Area = Mesh.AreaOf(Region);
			if (Area > 0.0 && Area < ScrapMinArea)
			{
				Hairlines.Add({ Region, Area, RingBounds(Mesh.RingOf(Region)).Min });
			}
		}
		Hairlines.Sort([](const FScrap& A, const FScrap& B)
		{
			return A.Min.X != B.Min.X ? A.Min.X < B.Min.X : A.Min.Y < B.Min.Y;
		});
		for (const FScrap& Hairline : Hairlines)
		{
			// Beside a street, open ground or the block's edge it is the edge of that, not land between lots.
			if (AmongLots(Mesh, Hairline.Region))
			{
				JoinBeside(Mesh, Hairline.Region);
			}
		}
	}

	bool FBlockCutter::KeepsShape(const TArray<FVector2D>& Joined, const TArray<FVector2D>& Was) const
	{
		const auto HullShare = [](const TArray<FVector2D>& Ring)
		{
			const double Hull = DreamCityGeometry::SignedArea(ConvexHull(Ring));
			return Hull > 0.0 ? DreamCityGeometry::SignedArea(Ring) / Hull : 0.0;
		};
		if (HullShare(Joined) < FMath::Min(ScrapHullShare, HullShare(Was))
			|| DreamCity::SharpestCorner(Joined) < FMath::Min(Rules.MinCorner, DreamCity::SharpestCorner(Was)))
		{
			return false;
		}
		// Notch by notch, not their number: one the lot had that tidying folds away later is no leave for a new one.
		const double NotchSize = Rules.Notch > 0.0 ? Rules.Notch : HairlineNotch;
		TArray<TPair<FVector2D, FVector2D>> Had;
		for (const int32 At : DreamCityLotTidy::NotchEdgesOf(Was, NotchSize))
		{
			Had.Emplace(Was[At], Was[(At + 1) % Was.Num()]);
		}
		for (const int32 At : DreamCityLotTidy::NotchEdgesOf(Joined, NotchSize))
		{
			const FVector2D& A = Joined[At];
			const FVector2D& B = Joined[(At + 1) % Joined.Num()];
			if (!Had.ContainsByPredicate([&A, &B](const TPair<FVector2D, FVector2D>& Edge) { return Edge.Key.Equals(A, 0.01) && Edge.Value.Equals(B, 0.01); }))
			{
				return false;
			}
		}
		return true;
	}

	bool FBlockCutter::AmongLots(const FDreamCityLotMesh& InMesh, const int32 Region) const
	{
		const TArray<FVector2D> Own = InMesh.RingOf(Region);
		double Perimeter = 0;
		for (int32 Index = 0; Index < Own.Num(); ++Index)
		{
			Perimeter += FVector2D::Distance(Own[Index], Own[(Index + 1) % Own.Num()]);
		}
		double AlongLots = 0;
		for (const TPair<int32, double>& Across : InMesh.Neighbours(Region))
		{
			AlongLots += Lots.IsValidIndex(InMesh.Regions[Across.Key].Owner) ? Across.Value : 0.0;
		}
		return AlongLots > 0.0 && AlongLots >= Perimeter - MatchTolerance;
	}

	bool FBlockCutter::JoinBeside(FDreamCityLotMesh& InMesh, const int32 Region) const
	{
		TArray<TPair<int32, double>> Beside = InMesh.Neighbours(Region);
		Beside.RemoveAll([&](const TPair<int32, double>& Across) { return !Lots.IsValidIndex(InMesh.Regions[Across.Key].Owner); });
		// The most shared first; of two sharing as much, the one round the region's ring first.
		Beside.StableSort([](const TPair<int32, double>& A, const TPair<int32, double>& B) { return A.Value > B.Value; });
		for (const TPair<int32, double>& Across : Beside)
		{
			TArray<int32> Joined;
			if (!InMesh.JoinedRing(Across.Key, Region, Joined))
			{
				continue;
			}
			TArray<FVector2D> Ring;
			for (const int32 Corner : Joined)
			{
				Ring.Add(InMesh.Points[Corner]);
			}
			if (KeepsShape(Ring, InMesh.RingOf(Across.Key)))
			{
				InMesh.Join(Across.Key, Region);
				return true;
			}
		}
		return false;
	}

	bool FBlockCutter::ShareScrap(const int32 Region)
	{
		// On a copy of the mesh, kept only if more of the scrap goes to lots than none.
		FDreamCityLotMesh Trial = Mesh;
		const double Was = Trial.AreaOf(Region);
		if (JoinBeside(Trial, Region))
		{
			Mesh = MoveTemp(Trial);
			return true;
		}
		// The lots on either side of each corner of a piece, where both are lots and they differ; and whether the two share a
		// boundary ending at that corner, with the line it runs along out from the corner.
		const auto Junction = [this](const FDreamCityLotMesh& InMesh, const int32 Piece, const int32 Index, FVector2D& OutLine)
		{
			const TArray<int32>& Ring = InMesh.Regions[Piece].Ring;
			const int32 Count = Ring.Num();
			const int32 Corner = Ring[Index];
			const int32 Before = InMesh.RegionAlong(Corner, Ring[(Index + Count - 1) % Count]);
			const int32 After = InMesh.RegionAlong(Ring[(Index + 1) % Count], Corner);
			if (Before == INDEX_NONE || After == INDEX_NONE || Before == After || !Lots.IsValidIndex(InMesh.Regions[Before].Owner)
				|| !Lots.IsValidIndex(InMesh.Regions[After].Owner))
			{
				return 0;
			}
			const TArray<int32>& Lot = InMesh.Regions[Before].Ring;
			const int32 At = Lot.Find(Corner);
			if (At != INDEX_NONE)
			{
				for (const int32 Other : { Lot[(At + Lot.Num() - 1) % Lot.Num()], Lot[(At + 1) % Lot.Num()] })
				{
					if (InMesh.RegionAlong(Other, Corner) == After || InMesh.RegionAlong(Corner, Other) == After)
					{
						OutLine = (InMesh.Points[Corner] - InMesh.Points[Other]).GetSafeNormal();
						return OutLine.IsNearlyZero() ? 0 : 2;
					}
				}
			}
			return 1;
		};
		// First each lot round it takes its own column of it, the lot sharing the most first: the piece between the two edges of
		// the lot that leave its boundary with the scrap, carried on across it, where the lot's shape is no worse for it.
		TArray<int32> Pieces = { Region };
		const auto Column = [this](FDreamCityLotMesh& InMesh, const int32 Piece, const int32 Lot, TArray<int32>& OutMade)
		{
			int32 Holding = Piece;
			for (const bool bStart : { true, false })
			{
				// The lot's boundary with the piece, as the piece's ring has it: its longest run of edges with the lot across.
				const TArray<int32> Ring = InMesh.Regions[Holding].Ring;
				const int32 Count = Ring.Num();
				int32 BestFirst = INDEX_NONE;
				int32 BestCount = 0;
				double BestLength = 0;
				for (int32 First = 0; First < Count; ++First)
				{
					const bool bAcross = InMesh.RegionAlong(Ring[(First + 1) % Count], Ring[First]) == Lot;
					const bool bBefore = InMesh.RegionAlong(Ring[First], Ring[(First + Count - 1) % Count]) == Lot;
					if (!bAcross || (bBefore && Count > 1))
					{
						continue;
					}
					int32 Run = 0;
					double Length = 0;
					while (Run < Count && InMesh.RegionAlong(Ring[(First + Run + 1) % Count], Ring[(First + Run) % Count]) == Lot)
					{
						Length += FVector2D::Distance(InMesh.Points[Ring[(First + Run) % Count]], InMesh.Points[Ring[(First + Run + 1) % Count]]);
						++Run;
					}
					if (Length > BestLength)
					{
						BestFirst = First;
						BestCount = Run;
						BestLength = Length;
					}
				}
				if (BestFirst == INDEX_NONE || BestCount >= Count)
				{
					return Holding;
				}
				// At the run's start the lot's ring goes on past the corner away from the piece; at its end it came from there.
				const int32 Corner = Ring[bStart ? BestFirst : (BestFirst + BestCount) % Count];
				const TArray<int32>& Own = InMesh.Regions[Lot].Ring;
				const int32 At = Own.Find(Corner);
				if (At == INDEX_NONE)
				{
					continue;
				}
				const int32 Off = Own[bStart ? (At + 1) % Own.Num() : (At + Own.Num() - 1) % Own.Num()];
				const FVector2D Line = (InMesh.Points[Corner] - InMesh.Points[Off]).GetSafeNormal();
				if (Line.IsNearlyZero())
				{
					continue;
				}
				FDreamCityLotMesh Cut = InMesh;
				const int32 Made = CutRegion(Cut, Holding, Corner, Line, ScrapMinArea);
				if (Made == INDEX_NONE)
				{
					continue;
				}
				InMesh = MoveTemp(Cut);
				OutMade.Add(Made);
				// The lot's piece is the one it shares the most of now.
				if (InMesh.SharedLength(Made, Lot) > InMesh.SharedLength(Holding, Lot))
				{
					Holding = Made;
				}
			}
			return Holding;
		};
		for (bool bTaken = true; bTaken;)
		{
			bTaken = false;
			for (int32 Piece = 0; Piece < Pieces.Num() && !bTaken; ++Piece)
			{
				if (!Trial.IsLive(Pieces[Piece]) || Trial.Regions[Pieces[Piece]].Owner != INDEX_NONE)
				{
					continue;
				}
				TArray<TPair<int32, double>> Beside = Trial.Neighbours(Pieces[Piece]);
				Beside.RemoveAll([&](const TPair<int32, double>& Across) { return !Lots.IsValidIndex(Trial.Regions[Across.Key].Owner); });
				Beside.StableSort([](const TPair<int32, double>& A, const TPair<int32, double>& B) { return A.Value > B.Value; });
				for (const TPair<int32, double>& Across : Beside)
				{
					FDreamCityLotMesh Next = Trial;
					TArray<int32> Made;
					const int32 Share = Column(Next, Pieces[Piece], Across.Key, Made);
					TArray<int32> Joined;
					if (!Next.JoinedRing(Across.Key, Share, Joined))
					{
						continue;
					}
					TArray<FVector2D> Ring;
					for (const int32 Corner : Joined)
					{
						Ring.Add(Next.Points[Corner]);
					}
					if (KeepsShape(Ring, Next.RingOf(Across.Key)))
					{
						Next.Join(Across.Key, Share);
						Trial = MoveTemp(Next);
						Pieces.Append(Made);
						bTaken = true;
						break;
					}
				}
			}
		}
		// A piece left between two lots that meet at its corner without a boundary between them there: across that corner's
		// bisector, each part to a lot beside it.
		for (int32 Piece = 0; Piece < Pieces.Num(); ++Piece)
		{
			if (!Trial.IsLive(Pieces[Piece]) || Trial.Regions[Pieces[Piece]].Owner != INDEX_NONE)
			{
				continue;
			}
			const TArray<int32> Ring = Trial.Regions[Pieces[Piece]].Ring;
			const int32 Count = Ring.Num();
			for (int32 Index = 0; Index < Count; ++Index)
			{
				FVector2D Line;
				if (Junction(Trial, Pieces[Piece], Index, Line) != 1)
				{
					continue;
				}
				const FVector2D Here = Trial.Points[Ring[Index]];
				const FVector2D ToBefore = (Trial.Points[Ring[(Index + Count - 1) % Count]] - Here).GetSafeNormal();
				const FVector2D ToAfter = (Trial.Points[Ring[(Index + 1) % Count]] - Here).GetSafeNormal();
				FVector2D Bisector = ToBefore + ToAfter;
				if (Bisector.SizeSquared() < UE_KINDA_SMALL_NUMBER)
				{
					Bisector = FVector2D(-ToAfter.Y, ToAfter.X);
				}
				else
				{
					// Counter-clockwise, a corner turning right is reflex: its inside lies the other way.
					Bisector = FVector2D::CrossProduct(-ToBefore, ToAfter) < 0.0 ? -Bisector.GetSafeNormal() : Bisector.GetSafeNormal();
				}
				FDreamCityLotMesh Next = Trial;
				const int32 Made = CutRegion(Next, Pieces[Piece], Ring[Index], Bisector, ScrapMinArea);
				if (Made == INDEX_NONE)
				{
					continue;
				}
				const bool bKept = JoinBeside(Next, Pieces[Piece]);
				const bool bMade = JoinBeside(Next, Made);
				if (bKept || bMade)
				{
					Trial = MoveTemp(Next);
					Pieces.Add(Made);
					// What is left of this piece, if any, is looked at again.
					--Piece;
					break;
				}
			}
		}
		// What no lot took is one piece again.
		for (bool bJoined = true; bJoined;)
		{
			bJoined = false;
			for (int32 A = 0; A < Pieces.Num() && !bJoined; ++A)
			{
				for (int32 B = 0; B < Pieces.Num() && !bJoined; ++B)
				{
					if (A != B && Trial.IsLive(Pieces[A]) && Trial.IsLive(Pieces[B]) && Trial.Regions[Pieces[A]].Owner == INDEX_NONE
						&& Trial.Regions[Pieces[B]].Owner == INDEX_NONE && Trial.SharedLength(Pieces[A], Pieces[B]) > 0.0)
					{
						bJoined = Trial.Join(Pieces[A], Pieces[B]);
					}
				}
			}
		}
		double Left = 0;
		for (const int32 Piece : Pieces)
		{
			Left += Trial.IsLive(Piece) && Trial.Regions[Piece].Owner == INDEX_NONE ? Trial.AreaOf(Piece) : 0.0;
		}
		if (Left > Was - 1.0)
		{
			return false;
		}
		Mesh = MoveTemp(Trial);
		return true;
	}

	void FBlockCutter::Carve()
	{
		// What the dead ends pave, and the ground kept open under the raised roads.
		TArray<FPolygon> Surfaces = SpikeSurfaces();
		Surfaces.Append(Overpasses);
		if (Surfaces.IsEmpty())
		{
			return;
		}
		// What the dead ends reach, their junctions' corners included, and what the raised roads keep open.
		TArray<FBox2D> Reaches;
		for (const FPolygon& Surface : Surfaces)
		{
			Reaches.Add(DreamCityGeometry::PolygonBounds(Surface));
		}
		for (int32 Index = Lots.Num() - 1; Index >= 0; --Index)
		{
			FWorkLot& Lot = Lots[Index];
			const FBox2D Bounds = RingBounds(Lot.Ring);
			if (!Reaches.ContainsByPredicate([&Bounds](const FBox2D& Reach) { return Reach.Intersect(Bounds); }))
			{
				continue;
			}
			TArray<FPolygon> Parts;
			for (const FPolygon& Piece : DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Lot.Ring) }, Surfaces))
			{
				Parts.Append(WithoutHoles(Piece));
			}
			int32 Largest = INDEX_NONE;
			double LargestArea = 0;
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				const double Area = DreamCityGeometry::PolygonArea(Parts[Part]);
				if (Area > LargestArea)
				{
					LargestArea = Area;
					Largest = Part;
				}
			}
			if (Largest == INDEX_NONE || LargestArea < UE_KINDA_SMALL_NUMBER)
			{
				Lots.RemoveAt(Index);
				continue;
			}
			Lot.Ring = OuterRing(Parts[Largest]);
		}
	}

	void FBlockCutter::PassThrough(FDreamCityLotsResult& Result)
	{
		if (Throughs.IsEmpty())
		{
			return;
		}
		TArray<FBox2D> Reaches;
		for (const FPolygon& Through : Throughs)
		{
			Reaches.Add(DreamCityGeometry::PolygonBounds(Through));
		}
		const auto PartsOf = [this](const TArray<FPolygon>& Pieces)
		{
			TArray<FPolygon> Parts;
			for (const FPolygon& Piece : Pieces)
			{
				for (const FPolygon& Part : WithoutHoles(Piece))
				{
					// Hairlines the booleans leave along the way's edge are no piece.
					if (DreamCityGeometry::PolygonArea(Part) >= ScrapMinArea)
					{
						Parts.Add(Part);
					}
				}
			}
			return Parts;
		};
		const int32 Cut = Lots.Num();
		for (int32 Index = 0; Index < Cut; ++Index)
		{
			const FBox2D Bounds = RingBounds(Lots[Index].Ring);
			if (!Reaches.ContainsByPredicate([&Bounds](const FBox2D& Reach) { return Reach.Intersect(Bounds); }))
			{
				continue;
			}
			const FPolygon Ring = DreamCityGeometry::RingPolygon(Lots[Index].Ring);
			TArray<FPolygon> Under = PartsOf(DreamCityGeometry::Intersection({ Ring }, Throughs));
			if (Under.IsEmpty())
			{
				continue;
			}
			// A piece beside the way too small or too thin to be built on is the building's under the way: it joins the piece
			// under the way it touches.
			TArray<FPolygon> Beside;
			for (const FPolygon& Part : PartsOf(DreamCityGeometry::Difference({ Ring }, Throughs)))
			{
				if (DreamCityGeometry::PolygonArea(Part) >= Rules.MinArea && (Rules.MinWidth <= 0.0 || DreamCity::FootprintWidth(OuterRing(Part)) >= Rules.MinWidth))
				{
					Beside.Add(Part);
					continue;
				}
				bool bJoined = false;
				for (FPolygon& Column : Under)
				{
					const TArray<FPolygon> Joined = DreamCityGeometry::Union({ Column, Part });
					if (Joined.Num() == 1 && Joined[0].GetHoles().IsEmpty())
					{
						Column = Joined[0];
						bJoined = true;
						break;
					}
				}
				if (!bJoined)
				{
					Beside.Add(Part);
				}
			}

			// The lot keeps its identity on its largest piece beside the way, or under it where none is beside; the rest are
			// pieces of its building, numbered from the frame's corner by their middles to the metre, those beside first.
			struct FPart
			{
				TArray<FVector2D> Ring;
				bool bColumn = false;
				double Area = 0.0;
				FVector2D Centroid = FVector2D::ZeroVector;
			};
			TArray<FPart> Parts;
			for (const TArray<FPolygon>* Group : { &Beside, &Under })
			{
				for (const FPolygon& Part : *Group)
				{
					FPart& Each = Parts.AddDefaulted_GetRef();
					Each.Ring = OuterRing(Part);
					Each.bColumn = Group == &Under;
					Each.Area = DreamCityGeometry::PolygonArea(Part);
					Each.Centroid = DreamCityGeometry::Centroid(Each.Ring);
				}
			}
			int32 Kept = INDEX_NONE;
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				if (Kept == INDEX_NONE || (Parts[Kept].bColumn && !Parts[Part].bColumn) || (Parts[Kept].bColumn == Parts[Part].bColumn && Parts[Part].Area > Parts[Kept].Area))
				{
					Kept = Part;
				}
			}
			const FPart Keep = Parts[Kept];
			Parts.RemoveAt(Kept);
			Parts.Sort([](const FPart& A, const FPart& B)
			{
				if (A.bColumn != B.bColumn)
				{
					return !A.bColumn;
				}
				const int64 AX = FMath::RoundToInt64(A.Centroid.X / TieQuantum);
				const int64 BX = FMath::RoundToInt64(B.Centroid.X / TieQuantum);
				if (AX != BX)
				{
					return AX < BX;
				}
				const int64 AY = FMath::RoundToInt64(A.Centroid.Y / TieQuantum);
				const int64 BY = FMath::RoundToInt64(B.Centroid.Y / TieQuantum);
				return AY != BY ? AY < BY : (A.Centroid.X != B.Centroid.X ? A.Centroid.X < B.Centroid.X : A.Centroid.Y < B.Centroid.Y);
			});
			Lots[Index].Ring = Keep.Ring;
			Lots[Index].bColumn = Keep.bColumn;
			Lots[Index].Centroid = Keep.Centroid;
			const FWorkLot Whole = Lots[Index];
			for (int32 Piece = 0; Piece < Parts.Num(); ++Piece)
			{
				FWorkLot& Made = Lots.Add_GetRef(Whole);
				Made.Ring = Parts[Piece].Ring;
				Made.bColumn = Parts[Piece].bColumn;
				Made.bFlag = false;
				Made.Building = Whole.Id;
				Made.Centroid = Parts[Piece].Centroid;
				const DreamCityIds::FMade Id = DreamCityIds::LotPiece(Whole.Id, Piece, bRecord);
				Made.Id = Id.Id;
				Result.Identities.Add(DreamCityIds::Record(Id, Whole.Id));
			}
		}
	}

	void FBlockCutter::Tidy()
	{
		const DreamCityLotTidy::FRules Tidiness = { Rules.MinWidth, Rules.Notch, Rules.MinCorner };
		if (Tidiness.IsOff() || Lots.IsEmpty())
		{
			return;
		}
		TArray<FStreet> Faced = Streets;
		Faced.Append(Spikes);
		// What lies along a street, a shore, open public ground or land kept clear is where the lots end, and its edge stays
		// where it is: the same lots whether the ground is faced or only kept clear.
		const auto AlongStreet = [this, &Faced](const FVector2D& A, const FVector2D& B)
		{
			if (StreetAlong(A, B, Faced) != INDEX_NONE || !OpenAlong(A, B).IsNone())
			{
				return true;
			}
			const FVector2D Middle = (A + B) * 0.5;
			for (const TArray<FVector2D>& Ring : Rules.KeepOut)
			{
				bool bAlong = Ring.Num() >= 3;
				for (const FVector2D& Point : { A, Middle, B })
				{
					bAlong = bAlong && DreamCityGeometry::ClosestOnPolyline(Point, Ring, /*bClosed=*/true).Distance <= OpenSlack;
				}
				if (bAlong)
				{
					return true;
				}
			}
			return false;
		};
		// The lots as tidying knows them, by the index the mesh's regions are owned by.
		TArray<DreamCityLotTidy::FLot> Items;
		for (const FWorkLot& Lot : Lots)
		{
			DreamCityLotTidy::FLot& Item = Items.AddDefaulted_GetRef();
			Item.Id = Lot.Id;
			Item.Street = Lot.bInner ? INDEX_NONE : Lot.FrontageParent;
			// A flag lot is a pole and a body, and its pole is no sliver; the piece of a building under a way is where the way
			// passes, and nothing else takes it.
			Item.bFrozen = Lot.bFlag || Lot.bColumn;
		}
		DreamCityLotTidy::Tidy(Mesh, Items, Tidiness, AlongStreet);
	}

	void FBlockCutter::FinishMesh()
	{
		// Corners closer than a centimetre one corner, and corners that are no corner gone, for every region at once; then
		// each lot as the mesh has it, and the lots tidying joined to others or gave up gone.
		Mesh.Clean(MatchTolerance, StraightDeviation);
		TArray<FWorkLot> Kept;
		LotRegions.Reset();
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			const int32 Region = Mesh.RegionOf(Index);
			if (Region == INDEX_NONE)
			{
				continue;
			}
			FWorkLot& Lot = Kept.Add_GetRef(MoveTemp(Lots[Index]));
			Lot.Ring = Mesh.RingOf(Region);
			LotRegions.Add(Region);
		}
		Lots = MoveTemp(Kept);
		for (FDreamCityLotMesh::FRegion& Region : Mesh.Regions)
		{
			Region.Owner = INDEX_NONE;
		}
		for (int32 Index = 0; Index < LotRegions.Num(); ++Index)
		{
			Mesh.Regions[LotRegions[Index]].Owner = Index;
		}
	}

	void FBlockCutter::FindGaps()
	{
		Gaps.Init(false, Mesh.Regions.Num());
		for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
		{
			if (!Mesh.IsLive(Region) || Mesh.Regions[Region].Owner != INDEX_NONE)
			{
				continue;
			}
			const TArray<FVector2D> Ring = Mesh.RingOf(Region);
			if (Ring.Num() < 3)
			{
				continue;
			}
			double Perimeter = 0.0;
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				Perimeter += FVector2D::Distance(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
			}
			// How much of its boundary lots are across, and how many lots.
			double AlongLots = 0.0;
			TSet<int32> Beside;
			for (const TPair<int32, double>& Across : Mesh.Neighbours(Region))
			{
				if (Lots.IsValidIndex(Mesh.Regions[Across.Key].Owner))
				{
					AlongLots += Across.Value;
					Beside.Add(Mesh.Regions[Across.Key].Owner);
				}
			}
			const double Width = DreamCity::FootprintWidth(Ring);
			const bool bAmongLots = AlongLots > 0.0 && AlongLots >= Perimeter - MatchTolerance;
			if (bAmongLots)
			{
				// Shut in by lots: smaller than a lot could be, or too narrow to stand in.
				Gaps[Region] = FMath::Abs(DreamCityGeometry::SignedArea(Ring)) < GapArea || Width < GapWidth;
			}
			else
			{
				// Open at an end: between two lots or more, along most of it, too narrow to stand in.
				Gaps[Region] = Width < GapWidth && Beside.Num() >= 2 && AlongLots >= Perimeter * GapAlongLots;
			}
		}
	}

	void FBlockCutter::Classify(FDreamCityLotsResult& Result)
	{
		TArray<FStreet> Faced = Streets;
		Faced.Append(Spikes);

		// What lies across every edge: another lot sharing it, as the mesh has it, else a street, open ground, or nothing.
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			FWorkLot& Lot = Lots[Index];
			const TArray<int32>& Corners = Mesh.Regions[LotRegions[Index]].Ring;
			const int32 Count = Lot.Ring.Num();
			Lot.NeighborLot.Init(INDEX_NONE, Count);
			Lot.NeighborEdge.Init(INDEX_NONE, Count);
			Lot.Street.Init(INDEX_NONE, Count);
			Lot.Open.Init(NAME_None, Count);
			Lot.Gap.Init(false, Count);
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FVector2D& A = Lot.Ring[Edge];
				const FVector2D& B = Lot.Ring[(Edge + 1) % Count];
				const int32 From = Corners[Edge];
				const int32 To = Corners[(Edge + 1) % Count];
				const int32 Across = Mesh.RegionAlong(To, From);
				if (Across != INDEX_NONE && Lots.IsValidIndex(Mesh.Regions[Across].Owner))
				{
					Lot.NeighborLot[Edge] = Mesh.Regions[Across].Owner;
					// Its edge from To to From starts where its ring has To.
					Lot.NeighborEdge[Edge] = Mesh.Regions[Across].Ring.Find(To);
				}
				Lot.Gap[Edge] = Across != INDEX_NONE && Gaps.IsValidIndex(Across) && Gaps[Across];
				if (Lot.NeighborLot[Edge] == INDEX_NONE)
				{
					Lot.Street[Edge] = StreetAlong(A, B, Faced);
					// Nothing across but air: the water and promenade of a shore, or ground kept clear for lots to face.
					if (Lot.Street[Edge] != INDEX_NONE && Faced[Lot.Street[Edge]].bWater)
					{
						Lot.Open[Edge] = DreamCity::LotEdgeTags::Water;
					}
					else if (Lot.Street[Edge] == INDEX_NONE)
					{
						Lot.Open[Edge] = OpenAlong(A, B);
					}
				}
			}
		}

		// Polygon[0] starts the front anchor edge: the longest unbroken frontage on the smallest street the lot
		// faces. A lot facing no street starts at the longest unbroken run of edges facing open ground, and one facing
		// none of that at its edge with the smallest neighbour.
		TArray<int32> Rotation;
		Rotation.Init(0, Lots.Num());
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			const FWorkLot& Lot = Lots[Index];
			const int32 Count = Lot.Ring.Num();
			FDreamCityId SmallestStreet;
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const int32 Street = Lot.Street[Edge];
				if (Street != INDEX_NONE && Faced[Street].bFrontage && (!SmallestStreet.IsValid() || Faced[Street].ParentId < SmallestStreet))
				{
					SmallestStreet = Faced[Street].ParentId;
				}
			}
			const auto OnSmallest = [&](const int32 Edge)
			{
				const int32 Street = Lot.Street[(Edge + Count) % Count];
				return Street != INDEX_NONE && Faced[Street].bFrontage && Faced[Street].ParentId == SmallestStreet;
			};
			int32 Anchor = INDEX_NONE;
			if (SmallestStreet.IsValid())
			{
				double BestLength = -1;
				for (int32 Edge = 0; Edge < Count; ++Edge)
				{
					// Only where a run of frontage on that street begins.
					if (!OnSmallest(Edge) || OnSmallest(Edge - 1))
					{
						continue;
					}
					double Length = 0;
					for (int32 Step = 0; Step < Count && OnSmallest(Edge + Step); ++Step)
					{
						Length += FVector2D::Distance(Lot.Ring[(Edge + Step) % Count], Lot.Ring[(Edge + Step + 1) % Count]);
					}
					if (Length > BestLength + MatchTolerance)
					{
						BestLength = Length;
						Anchor = Edge;
					}
				}
				if (Anchor == INDEX_NONE)
				{
					// Every edge faces that street.
					Anchor = 0;
				}
			}
			else
			{
				const auto OnOpen = [&Lot, Count](const int32 Edge) { return !Lot.Open[(Edge + Count) % Count].IsNone(); };
				double BestOpen = -1;
				bool bAnyOpen = false;
				for (int32 Edge = 0; Edge < Count; ++Edge)
				{
					bAnyOpen |= OnOpen(Edge);
					if (!OnOpen(Edge) || OnOpen(Edge - 1))
					{
						continue;
					}
					double Length = 0;
					for (int32 Step = 0; Step < Count && OnOpen(Edge + Step); ++Step)
					{
						Length += FVector2D::Distance(Lot.Ring[(Edge + Step) % Count], Lot.Ring[(Edge + Step + 1) % Count]);
					}
					if (Length > BestOpen + MatchTolerance)
					{
						BestOpen = Length;
						Anchor = Edge;
					}
				}
				if (bAnyOpen && Anchor == INDEX_NONE)
				{
					// Every edge faces open ground.
					Anchor = 0;
				}
				const bool bOnOpenGround = Anchor != INDEX_NONE;
				FDreamCityId SmallestNeighbor;
				for (int32 Edge = 0; !bOnOpenGround && Edge < Count; ++Edge)
				{
					if (Lot.NeighborLot[Edge] != INDEX_NONE && (!SmallestNeighbor.IsValid() || Lots[Lot.NeighborLot[Edge]].Id < SmallestNeighbor))
					{
						SmallestNeighbor = Lots[Lot.NeighborLot[Edge]].Id;
						Anchor = Edge;
					}
				}
				if (Anchor == INDEX_NONE)
				{
					const TArray<FVector2D> Started = DreamCityGeometry::StartAtSmallestVertex(Lot.Ring);
					Anchor = Lot.Ring.IndexOfByKey(Started[0]);
				}
			}
			Rotation[Index] = Anchor;
		}

		const double BackCos = FMath::Cos(FMath::DegreesToRadians(45.0));
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			const FWorkLot& Work = Lots[Index];
			const int32 Count = Work.Ring.Num();
			const int32 Shift = Rotation[Index];
			FDreamCityLot& Lot = Result.Lots.AddDefaulted_GetRef();
			Lot.Id = Work.Id;
			Lot.Face = Block.Id;
			Lot.District = Rules.District;
			Lot.bInner = Work.bInner;
			Lot.Ordinal = Work.Ordinal;
			Lot.bPositionAnchored = Work.bInner;
			Lot.FrontageEdge = Work.bInner ? FDreamCityId() : Work.FrontageEdge;
			// The pieces of a building draw from its seed, so they are built alike.
			Lot.Building = Work.Building;
			Lot.Seed = DreamCity::SeedFor(SeedRoot, Work.Building.IsValid() ? Work.Building : Work.Id);
			if (Work.bColumn)
			{
				Lot.Values.Add(DreamCity::LotValues::Through, 1.0);
			}
			for (int32 Step = 0; Step < Count; ++Step)
			{
				Lot.Polygon.Add(Work.Ring[(Shift + Step) % Count]);
			}

			const FVector2D AnchorAlong = (Lot.Polygon[1 % Count] - Lot.Polygon[0]).GetSafeNormal();
			const FVector2D AnchorOut(AnchorAlong.Y, -AnchorAlong.X);
			const bool bHasFront = !Work.bInner || Work.Street.ContainsByPredicate([&Faced](const int32 Street) { return Street != INDEX_NONE && Faced[Street].bFrontage; })
				|| Work.Open.ContainsByPredicate([](const FName Open) { return !Open.IsNone(); });

			TArray<FDreamCityId> FrontStreets;
			double Frontage = 0;
			double OpenFrontage = 0;
			double LotDepth = 0;
			for (int32 Step = 0; Step < Count; ++Step)
			{
				const int32 Edge = (Shift + Step) % Count;
				const FVector2D& A = Lot.Polygon[Step];
				const FVector2D& B = Lot.Polygon[(Step + 1) % Count];
				LotDepth = FMath::Max(LotDepth, FMath::Abs(FVector2D::DotProduct(A - Lot.Polygon[0], AnchorOut)));
				FDreamCityLotEdge& Out = Lot.Edges.AddDefaulted_GetRef();
				const FVector2D Along = (B - A).GetSafeNormal();
				const FVector2D Outward(Along.Y, -Along.X);
				const bool bFacingAway = bHasFront && FVector2D::DotProduct(Outward, -AnchorOut) >= BackCos;
				if (Work.NeighborLot[Edge] != INDEX_NONE)
				{
					Out.Neighbor = Lots[Work.NeighborLot[Edge]].Id;
					Out.Category = SharesWall(Index, Work.NeighborLot[Edge]) ? EDreamCityEdgeCategory::Party : (bFacingAway ? EDreamCityEdgeCategory::Back : EDreamCityEdgeCategory::Side);
				}
				else if (Work.Street[Edge] != INDEX_NONE && Faced[Work.Street[Edge]].bFrontage)
				{
					const FDreamCityId& Street = Faced[Work.Street[Edge]].ParentId;
					Out.Category = EDreamCityEdgeCategory::Front;
					Out.Neighbor = Street;
					FrontStreets.AddUnique(Street);
					if (Street == Lot.FrontageEdge || Work.bFlag)
					{
						Frontage += FVector2D::Distance(A, B);
					}
					// A park, a plaza or a square across the street.
					if (const EDreamCityOpenKind* Across = Rules.OpenAcross.Find(Faced[Work.Street[Edge]].SubEdgeId))
					{
						Out.Tags.Add(DreamCity::LotEdgeTags::Open);
						Out.Tags.Add(DreamCity::OpenTag(*Across));
					}
				}
				else if (!Work.Open[Edge].IsNone())
				{
					// Open public ground is a front too: nothing is across but the ground itself, so there is no road to name.
					Out.Category = EDreamCityEdgeCategory::Front;
					Out.Tags.Add(DreamCity::LotEdgeTags::Open);
					Out.Tags.Add(Work.Open[Edge]);
					if (Work.Street[Edge] != INDEX_NONE)
					{
						Out.Tags.Add(TEXT("boundary"));
					}
					OpenFrontage += FVector2D::Distance(A, B);
				}
				else
				{
					Out.Category = bFacingAway ? EDreamCityEdgeCategory::Back : EDreamCityEdgeCategory::Side;
					if (Work.Street[Edge] != INDEX_NONE)
					{
						Out.Tags.Add(Faced[Work.Street[Edge]].bWall ? TEXT("wall") : TEXT("boundary"));
					}
					// A gap between lots across: its building builds a blind wall of its own along it.
					if (Work.Gap[Edge])
					{
						Out.Tags.Add(DreamCity::LotEdgeTags::Gap);
					}
				}
			}

			Lot.Values.Add(DreamCity::LotValues::Area, DreamCityGeometry::SignedArea(Lot.Polygon));
			// A lot with no street to face is as wide as the ground it faces.
			Lot.Values.Add(DreamCity::LotValues::Frontage, FrontStreets.IsEmpty() ? OpenFrontage : Frontage);
			Lot.Values.Add(DreamCity::LotValues::Depth, LotDepth);
			Lot.Values.Add(DreamCity::LotValues::Corner, FrontStreets.Num() >= 2 ? 1.0 : 0.0);
			if (Work.bFlag)
			{
				Lot.Values.Add(DreamCity::LotValues::Flag, 1.0);
			}

			// The ground under a lot: its street's height where the lot meets it, or the block's mean height.
			if (!Work.bInner)
			{
				const FDreamCityParentEdge& Parent = Network.ParentEdges[Work.FrontageParent];
				Lot.BaseZ = DreamCityGeometry::PointAtParam(Parent.Points, Parent.bClosed, ParamOnParent(Parent, Lot.Polygon[0])).Z;
			}
			else
			{
				double Sum = 0;
				int32 Samples = 0;
				for (const FDreamCityBlockSide& Side : Block.Sides)
				{
					for (const FVector& Point : Network.SubEdges[Side.SubEdge].Points)
					{
						Sum += Point.Z;
						++Samples;
					}
				}
				Lot.BaseZ = Samples > 0 ? Sum / Samples : 0.0;
			}
		}
		const int32 FirstOut = Result.Lots.Num() - Lots.Num();

		// Shared walls: named from the smaller lot, numbered along its boundary from its Polygon[0], and built
		// by it.
		{
			for (int32 Index = 0; Index < Lots.Num(); ++Index)
			{
				FDreamCityLot& Lot = Result.Lots[FirstOut + Index];
				const int32 Count = Lot.Edges.Num();
				TArray<int32> WallsWith;
				for (int32 Step = 0; Step < Count; ++Step)
				{
					const int32 Edge = (Rotation[Index] + Step) % Count;
					const int32 Other = Lots[Index].NeighborLot[Edge];
					if (Other == INDEX_NONE || !(Lot.Id < Lots[Other].Id) || !SharesWall(Index, Other))
					{
						continue;
					}
					int32 Ordinal = 0;
					for (int32 Seen = 0; Seen < WallsWith.Num(); ++Seen)
					{
						Ordinal += WallsWith[Seen] == Other ? 1 : 0;
					}
					WallsWith.Add(Other);
					const DreamCityIds::FMade Made = DreamCityIds::Party(Lot.Id, Lots[Other].Id, Ordinal, bRecord);
					Result.Identities.Add(DreamCityIds::Record(Made));

					FDreamCityLotEdge& Mine = Lot.Edges[Step];
					Mine.Party = Made.Id;
					Mine.PartySeed = DreamCity::SeedFor(SeedRoot, Made.Id);
					Mine.bOwnsParty = true;
					FDreamCityLot& Theirs = Result.Lots[FirstOut + Other];
					const int32 TheirStep = (Lots[Index].NeighborEdge[Edge] - Rotation[Other] + Theirs.Edges.Num()) % Theirs.Edges.Num();
					Theirs.Edges[TheirStep].Party = Made.Id;
					Theirs.Edges[TheirStep].PartySeed = Mine.PartySeed;
					Theirs.Edges[TheirStep].bOwnsParty = false;
				}
			}
		}
	}

	void FBlockCutter::KeepBlockLand(FDreamCityLotsResult& Result) const
	{
		// The block inside its street lines, as the mesh was built from it.
		FDreamCityBlockLand& Kept = Result.BlockLand.AddDefaulted_GetRef();
		Kept.Block = Block.Id;
		for (const FPolygon& Piece : DreamCityGeometry::Difference(Land, StreetSurfaces()))
		{
			Kept.Land.Add(DreamCityGeometry::ToArea(Piece));
		}
	}

	void FBlockCutter::KeepOpenLand(FDreamCityLotsResult& Result) const
	{
		// The land among the lots no lot holds, as the mesh has it once the lots are finished: each region of no lot, and across
		// each of its edges what a lot's edge there would face.
		TArray<FStreet> Faced = Streets;
		Faced.Append(Spikes);
		TArray<FDreamCityOpenLand> Kept;
		for (int32 Region = 0; Region < Mesh.Regions.Num(); ++Region)
		{
			if (!Mesh.IsLive(Region) || Mesh.Regions[Region].Owner != INDEX_NONE)
			{
				continue;
			}
			const TArray<int32>& Corners = Mesh.Regions[Region].Ring;
			FDreamCityOpenLand& Open = Kept.AddDefaulted_GetRef();
			Open.Block = Block.Id;
			Open.Why = Gaps.IsValidIndex(Region) && Gaps[Region] ? EDreamCityOpenLandWhy::Gap : EDreamCityOpenLandWhy::Left;
			Open.Ring = Mesh.RingOf(Region);
			const int32 Count = Open.Ring.Num();
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FVector2D& A = Open.Ring[Edge];
				const FVector2D& B = Open.Ring[(Edge + 1) % Count];
				FDreamCityLotEdge& Out = Open.Edges.AddDefaulted_GetRef();
				const int32 Across = Mesh.RegionAlong(Corners[(Edge + 1) % Count], Corners[Edge]);
				if (Across != INDEX_NONE && Lots.IsValidIndex(Mesh.Regions[Across].Owner))
				{
					Out.Neighbor = Lots[Mesh.Regions[Across].Owner].Id;
					continue;
				}
				const int32 Street = StreetAlong(A, B, Faced);
				const FName Ground = Street != INDEX_NONE && Faced[Street].bWater ? DreamCity::LotEdgeTags::Water : Street == INDEX_NONE ? OpenAlong(A, B) : NAME_None;
				if (Street != INDEX_NONE && Faced[Street].bFrontage)
				{
					Out.Category = EDreamCityEdgeCategory::Front;
					Out.Neighbor = Faced[Street].ParentId;
					if (const EDreamCityOpenKind* Kind = Rules.OpenAcross.Find(Faced[Street].SubEdgeId))
					{
						Out.Tags.Add(DreamCity::LotEdgeTags::Open);
						Out.Tags.Add(DreamCity::OpenTag(*Kind));
					}
				}
				else if (!Ground.IsNone())
				{
					Out.Category = EDreamCityEdgeCategory::Front;
					Out.Tags.Add(DreamCity::LotEdgeTags::Open);
					Out.Tags.Add(Ground);
					if (Street != INDEX_NONE)
					{
						Out.Tags.Add(TEXT("boundary"));
					}
				}
				else if (Street != INDEX_NONE)
				{
					Out.Tags.Add(Faced[Street].bWall ? TEXT("wall") : TEXT("boundary"));
				}
			}
		}
		// Westmost, then southmost: where they lie, not the order the mesh made them in.
		const auto Least = [](const FDreamCityOpenLand& Each)
		{
			FVector2D Most = Each.Ring[0];
			for (const FVector2D& Point : Each.Ring)
			{
				if (Point.X < Most.X || (Point.X == Most.X && Point.Y < Most.Y))
				{
					Most = Point;
				}
			}
			return Most;
		};
		Kept.Sort([&Least](const FDreamCityOpenLand& A, const FDreamCityOpenLand& B)
		{
			const FVector2D LA = Least(A);
			const FVector2D LB = Least(B);
			return LA.X != LB.X ? LA.X < LB.X : LA.Y < LB.Y;
		});
		Result.OpenLand.Append(MoveTemp(Kept));
	}

	uint64 FBlockCutter::Fingerprint(const FNetworkHashes& Hashes) const
	{
		FXxHash64Builder Hash;
		TArray<uint8> Bytes;
		// A struct as reflection writes it -- every field, whatever is added to it later -- with what indexes the
		// network's arrays cleared first: those say where, not what.
		const auto Struct = [&Hash, &Bytes](UScriptStruct* Type, void* Data)
		{
			Bytes.Reset();
			FMemoryWriter Writer(Bytes);
			Type->SerializeBin(Writer, Data);
			const int32 Size = Bytes.Num();
			Hash.Update(&Size, sizeof(Size));
			Hash.Update(Bytes.GetData(), Bytes.Num());
		};
		const auto Value = [&Hash](const auto& Item)
		{
			Hash.Update(&Item, sizeof(Item));
		};
		// Field by field: an identity's bytes after its kind are padding.
		const auto Id = [&Hash](const FDreamCityId& Item)
		{
			Hash.Update(&Item.Value, sizeof(Item.Value));
			Hash.Update(&Item.Kind, sizeof(Item.Kind));
		};
		const auto Ring = [&Hash, &Value](const TArray<FVector2D>& Points)
		{
			Value(Points.Num());
			Hash.Update(Points.GetData(), Points.Num() * sizeof(FVector2D));
		};
		const auto SubEdgeId = [this](const int32 Index)
		{
			return Network.SubEdges.IsValidIndex(Index) ? Network.SubEdges[Index].Id : FDreamCityId();
		};
		const auto NodeId = [this](const int32 Index)
		{
			return Network.Nodes.IsValidIndex(Index) ? Network.Nodes[Index].Id : FDreamCityId();
		};

		FDreamCityBlock Plain = Block;
		for (FDreamCityBlockSide& Side : Plain.Sides)
		{
			Id(SubEdgeId(Side.SubEdge));
			Side.SubEdge = INDEX_NONE;
		}
		for (const int32 Spike : Plain.Spikes)
		{
			Id(SubEdgeId(Spike));
		}
		Plain.Spikes.Reset();
		Struct(FDreamCityBlock::StaticStruct(), &Plain);
		FDreamCityLotRules PlainRules = Rules;
		Struct(FDreamCityLotRules::StaticStruct(), &PlainRules);
		Value(Rules.KeepOut.Num());
		for (const TArray<FVector2D>& Kept : Rules.KeepOut)
		{
			Ring(Kept);
		}
		Value(Rules.OpenGround.Num());
		for (const FDreamCityOpenGround& Ground : Rules.OpenGround)
		{
			Value(Ground.Kind);
			Ring(Ground.Ring);
		}
		// By identity, not in the order the map happens to hold them.
		TArray<TPair<FDreamCityId, EDreamCityOpenKind>> Across;
		for (const TPair<FDreamCityId, EDreamCityOpenKind>& Entry : Rules.OpenAcross)
		{
			Across.Add(Entry);
		}
		Across.Sort([](const TPair<FDreamCityId, EDreamCityOpenKind>& A, const TPair<FDreamCityId, EDreamCityOpenKind>& B) { return A.Key < B.Key; });
		Value(Across.Num());
		for (const TPair<FDreamCityId, EDreamCityOpenKind>& Entry : Across)
		{
			Id(Entry.Key);
			Value(Entry.Value);
		}
		for (const TArray<FPolygon>* Corridors : { &Overpasses, &Throughs })
		{
			Value(Corridors->Num());
			for (const FPolygon& Corridor : *Corridors)
			{
				Ring(Corridor.GetOuter().GetVertices());
				Value(Corridor.GetHoles().Num());
			}
		}
		Value(SeedRoot);
		Value(bRecord);
		Value(Shaped != nullptr);

		for (const TArray<FStreet>* Gathered : { &Streets, &Spikes })
		{
			Value(Gathered->Num());
			for (const FStreet& Street : *Gathered)
			{
				Id(Street.ParentId);
				Id(Street.SubEdgeId);
				Value(Street.Radius);
				Value(Street.Tolerance);
				Value(Street.bFrontage);
				Value(Street.bWall);
				Value(Street.bWater);
				Value(Street.bCorridor);
				Ring(Street.Points);
				Value(Street.Lines.Num());
				for (const TArray<FVector2D>& Line : Street.Lines)
				{
					Ring(Line);
				}
				const FDreamCitySubEdge& Edge = Network.SubEdges[Street.SubEdge];
				Id(NodeId(Edge.StartNode));
				Id(NodeId(Edge.EndNode));
				Value(SpikeNodes.Contains(Edge.StartNode));
				Value(SpikeNodes.Contains(Edge.EndNode));
				if (Shaped && Shaped->Roads.IsValidIndex(Street.SubEdge))
				{
					for (const TArray<FVector2D>& Surface : Shaped->RoadSurface(Street.SubEdge))
					{
						Ring(Surface);
					}
					for (const int32 Node : { Edge.StartNode, Edge.EndNode })
					{
						for (const TArray<FVector2D>& Surface : Shaped->NodeSurface(Node))
						{
							Ring(Surface);
						}
					}
				}
				Value(Hashes.SubEdges[Street.SubEdge]);
				if (Network.ParentEdges.IsValidIndex(Street.Parent))
				{
					Value(Hashes.Parents[Street.Parent]);
				}
			}
		}
		return Hash.Finalize().Hash;
	}

	void FBlockCutter::Cut(FDreamCityLotsResult& Result)
	{
		GatherStreets();

		// The buildable land: the block less every road surface reaching into it.
		for (const FDreamCityArea& Area : Block.Shape)
		{
			Land.Add(DreamCityGeometry::ToPolygon(Area));
		}
		TArray<FPolygon> Surfaces;
		for (const FStreet& Street : Streets)
		{
			if (Street.bFrontage)
			{
				Surfaces.Append(SurfaceOf(Street));
			}
		}
		// And less the land landmarks keep, cut to the block's frame.
		if (!Rules.OpenGround.IsEmpty() || !Rules.KeepOut.IsEmpty())
		{
			const FPolygon FrameBox = DreamCityGeometry::RingPolygon({ Frame.Min, FVector2D(Frame.Max.X, Frame.Min.Y), Frame.Max, FVector2D(Frame.Min.X, Frame.Max.Y) });
			for (const FDreamCityOpenGround& Ground : Rules.OpenGround)
			{
				KeptOut.Append(DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Ground.Ring) }, { FrameBox }));
			}
			for (const TArray<FVector2D>& Ring : Rules.KeepOut)
			{
				KeptOut.Append(DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Ring) }, { FrameBox }));
			}
			Surfaces.Append(KeptOut);
		}
		const TArray<FPolygon> Buildable = DreamCityGeometry::Difference(Land, Surfaces);
		TArray<FPolygon> Available = Buildable;

		if (Rules.bWhole)
		{
			// Reserved whole: each part of the buildable land is one lot, named by the smallest street it faces.
			for (const FPolygon& Piece : Buildable)
			{
				for (const FPolygon& Part : WithoutHoles(Piece))
				{
					// Hairlines the booleans leave between the streets are not land.
					if (DreamCityGeometry::PolygonArea(Part) < ScrapMinArea)
					{
						continue;
					}
					FWorkLot& Lot = Lots.AddDefaulted_GetRef();
					Lot.Ring = OuterRing(Part);
					const TArray<FVector2D> Edges = Outline(Lot.Ring);
					for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
					{
						const int32 Street = StreetAlong(Edges[Edge], Edges[(Edge + 1) % Edges.Num()], Streets);
						if (Street != INDEX_NONE && Streets[Street].bFrontage
							&& (Lot.SlotParent == INDEX_NONE || Network.ParentEdges[Streets[Street].Parent].Id < Network.ParentEdges[Lot.SlotParent].Id))
						{
							Lot.SlotParent = Streets[Street].Parent;
						}
					}
					Lot.bInner = Lot.SlotParent == INDEX_NONE;
				}
			}
			AssignIdentities(Result);
			Carve();
			PassThrough(Result);
			BuildMesh();
			AbsorbLeftovers();
			FinishMesh();
			FindGaps();
			Classify(Result);
			KeepOpenLand(Result);
			KeepBlockLand(Result);
			return;
		}

		CutFrontages(Buildable, Available);

		// What no frontage reached, if big enough: inner lots, a courtyard, or the lots around it grown into it. Beside land
		// kept out -- a landmark, a building drawn by hand -- not its arms too thin to build on, the strip left between the
		// building's front and the street, the ground round it: they stay open, else the lot would wrap round the building.
		TArray<FPolygon> Inner;
		FBox2D KeptBounds(ForceInit);
		for (const FPolygon& Each : KeptOut)
		{
			KeptBounds += DreamCityGeometry::PolygonBounds(Each);
		}
		for (const FPolygon& Piece : Available)
		{
			for (const FPolygon& Part : WithoutHoles(Piece))
			{
				const bool bBesideKept = KeptBounds.bIsValid && KeptBounds.Intersect(DreamCityGeometry::PolygonBounds(Part).ExpandBy(BesideKept))
					&& !DreamCityGeometry::Intersection(DreamCityGeometry::Offset({ Part }, BesideKept), KeptOut).IsEmpty();
				for (const FPolygon& Kept : bBesideKept ? WithoutArms(Part, Rules.MinWidth) : TArray<FPolygon>{ Part })
				{
					if (DreamCityGeometry::PolygonArea(Kept) >= Rules.MinArea)
					{
						Inner.Add(Kept);
					}
				}
			}
		}
		if (Rules.Inner == EDreamCityInnerLand::Lots)
		{
			for (const FPolygon& Part : Inner)
			{
				FWorkLot& Lot = Lots.AddDefaulted_GetRef();
				Lot.Ring = OuterRing(Part);
				Lot.bInner = true;
			}
		}
		else if (Rules.Inner == EDreamCityInnerLand::Merge)
		{
			AbsorbScraps(Inner);
		}
		SplitLarge();
		AddFlags();

		AssignIdentities(Result);
		Carve();
		// The lots a way passes through, cut into the pieces of their buildings beside it and under it.
		PassThrough(Result);
		// From here on the lots, and the land among them no lot holds, are one mesh: what moves a boundary moves it for both
		// sides. The scraps too small to be lots join the lot they share the most boundary with, so no sliver of open ground
		// is left between lots and streets.
		BuildMesh();
		AbsorbLeftovers();
		Mesh.Clean(MatchTolerance, StraightDeviation);
		// Lots too thin to build on, notches and steps, spikes: tidied once every lot is cut and carved.
		Tidy();
		FinishMesh();
		// What is left open between the lots too small or too narrow for anything but a gap, which the buildings either side
		// build their own walls along.
		FindGaps();
		Classify(Result);
		KeepOpenLand(Result);
		KeepBlockLand(Result);
	}
}

void FDreamCityLotCache::BeginBuild()
{
	++Build;
	Kept = 0;
	Cut = 0;
}

void FDreamCityLotCache::EndBuild()
{
	for (auto It = Blocks.CreateIterator(); It; ++It)
	{
		if (It.Value().Build != Build)
		{
			It.RemoveCurrent();
		}
	}
}

namespace DreamCity
{
	FName OpenTag(const EDreamCityOpenKind Kind)
	{
		return Kind == EDreamCityOpenKind::Park ? LotEdgeTags::Park : LotEdgeTags::Plaza;
	}

	FDreamCityLotsResult SubdivideBlocks(const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityBlock> Blocks, const FDreamCityLotRules& Rules,
		const uint64 SeedRoot, const bool bRecordRecipes, const FDreamCityStreets* Streets)
	{
		TArray<FDreamCityLotRules> Each;
		Each.Init(Rules, Blocks.Num());
		return SubdivideBlocks(Network, Blocks, Each, SeedRoot, bRecordRecipes, Streets);
	}

	FDreamCityLotsResult SubdivideBlocks(const FDreamCityNetwork& Network, const TConstArrayView<FDreamCityBlock> Blocks, const TConstArrayView<FDreamCityLotRules> RulesPerBlock,
		const uint64 SeedRoot, const bool bRecordRecipes, const FDreamCityStreets* Streets, FDreamCityLotCache* Cache)
	{
		FDreamCityLotsResult Result;
		if (RulesPerBlock.IsEmpty())
		{
			return Result;
		}
		// A block's cutter reads the network and the streets and writes only that block's lots, so the blocks are cut side by
		// side and gathered in their order: what one after another would have made. A block the cache holds as it is now is
		// taken from it, which costs a good deal less than cutting one, so the threads take blocks as they finish them rather
		// than each a share of equal size.
		TArray<FDreamCityLotsResult> Cut;
		Cut.SetNum(Blocks.Num());
		TArray<uint64> Fingerprints;
		Fingerprints.Init(0, Blocks.Num());
		TArray<bool> Kept;
		Kept.Init(false, Blocks.Num());
		const DreamCityLotsPrivate::FNetworkHashes Hashes = Cache ? DreamCityLotsPrivate::FNetworkHashes(Network) : DreamCityLotsPrivate::FNetworkHashes();
		ParallelFor(Blocks.Num(), [&Network, &Blocks, &RulesPerBlock, SeedRoot, bRecordRecipes, Streets, Cache, &Hashes, &Cut, &Fingerprints, &Kept](const int32 Index)
		{
			const FDreamCityLotRules& Rules = RulesPerBlock[FMath::Min(Index, RulesPerBlock.Num() - 1)];
			DreamCityLotsPrivate::FBlockCutter Cutter(Network, Blocks[Index], Rules, SeedRoot, bRecordRecipes, Streets);
			if (Cache)
			{
				Cutter.GatherStreets();
				Fingerprints[Index] = Cutter.Fingerprint(Hashes);
				if (const FDreamCityLotCache::FEntry* Found = Cache->Blocks.Find(Fingerprints[Index]))
				{
					Cut[Index] = Found->Result;
					Kept[Index] = true;
					return;
				}
			}
			Cutter.Cut(Cut[Index]);
		}, EParallelForFlags::Unbalanced);
		for (int32 Index = 0; Cache && Index < Cut.Num(); ++Index)
		{
			FDreamCityLotCache::FEntry& Entry = Cache->Blocks.FindOrAdd(Fingerprints[Index]);
			if (!Kept[Index])
			{
				Entry.Result = Cut[Index];
			}
			Entry.Build = Cache->Build;
			++(Kept[Index] ? Cache->Kept : Cache->Cut);
		}
		for (int32 Index = 0; Index < Cut.Num(); ++Index)
		{
			FDreamCityLotsResult& Block = Cut[Index];
			// A block whose roads have sidewalks stands a kerb above them, its lots with it.
			const double Kerb = Streets ? Streets->BlockKerb(Blocks[Index]) : 0.0;
			for (FDreamCityLot& Lot : Block.Lots)
			{
				Lot.BaseZ += Kerb;
			}
			Result.Lots.Append(MoveTemp(Block.Lots));
			Result.OpenLand.Append(MoveTemp(Block.OpenLand));
			Result.BlockLand.Append(MoveTemp(Block.BlockLand));
			Result.Diagnostics.Append(MoveTemp(Block.Diagnostics));
			Result.Identities.Append(MoveTemp(Block.Identities));
		}
		Result.Lots.Sort([](const FDreamCityLot& A, const FDreamCityLot& B) { return A.Id < B.Id; });
		return Result;
	}

	void ResolvePartyTops(TArray<FDreamCityLot>& Lots)
	{
		const auto LotOf = [&Lots](const FDreamCityId& Id) -> const FDreamCityLot*
		{
			const int32 Index = Algo::LowerBound(Lots, Id, [](const FDreamCityLot& Lot, const FDreamCityId& Value) { return Lot.Id < Value; });
			return Lots.IsValidIndex(Index) && Lots[Index].Id == Id ? &Lots[Index] : nullptr;
		};
		for (FDreamCityLot& Lot : Lots)
		{
			for (FDreamCityLotEdge& Edge : Lot.Edges)
			{
				if (Edge.Category != EDreamCityEdgeCategory::Party)
				{
					continue;
				}
				Edge.PartyBottom = 0;
				Edge.PartyTop = 0;
				const FDreamCityLot* Other = LotOf(Edge.Neighbor);
				const double* Mine = Lot.Values.Find(LotValues::Height);
				const double* Theirs = Other ? Other->Values.Find(LotValues::Height) : nullptr;
				if (Mine && Theirs)
				{
					const double Bottom = FMath::Max(Lot.BaseZ, Other->BaseZ);
					const double Top = FMath::Min(Lot.BaseZ + *Mine, Other->BaseZ + *Theirs);
					if (Top > Bottom)
					{
						Edge.PartyBottom = Bottom - Lot.BaseZ;
						Edge.PartyTop = Top - Lot.BaseZ;
					}
				}
			}
		}
	}

	void WriteClearances(const FDreamCityNetwork& Network, TArray<FDreamCityLot>& Lots)
	{
		TArray<FDreamCityOverhead> Raised;
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			if (SubEdge.Layer > 0)
			{
				// Elevated sidewalks are part of the deck too; their lots need the same conservative height limit.
				FDreamCityOverhead& Over = Raised.AddDefaulted_GetRef();
				Over.Line = SubEdge.Points;
				Over.HalfWidth = FMath::Max(SubEdge.Width, 0.0) * 0.5 + FMath::Max(SubEdge.Sidewalk, 0.0);
			}
		}
		WriteClearances(Raised, Lots);
	}

	void WriteClearances(const TConstArrayView<FDreamCityOverhead> Overhead, TArray<FDreamCityLot>& Lots)
	{
		using namespace DreamCityLotsPrivate;
		for (const FDreamCityOverhead& Over : Overhead)
		{
			TArray<FVector2D> Centreline;
			FBox2D Bounds(ForceInit);
			for (const FVector& Point : Over.Line)
			{
				Centreline.Emplace(Point.X, Point.Y);
				Bounds += FVector2D(Point.X, Point.Y);
			}
			if (Centreline.Num() < 2)
			{
				continue;
			}
			const double HalfWidth = FMath::Max(Over.HalfWidth, 0.0);
			Bounds = Bounds.ExpandBy(HalfWidth);
			const TArray<FPolygon> Deck = DreamCityGeometry::Buffer(Centreline, Over.bClosed, HalfWidth);
			if (Over.bClosed)
			{
				// Walked as a polyline, the loop comes back to its start.
				const FVector2D First = Centreline[0];
				Centreline.Add(First);
			}
			TArray<FVector> Points = Over.Line;
			if (Over.bClosed)
			{
				const FVector First = Points[0];
				Points.Add(First);
			}
			for (FDreamCityLot& Lot : Lots)
			{
				const FPolygon Footprint = DreamCityGeometry::RingPolygon(Lot.Polygon);
				if (!Bounds.Intersect(DreamCityGeometry::PolygonBounds(Footprint)))
				{
					continue;
				}
				if (DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, Deck)) <= 1.0)
				{
					continue;
				}
				// The lowest point of the centreline over the lot, the lot grown by the deck's half width.
				double Lowest = TNumericLimits<double>::Max();
				for (const TArray<FVector2D>& Piece : DreamCityGeometry::ClipPolylines({ Centreline }, DreamCityGeometry::Offset({ Footprint }, HalfWidth)))
				{
					for (const FVector2D& Point : Piece)
					{
						const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Points, false);
						Lowest = FMath::Min(Lowest, DreamCityGeometry::PointAtParam(Points, false, Hit.Param()).Z);
					}
				}
				if (Lowest == TNumericLimits<double>::Max())
				{
					continue;
				}
				const double Clearance = Lowest - Lot.BaseZ;
				double& Value = Lot.Values.FindOrAdd(LotValues::Clearance, Clearance);
				Value = FMath::Min(Value, Clearance);
			}
		}
	}
}
