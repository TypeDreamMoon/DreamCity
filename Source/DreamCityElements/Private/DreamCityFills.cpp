// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFills.h"

#include "Algo/AllOf.h"
#include "Algo/Reverse.h"
#include "DreamCityBlocks.h"
#include "DreamCityGeometry.h"
#include "DreamCityRandom.h"
#include "DreamCityRoadNetwork.h"

namespace DreamCityFillsPrivate
{
	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	double SignedArea(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			Sum += Cross(Polygon[Index], Polygon[(Index + 1) % Polygon.Num()]);
		}
		return Sum * 0.5;
	}

	/** The point of the segment from A to B nearest a point. */
	FVector2D NearestOnSegment(const FVector2D& A, const FVector2D& B, const FVector2D& Point)
	{
		const FVector2D Along = B - A;
		const double Length2 = Along.SizeSquared();
		return Length2 > 0 ? A + Along * FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : A;
	}

	/** The point of a polyline nearest a point. */
	FVector2D NearestOnLine(const TArray<FVector2D>& Points, const bool bClosed, const FVector2D& Point)
	{
		FVector2D Best = Points.IsEmpty() ? Point : Points[0];
		double Nearest = TNumericLimits<double>::Max();
		const int32 Edges = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Edges; ++Index)
		{
			const FVector2D On = NearestOnSegment(Points[Index], Points[(Index + 1) % Points.Num()], Point);
			const double Distance = FVector2D::DistSquared(On, Point);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Best = On;
			}
		}
		return Best;
	}

	/**
	 * Where along the segment A..B, as 0..1, it runs nearer than Within to the segment C..D: one span or none, the distance
	 * between them changing convexly along it. Its nearest point is found by narrowing in on it, and each end of the span by
	 * halving towards where the distance is Within.
	 */
	bool NearSpan(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, const double Within, double& OutFrom, double& OutTo)
	{
		const auto DistanceAt = [&A, &B, &C, &D](const double T)
		{
			const FVector2D Point = FMath::Lerp(A, B, T);
			return FVector2D::Distance(Point, NearestOnSegment(C, D, Point));
		};
		double Low = 0.0;
		double High = 1.0;
		for (int32 Step = 0; Step < 80; ++Step)
		{
			const double First = Low + (High - Low) / 3.0;
			const double Second = High - (High - Low) / 3.0;
			if (DistanceAt(First) < DistanceAt(Second))
			{
				High = Second;
			}
			else
			{
				Low = First;
			}
		}
		const double Nearest = 0.5 * (Low + High);
		if (DistanceAt(Nearest) >= Within)
		{
			return false;
		}
		const auto EdgeOf = [&DistanceAt, Within](double Inside, double Outside)
		{
			for (int32 Step = 0; Step < 60; ++Step)
			{
				const double Middle = 0.5 * (Inside + Outside);
				if (DistanceAt(Middle) < Within)
				{
					Inside = Middle;
				}
				else
				{
					Outside = Middle;
				}
			}
			return Inside;
		};
		OutFrom = DistanceAt(0.0) < Within ? 0.0 : EdgeOf(Nearest, 0.0);
		OutTo = DistanceAt(1.0) < Within ? 1.0 : EdgeOf(Nearest, 1.0);
		return true;
	}

	/** How far along Way from From it first meets the polyline, within Reach; a negative number where it does not. */
	double RayToLine(const FVector2D& From, const FVector2D& Way, const double Reach, const TArray<FVector2D>& Points, const bool bClosed)
	{
		double Best = -1.0;
		const int32 Edges = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Edges; ++Index)
		{
			const FVector2D& C = Points[Index];
			const FVector2D Edge = Points[(Index + 1) % Points.Num()] - C;
			const double Denominator = Cross(Way, Edge);
			if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
			{
				continue;
			}
			const double T = Cross(C - From, Edge) / Denominator;
			const double S = Cross(C - From, Way) / Denominator;
			if (T >= 0.0 && T <= Reach && S >= 0.0 && S <= 1.0 && (Best < 0.0 || T < Best))
			{
				Best = T;
			}
		}
		return Best;
	}

	double DistanceToOutline(const TArray<FVector2D>& Polygon, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			const FVector2D Along = B - A;
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Best;
	}

	/**
	 * Where the line Origin + t Direction is inside the rings -- within an odd number of them -- as pairs of t. A vertex
	 * exactly on the line counts as being on its left, as if the line were moved a hair to the right, so a line through
	 * a vertex or along an edge is cut consistently. A span shorter than a centimetre is left out, and two less than a
	 * centimetre apart are one: a line grazing a corner would otherwise gain or lose a sliver as the corner moves a hair,
	 * and every span after it its place.
	 */
	TArray<TPair<double, double>> InsideSpans(TConstArrayView<TArray<FVector2D>> Rings, const FVector2D& Origin, const FVector2D& Direction)
	{
		TArray<double> Crossings;
		for (const TArray<FVector2D>& Polygon : Rings)
		{
			const int32 Num = Polygon.Num();
			for (int32 Index = 0; Index < Num; ++Index)
			{
				const FVector2D& A = Polygon[Index];
				const FVector2D& B = Polygon[(Index + 1) % Num];
				const double SideA = Cross(Direction, A - Origin);
				const double SideB = Cross(Direction, B - Origin);
				if ((SideA >= 0) == (SideB >= 0))
				{
					continue;
				}
				// The point of AB on the line, and how far along the line it is.
				const double S = SideA / (SideA - SideB);
				const FVector2D Point = A + (B - A) * S;
				Crossings.Add(FVector2D::DotProduct(Point - Origin, Direction) / Direction.SizeSquared());
			}
		}
		Crossings.Sort();
		const double Length = Direction.Size();
		const double Hair = Length > 0 ? 1.0 / Length : 0.0;
		TArray<TPair<double, double>> Spans;
		for (int32 Index = 0; Index + 1 < Crossings.Num(); Index += 2)
		{
			if (!Spans.IsEmpty() && Crossings[Index] - Spans.Last().Value < Hair)
			{
				Spans.Last().Value = Crossings[Index + 1];
			}
			else
			{
				Spans.Emplace(Crossings[Index], Crossings[Index + 1]);
			}
		}
		Spans.RemoveAll([Hair](const TPair<double, double>& Span) { return Span.Value - Span.Key < Hair; });
		return Spans;
	}

	TArray<TPair<double, double>> InsideSpans(const TArray<FVector2D>& Polygon, const FVector2D& Origin, const FVector2D& Direction)
	{
		return InsideSpans(MakeArrayView(&Polygon, 1), Origin, Direction);
	}

	double DistanceToOutline(TConstArrayView<TArray<FVector2D>> Rings, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (const TArray<FVector2D>& Ring : Rings)
		{
			Best = FMath::Min(Best, DistanceToOutline(Ring, Point));
		}
		return Best;
	}

	/** Whether a point lies within an odd number of the rings. */
	bool InsideRings(TConstArrayView<TArray<FVector2D>> Rings, const FVector2D& Point)
	{
		bool bInside = false;
		for (const TArray<FVector2D>& Ring : Rings)
		{
			bInside ^= DreamCityGeometry::PointInRing(Point, Ring);
		}
		return bInside;
	}

	/** Whether any edge of one ring crosses any edge of the other, or touches it. */
	bool RingsMeet(const TArray<FVector2D>& First, const TArray<FVector2D>& Second)
	{
		for (int32 Index = 0; Index < First.Num(); ++Index)
		{
			const FVector2D& A = First[Index];
			const FVector2D& B = First[(Index + 1) % First.Num()];
			for (int32 Other = 0; Other < Second.Num(); ++Other)
			{
				const FVector2D& C = Second[Other];
				const FVector2D& D = Second[(Other + 1) % Second.Num()];
				const double D1 = Cross(B - A, C - A);
				const double D2 = Cross(B - A, D - A);
				const double D3 = Cross(D - C, A - C);
				const double D4 = Cross(D - C, B - C);
				if (((D1 >= 0 && D2 <= 0) || (D1 <= 0 && D2 >= 0)) && ((D3 >= 0 && D4 <= 0) || (D3 <= 0 && D4 >= 0)))
				{
					return true;
				}
			}
		}
		return false;
	}

	/**
	 * Where a fill may lay its roads: the block outside its holes and its obstacles, as rings -- inside is within an odd
	 * number of them -- each edge knowing what it runs along: a road (INDEX_NONE), or obstacle k of the frame.
	 */
	struct FFillRegion
	{
		TArray<TArray<FVector2D>> Rings;
		TArray<TArray<int32>> Along;

		/** The raised roads the fill's roads pass under (FDreamCityFillFrame::Overheads). */
		TArray<FDreamCityFillOverhead> Overheads;

		/** Whether the block has no hole and no obstacle reaches into it. One that cuts into its edge leaves a single ring,
		 *  which is not the block's outline. */
		bool bPlain = true;

		/** Nothing but the block's outline: what a fill lays is what it laid before it knew of holes and obstacles. */
		bool IsPlain() const
		{
			return bPlain;
		}

		/** How far a point is from the nearest edge along a road: a street of the fill too near one would only run along it,
		 *  or cut a sliver off the block. Along an obstacle, a street along it is laid instead where the fill reaches it. */
		double ToRoads(const FVector2D& Point) const
		{
			double Best = TNumericLimits<double>::Max();
			for (int32 Ring = 0; Ring < Rings.Num(); ++Ring)
			{
				for (int32 Index = 0; Index < Rings[Ring].Num(); ++Index)
				{
					if (Along[Ring][Index] == INDEX_NONE)
					{
						Best = FMath::Min(Best, FVector2D::Distance(Point, NearestOnSegment(Rings[Ring][Index], Rings[Ring][(Index + 1) % Rings[Ring].Num()], Point)));
					}
				}
			}
			return Best;
		}

		/** How far a point is from the nearest edge along an obstacle it lies beside -- square to the edge from a point of
		 *  it -- running within 45 degrees of Direction, either way. */
		double Beside(const FVector2D& Point, const FVector2D& Direction) const
		{
			double Best = TNumericLimits<double>::Max();
			for (int32 Ring = 0; Ring < Rings.Num(); ++Ring)
			{
				for (int32 Index = 0; Index < Rings[Ring].Num(); ++Index)
				{
					const FVector2D& A = Rings[Ring][Index];
					const FVector2D& B = Rings[Ring][(Index + 1) % Rings[Ring].Num()];
					const FVector2D Edge = B - A;
					const double Along2 = Edge.SizeSquared();
					const double T = Along2 > 0 ? FVector2D::DotProduct(Point - A, Edge) / Along2 : -1.0;
					if (Along[Ring][Index] != INDEX_NONE && T > 0.0 && T < 1.0 && FMath::Abs(FVector2D::DotProduct(Edge.GetSafeNormal(), Direction.GetSafeNormal())) >= UE_DOUBLE_HALF_SQRT_2)
					{
						Best = FMath::Min(Best, FVector2D::Distance(Point, A + Edge * T));
					}
				}
			}
			return Best;
		}

		/** How far a point is from the ground kept open under a raised road it lies along -- square to a stretch of the
		 *  road's middle, which runs within 45 degrees of Direction, either way -- and 0 under it. */
		double Under(const FVector2D& Point, const FVector2D& Direction) const
		{
			double Best = TNumericLimits<double>::Max();
			for (const FDreamCityFillOverhead& Over : Overheads)
			{
				for (int32 Index = 0; Index + 1 < Over.Line.Num(); ++Index)
				{
					const FVector2D& A = Over.Line[Index];
					const FVector2D Stretch = Over.Line[Index + 1] - A;
					const double Along2 = Stretch.SizeSquared();
					const double T = Along2 > 0 ? FVector2D::DotProduct(Point - A, Stretch) / Along2 : -1.0;
					if (T >= 0.0 && T <= 1.0 && FMath::Abs(FVector2D::DotProduct(Stretch.GetSafeNormal(), Direction.GetSafeNormal())) >= UE_DOUBLE_HALF_SQRT_2)
					{
						Best = FMath::Min(Best, FMath::Max(FVector2D::Distance(Point, A + Stretch * T) - Over.HalfWidth, 0.0));
					}
				}
			}
			return Best;
		}
	};

	/** An edge of the region this near an obstacle's ring runs along it, cm. */
	constexpr double AlongObstacle = 2.0;

	/** A ring as a cut leaves it without the hairs it leaves where two edges lie on one another: points that are one, and a
	 *  spike where the ring runs out along an edge and back -- the edge of nothing, which a street along an obstacle would
	 *  run out along and back. Its other corners stay, those on a line too: one may part an edge along a road from one along
	 *  an obstacle. */
	TArray<FVector2D> WithoutHairs(const TArray<FVector2D>& Ring)
	{
		constexpr double Same = 0.001;
		TArray<FVector2D> Out;
		for (const FVector2D& Point : Ring)
		{
			if (Out.IsEmpty() || FVector2D::Distance(Out.Last(), Point) > Same)
			{
				Out.Add(Point);
			}
		}
		while (Out.Num() > 1 && FVector2D::Distance(Out[0], Out.Last()) <= Same)
		{
			Out.Pop();
		}
		return Out.Num() > 3 ? DreamCityGeometry::RemoveCracks(Out, 0.1) : Out;
	}

	FFillRegion RegionOf(const FDreamCityFillFrame& Frame)
	{
		FFillRegion Region;
		Region.Overheads = Frame.Overheads;
		Region.Rings.Add(Frame.Polygon);
		for (const TArray<FVector2D>& Hole : Frame.Holes)
		{
			if (Hole.Num() >= 3)
			{
				Region.Rings.Add(Hole);
			}
		}
		// The obstacles that reach into the block at all.
		const FBox2D Bounds(Frame.Polygon);
		TArray<int32> Within;
		for (int32 Index = 0; Index < Frame.Obstacles.Num(); ++Index)
		{
			const TArray<FVector2D>& Ring = Frame.Obstacles[Index].Ring;
			if (Ring.Num() < 3 || !FBox2D(Ring).Intersect(Bounds))
			{
				continue;
			}
			bool bReaches = InsideRings(Region.Rings, Ring[0]) || DreamCityGeometry::PointInRing(Frame.Polygon[0], Ring);
			for (int32 Other = 0; Other < Region.Rings.Num() && !bReaches; ++Other)
			{
				bReaches = RingsMeet(Ring, Region.Rings[Other]);
			}
			if (bReaches)
			{
				Within.Add(Index);
			}
		}
		Region.bPlain = Region.Rings.Num() == 1 && Within.IsEmpty();
		if (Within.IsEmpty())
		{
			for (const TArray<FVector2D>& Ring : Region.Rings)
			{
				Region.Along.Emplace_GetRef().Init(INDEX_NONE, Ring.Num());
			}
			return Region;
		}
		// The block cut by them; and a gap left between them and the block's roads too narrow for a road to run along either
		// kept clear with them -- what an opening of the block by the room a road needs takes away, where it touches one.
		TArray<DreamCityGeometry::FPolygon> Clips;
		for (const int32 Obstacle : Within)
		{
			Clips.Add(DreamCityGeometry::RingPolygon(Frame.Obstacles[Obstacle].Ring));
		}
		for (int32 Hole = 1; Hole < Region.Rings.Num(); ++Hole)
		{
			Clips.Add(DreamCityGeometry::RingPolygon(Region.Rings[Hole]));
		}
		TArray<DreamCityGeometry::FPolygon> Open = DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Frame.Polygon) }, Clips);
		if (Frame.Room > 0 && !Open.IsEmpty())
		{
			const TArray<DreamCityGeometry::FPolygon> Opened = DreamCityGeometry::Offset(DreamCityGeometry::Offset(Open, -0.5 * Frame.Room), 0.5 * Frame.Room);
			TArray<DreamCityGeometry::FPolygon> Gaps;
			for (const DreamCityGeometry::FPolygon& Gap : DreamCityGeometry::Difference(Open, Opened))
			{
				const TArray<FVector2D>& Outline = Gap.GetOuter().GetVertices();
				const bool bTouches = Within.ContainsByPredicate([&Frame, &Outline](const int32 Obstacle)
				{
					return Outline.ContainsByPredicate([&Frame, Obstacle](const FVector2D& Point) { return DistanceToOutline(Frame.Obstacles[Obstacle].Ring, Point) < AlongObstacle; });
				});
				if (bTouches)
				{
					Gaps.Add(Gap);
				}
			}
			if (!Gaps.IsEmpty())
			{
				Open = DreamCityGeometry::Difference(Open, Gaps);
			}
		}
		Region.Rings.Reset();
		for (const DreamCityGeometry::FPolygon& Piece : Open)
		{
			if (FMath::Abs(DreamCityGeometry::PolygonArea(Piece)) < 1.0)
			{
				continue;
			}
			Region.Rings.Add(Piece.GetOuter().GetVertices());
			for (const UE::Geometry::FPolygon2d& Hole : Piece.GetHoles())
			{
				Region.Rings.Add(Hole.GetVertices());
			}
		}
		// The booleans snap every point to a grid: a corner of the block, a hole or an obstacle is put back where it was
		// given, so what lies away from the obstacles is laid as it was without them.
		TArray<const TArray<FVector2D>*> Given = { &Frame.Polygon };
		for (const TArray<FVector2D>& Hole : Frame.Holes)
		{
			Given.Add(&Hole);
		}
		for (const int32 Obstacle : Within)
		{
			Given.Add(&Frame.Obstacles[Obstacle].Ring);
		}
		for (TArray<FVector2D>& Ring : Region.Rings)
		{
			for (FVector2D& Point : Ring)
			{
				for (const TArray<FVector2D>* Corners : Given)
				{
					const FVector2D* Corner = Corners->FindByPredicate([&Point](const FVector2D& Each) { return FVector2D::DistSquared(Each, Point) < AlongObstacle * AlongObstacle; });
					if (Corner)
					{
						Point = *Corner;
						break;
					}
				}
			}
			// A ring the cut left whole -- every corner of one given, and any other point only on its edges -- is the one
			// given, as given: its edges are crossed as they were. Any other is the cut's, without its hairs.
			bool bGiven = false;
			for (const TArray<FVector2D>* Corners : Given)
			{
				const bool bWhole = !Corners->ContainsByPredicate([&Ring](const FVector2D& Corner) { return !Ring.Contains(Corner); })
					&& !Ring.ContainsByPredicate([Corners](const FVector2D& Point) { return !Corners->Contains(Point) && DistanceToOutline(*Corners, Point) >= AlongObstacle; });
				if (bWhole)
				{
					Ring = *Corners;
					bGiven = true;
					break;
				}
			}
			if (!bGiven)
			{
				Ring = WithoutHairs(Ring);
			}
		}
		// An edge lying along the block's roads runs along a road -- where an obstacle lies on a road too, whichever of the two
		// the cut kept the edge of, and across a corner of the road's outline as well; any other runs along the obstacle
		// nearest it, the edges of a closed gap too.
		TArray<TArray<FVector2D>> Roads = { Frame.Polygon };
		Roads.Append(Frame.Holes);
		for (const TArray<FVector2D>& Ring : Region.Rings)
		{
			TArray<int32>& Labels = Region.Along.AddDefaulted_GetRef();
			for (int32 Index = 0; Index < Ring.Num(); ++Index)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
				bool bOnRoad = false;
				for (const TArray<FVector2D>& Road : Roads)
				{
					bOnRoad = bOnRoad || Algo::AllOf(TArray<double>{ 0.0, 0.25, 0.5, 0.75, 1.0 }, [&Road, &A, &B](const double T)
					{
						return DistanceToOutline(Road, FMath::Lerp(A, B, T)) < AlongObstacle;
					});
				}
				int32 Nearest = INDEX_NONE;
				double Best = TNumericLimits<double>::Max();
				for (const int32 Obstacle : Within)
				{
					const double Distance = DistanceToOutline(Frame.Obstacles[Obstacle].Ring, (A + B) * 0.5);
					if (!bOnRoad && Distance < Best)
					{
						Best = Distance;
						Nearest = Obstacle;
					}
				}
				Labels.Add(Nearest);
			}
		}
		return Region;
	}

	/**
	 * The room a road of a fill that draws the borders of cells needs beside the block's own (Frame.Room), kept clear of the
	 * cells' corners: no border runs to a corner of three cells within it -- there the border that would run on to the road
	 * is short, and left out, or meets it in a bend, and two roads lie on each other. A border ending at such a corner is
	 * carried on, the way it runs, to the block's road; one wholly within that room is left out. Any other border is laid as
	 * it is drawn, to the bit: one that crosses the room to the road keeps where it meets it.
	 */
	struct FBorderRoom
	{
		bool bOn = false;
		const FDreamCityFillFrame* Frame = nullptr;
		const FFillRegion* Region = nullptr;

		/** The block's roads, round it and round its holes. */
		TArray<TArray<FVector2D>> Roads;

		/** The block drawn in by the room, as rings. */
		TArray<TArray<FVector2D>> Inner;

		/** A border brought on to the road, either way, that would meet it more nearly along it than 30 degrees would run beside
		 *  it within the room, and is left out. */
		bool bLeaveGlancing = false;

		/** A border brought on to the road within the room of a corner of the block -- a junction there already -- meets it that
		 *  far from the corner along the road instead: a few metres beside it the two junctions would lie on each other, and
		 *  at it the border would join a junction of the block's own roads, two arterials' crossing as like as not. */
		bool bOffCorners = false;

		/** A border as it is laid that runs no metre outside the room -- a chord across a corner of the block, from road to
		 *  road -- is left out, wherever its ends are. */
		bool bLeaveChords = false;

		/** Whether a border from A to B runs a metre or more outside the room. */
		bool OutOfRoom(const FVector2D& A, const FVector2D& B) const
		{
			const double Length = FVector2D::Distance(A, B);
			double Out = 0.0;
			for (const TPair<double, double>& Span : InsideSpans(Inner, A, B - A))
			{
				Out += FMath::Max(FMath::Min(Span.Value, 1.0) - FMath::Max(Span.Key, 0.0), 0.0) * Length;
			}
			return Out >= 100.0;
		}

		/** Where a border brought on to the road at a point meets it: as far from the block's nearest corner as the room, along
		 *  the road, where that corner lies nearer; else there. */
		FVector2D Meeting(const FVector2D& Point) const
		{
			if (!bOffCorners)
			{
				return Point;
			}
			const FVector2D* Corner = nullptr;
			double Nearest = Frame->Room;
			for (const TArray<FVector2D>& Road : Roads)
			{
				for (const FVector2D& Each : Road)
				{
					const double Distance = FVector2D::Distance(Each, Point);
					if (Distance < Nearest)
					{
						Nearest = Distance;
						Corner = &Each;
					}
				}
			}
			if (!Corner || Nearest <= 1.0)
			{
				return Point;
			}
			FVector2D Unused;
			return NearestRoad(*Corner + (Point - *Corner).GetSafeNormal() * Frame->Room, Unused);
		}

		/** The point of the block's roads nearest a point, and the way the road runs there. */
		FVector2D NearestRoad(const FVector2D& Point, FVector2D& OutWay) const
		{
			FVector2D Best = Point;
			OutWay = FVector2D::ZeroVector;
			double Nearest = TNumericLimits<double>::Max();
			for (const TArray<FVector2D>& Road : Roads)
			{
				for (int32 Index = 0; Index < Road.Num(); ++Index)
				{
					const FVector2D& A = Road[Index];
					const FVector2D& B = Road[(Index + 1) % Road.Num()];
					const FVector2D On = NearestOnSegment(A, B, Point);
					const double Distance = FVector2D::DistSquared(On, Point);
					if (Distance < Nearest)
					{
						Nearest = Distance;
						Best = On;
						OutWay = (B - A).GetSafeNormal();
					}
				}
			}
			return Best;
		}

		/** A border brought on to the road, from Far to On, meets it more nearly along it than 30 degrees: it would run beside
		 *  it within the room. */
		static bool Glances(const FVector2D& Far, const FVector2D& On, const FVector2D& RoadWay)
		{
			return FMath::Abs(FVector2D::DotProduct((On - Far).GetSafeNormal(), RoadWay)) > UE_DOUBLE_HALF_SQRT_3;
		}

		/** A corner within the room, not on the region's outline -- which a border crossing the room to a road ends on. */
		bool InRoom(const FVector2D& Point) const
		{
			return DistanceToOutline(Region->Rings, Point) > 1.0 && DistanceToOutline(Roads, Point) < Frame->Room;
		}

		/** From a corner, on the way a border runs, to where the block ends. */
		FVector2D CarriedOn(const FVector2D& From, const FVector2D& Way) const
		{
			for (const TPair<double, double>& Span : InsideSpans(Region->Rings, From, Way))
			{
				if (Span.Key <= 1.0 && Span.Value > 1.0)
				{
					return From + Way * Span.Value;
				}
			}
			return From;
		}

		/**
		 * The border drawn from Drawn0 to Drawn1 as it is laid; false where it is left out. An end at a corner within the room
		 * is carried on the way the border runs to the road; told to (bLeaveGlancing), one that would meet the road more nearly
		 * along it than 30 degrees would run beside it within the room, and is left out.
		 */
		bool Lay(const FVector2D& Drawn0, const FVector2D& Drawn1, FVector2D& OutStart, FVector2D& OutEnd) const
		{
			OutStart = Drawn0;
			OutEnd = Drawn1;
			const bool bStartInRoom = bOn && InRoom(Drawn0);
			const bool bEndInRoom = bOn && InRoom(Drawn1);
			if (!bStartInRoom && !bEndInRoom)
			{
				const bool bChord = bOn && bLeaveChords && DistanceToOutline(Region->Rings, Drawn0) <= 1.0 && DistanceToOutline(Region->Rings, Drawn1) <= 1.0;
				return !bChord || OutOfRoom(Drawn0, Drawn1);
			}
			const bool bOutOfRoom = InsideSpans(Inner, Drawn0, Drawn1 - Drawn0).ContainsByPredicate([](const TPair<double, double>& Span)
			{
				return FMath::Min(Span.Value, 1.0) > FMath::Max(Span.Key, 0.0);
			});
			if (!bOutOfRoom)
			{
				return false;
			}
			const FVector2D Way = (Drawn1 - Drawn0).GetSafeNormal();
			OutStart = bStartInRoom ? Meeting(CarriedOn(Drawn0, -Way)) : Drawn0;
			OutEnd = bEndInRoom ? Meeting(CarriedOn(Drawn1, Way)) : Drawn1;
			if (!bLeaveGlancing && !bLeaveChords)
			{
				return true;
			}
			// The way the road runs where each end now meets it.
			FVector2D StartRoad;
			FVector2D EndRoad;
			NearestRoad(OutStart, StartRoad);
			NearestRoad(OutEnd, EndRoad);
			const bool bGlances = bLeaveGlancing && ((bStartInRoom && Glances(OutEnd, OutStart, StartRoad)) || (bEndInRoom && Glances(OutStart, OutEnd, EndRoad)));
			return !bGlances && !(bLeaveChords && !OutOfRoom(OutStart, OutEnd));
		}
	};

	/** The room a fill drawing borders keeps by the block's roads, where it keeps it and the frame has any. */
	FBorderRoom BorderRoomOf(const FDreamCityFillFrame& Frame, const FFillRegion& Region, const bool bKeep)
	{
		FBorderRoom Room;
		Room.bOn = bKeep && Frame.Room > 0;
		Room.Frame = &Frame;
		Room.Region = &Region;
		Room.Roads = { Frame.Polygon };
		Room.Roads.Append(Frame.Holes);
		if (!Room.bOn)
		{
			return Room;
		}
		TArray<DreamCityGeometry::FPolygon> Holes;
		for (const TArray<FVector2D>& Hole : Frame.Holes)
		{
			if (Hole.Num() >= 3)
			{
				Holes.Add(DreamCityGeometry::RingPolygon(Hole));
			}
		}
		for (const DreamCityGeometry::FPolygon& Piece : DreamCityGeometry::Offset(DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Frame.Polygon) }, Holes), -Frame.Room))
		{
			Room.Inner.Add(Piece.GetOuter().GetVertices());
			for (const UE::Geometry::FPolygon2d& Hole : Piece.GetHoles())
			{
				Room.Inner.Add(Hole.GetVertices());
			}
		}
		return Room;
	}

	/** A convex polygon, counter-clockwise, whose every edge remembers which site's bisector made it. */
	struct FLabelledConvex
	{
		TArray<FVector2D> Points;
		TArray<int32> Labels; // Labels[i]: the edge from Points[i] to the next; INDEX_NONE for the starting square
	};

	/** Keeps the part of the polygon where (P - Middle) . Normal <= 0; the new edge is labelled Label. */
	FLabelledConvex ClipConvex(const FLabelledConvex& Shape, const FVector2D& Middle, const FVector2D& Normal, const int32 Label)
	{
		FLabelledConvex Out;
		const int32 Num = Shape.Points.Num();
		for (int32 Index = 0; Index < Num; ++Index)
		{
			const FVector2D& P = Shape.Points[Index];
			const FVector2D& Q = Shape.Points[(Index + 1) % Num];
			const double FP = FVector2D::DotProduct(P - Middle, Normal);
			const double FQ = FVector2D::DotProduct(Q - Middle, Normal);
			const bool bInP = FP <= 0;
			const bool bInQ = FQ <= 0;
			if (bInP)
			{
				Out.Points.Add(P);
				Out.Labels.Add(Shape.Labels[Index]);
			}
			if (bInP != bInQ)
			{
				const FVector2D Crossing = P + (Q - P) * (FP / (FP - FQ));
				Out.Points.Add(Crossing);
				// Leaving: the clip edge follows. Entering: the rest of this edge follows.
				Out.Labels.Add(bInP ? Label : Shape.Labels[Index]);
			}
		}
		return Out;
	}

	/** The subject polygon cut down to a convex counter-clockwise one, edge by edge. */
	TArray<FVector2D> ClipToConvex(TArray<FVector2D> Subject, const TArray<FVector2D>& Convex)
	{
		for (int32 Edge = 0; Edge < Convex.Num() && !Subject.IsEmpty(); ++Edge)
		{
			const FVector2D& A = Convex[Edge];
			const FVector2D& B = Convex[(Edge + 1) % Convex.Num()];
			const FVector2D Along = B - A;
			TArray<FVector2D> Kept;
			for (int32 Index = 0; Index < Subject.Num(); ++Index)
			{
				const FVector2D& P = Subject[Index];
				const FVector2D& Q = Subject[(Index + 1) % Subject.Num()];
				const double SP = Cross(Along, P - A);
				const double SQ = Cross(Along, Q - A);
				if (SP >= 0)
				{
					Kept.Add(P);
				}
				if ((SP >= 0) != (SQ >= 0))
				{
					Kept.Add(P + (Q - P) * (SP / (SP - SQ)));
				}
			}
			Subject = MoveTemp(Kept);
		}
		return Subject;
	}

	struct FPiece
	{
		int32 Axis = 0;
		int64 Line = 0;
		FDreamCityId LineId;

		/** Whether it starts at one of the block's holes. One that does is named by the streets crossing it (FillGrid), not
		 *  by where it lies along its line, which a hole grown or shrunk changes: the cell between the streets across it that
		 *  its middle lies in, and how many of its line's pieces from a hole have their middle there before it, name one no
		 *  street crosses. */
		bool bFromHole = false;
		int64 MiddleCell = 0;
		int32 MiddleOrdinal = 0;

		/** Any other: how many of its line's pieces not from a hole lie before it, as many as lie before it with no hole. */
		int32 Ordinal = 0;
		FVector2D Start = FVector2D::ZeroVector;
		FVector2D End = FVector2D::ZeroVector;
		TArray<double> Breaks; // where streets of the other axis cross it, as fractions from Start

		/** At each break, the piece crossing it there and how far along that one it is; and which stretches between the
		 *  breaks are laid. */
		TArray<TPair<int32, double>> Across;
		TArray<bool> Kept;
	};

	bool SegmentCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double& OutT, double& OutU)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = Cross(R, S);
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		OutT = Cross(C - A, S) / Denominator;
		OutU = Cross(C - A, R) / Denominator;
		return OutT > 0 && OutT < 1 && OutU > 0 && OutU < 1;
	}
}


FDreamCityFillResult FillGrid(const FDreamCityFillFrame& Frame, const FDreamCityGridSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Cell.X <= 0 || Settings.Cell.Y <= 0)
	{
		return Result;
	}
	const FFillRegion Region = RegionOf(Frame);
	const FVector2D Axis = Frame.Axis.GetSafeNormal();
	const FVector2D U = Axis.GetRotated(FMath::RadiansToDegrees(Settings.Turn));
	const FVector2D V(-U.Y, U.X);

	double MinU = TNumericLimits<double>::Max();
	double MaxU = TNumericLimits<double>::Lowest();
	double MinV = MinU;
	double MaxV = MaxU;
	for (const FVector2D& Point : Frame.Polygon)
	{
		const FVector2D Local = Point - Frame.Anchor;
		MinU = FMath::Min(MinU, FVector2D::DotProduct(Local, U));
		MaxU = FMath::Max(MaxU, FVector2D::DotProduct(Local, U));
		MinV = FMath::Min(MinV, FVector2D::DotProduct(Local, V));
		MaxV = FMath::Max(MaxV, FVector2D::DotProduct(Local, V));
	}

	// Street k of an axis: its identity, and how far across from the anchor it runs, jittered.
	const auto LineIdOf = [&Frame](const int32 AxisIndex, const int64 Line)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Edge, Frame.District).Text(TEXT("grid")).Id(Frame.Face).Int(AxisIndex).Int(Line).Build();
	};
	const auto OffsetOf = [&Frame, &Settings, &LineIdOf](const int32 AxisIndex, const int64 Line)
	{
		const double Spacing = AxisIndex == 0 ? Settings.Cell.Y : Settings.Cell.X;
		FDreamCityRandom Random(DreamCity::SeedFor(Frame.Seed, LineIdOf(AxisIndex, Line)));
		return Line * Spacing + Settings.Jitter * 0.5 * Spacing * (2.0 * Random.Fraction() - 1.0);
	};
	// The cell of a street of an axis that a point At along it, from the anchor, lies in: the last street across it at or
	// before At. The streets across are where they are whatever the block's holes, so a stretch is named by them.
	const auto CellOf = [&OffsetOf, &Settings](const int32 AxisIndex, const double At)
	{
		const int32 Across = 1 - AxisIndex;
		const double Spacing = Across == 0 ? Settings.Cell.Y : Settings.Cell.X;
		int64 Cell = FMath::FloorToInt64(At / Spacing);
		while (OffsetOf(Across, Cell) > At)
		{
			--Cell;
		}
		while (OffsetOf(Across, Cell + 1) <= At)
		{
			++Cell;
		}
		return Cell;
	};

	// Whether the middle of a piece from Start to End lies within Gap of the block's roads but its holes': one that runs along
	// a road, or cuts a sliver off the block. Near a hole's road it is laid -- a round hole grazing a street that runs on far
	// past it would take the whole street, and every lot along it, as it grew -- and the stretches beside the hole are left
	// out below.
	const auto MiddleNearRoads = [&Region, &Frame](const FVector2D& Start, const FVector2D& End, const double Gap)
	{
		const FVector2D Middle = (Start + End) * 0.5;
		if (Frame.Holes.IsEmpty())
		{
			return Region.ToRoads(Middle) < Gap;
		}
		for (int32 Ring = 0; Ring < Region.Rings.Num(); ++Ring)
		{
			for (int32 Index = 0; Index < Region.Rings[Ring].Num(); ++Index)
			{
				const FVector2D& A = Region.Rings[Ring][Index];
				const FVector2D& B = Region.Rings[Ring][(Index + 1) % Region.Rings[Ring].Num()];
				if (Region.Along[Ring][Index] != INDEX_NONE || FVector2D::Distance(Middle, NearestOnSegment(A, B, Middle)) >= Gap
					|| Frame.Holes.ContainsByPredicate([&A, &B](const TArray<FVector2D>& Hole) { return DistanceToOutline(Hole, (A + B) * 0.5) < 1.0; }))
				{
					continue;
				}
				return true;
			}
		}
		return false;
	};

	// Every street's pieces where it may run: inside the block, outside its holes and obstacles. Axis 0 streets run along
	// U, k spacings across along V; axis 1 streets run along V, k spacings along U. A piece keeps its name whether or not
	// another is left out, so a sliver appearing elsewhere never renames the rest; and one from a hole is named by the streets
	// crossing it (StretchKeyOf), any other counting none from a hole, so a hole grown or shrunk renames none but what it
	// reaches.
	const auto FromHole = [&Frame](const FVector2D& Point)
	{
		return Frame.Holes.ContainsByPredicate([&Point](const TArray<FVector2D>& Hole) { return Hole.Num() >= 3 && DistanceToOutline(Hole, Point) < 1.0; });
	};
	TArray<FPiece> Pieces;
	for (int32 AxisIndex = 0; AxisIndex < 2; ++AxisIndex)
	{
		const FVector2D Along = AxisIndex == 0 ? U : V;
		const FVector2D Across = AxisIndex == 0 ? V : U;
		const double Spacing = AxisIndex == 0 ? Settings.Cell.Y : Settings.Cell.X;
		const double From = AxisIndex == 0 ? MinV : MinU;
		const double To = AxisIndex == 0 ? MaxV : MaxU;
		for (int64 Line = FMath::FloorToInt64(From / Spacing); Line <= FMath::CeilToInt64(To / Spacing); ++Line)
		{
			const FDreamCityId LineId = LineIdOf(AxisIndex, Line);
			const double Offset = OffsetOf(AxisIndex, Line);
			const FVector2D Origin = Frame.Anchor + Across * Offset;
			const TArray<TPair<double, double>> Spans = InsideSpans(Region.Rings, Origin, Along);
			TMap<int64, int32> MiddlesIn;
			int32 Ordinal = 0;
			for (int32 Span = 0; Span < Spans.Num(); ++Span)
			{
				const FVector2D Start = Origin + Along * Spans[Span].Key;
				const FVector2D End = Origin + Along * Spans[Span].Value;
				const bool bFromHole = FromHole(Start);
				const int64 MiddleCell = bFromHole ? CellOf(AxisIndex, FVector2D::DotProduct((Start + End) * 0.5 - Frame.Anchor, Along)) : 0;
				const int32 MiddleOrdinal = bFromHole ? MiddlesIn.FindOrAdd(MiddleCell)++ : 0;
				const int32 PieceOrdinal = bFromHole ? 0 : Ordinal++;
				if (FVector2D::Distance(Start, End) < UE_KINDA_SMALL_NUMBER || MiddleNearRoads(Start, End, Settings.MinGap * Spacing))
				{
					continue;
				}
				FPiece& Piece = Pieces.AddDefaulted_GetRef();
				Piece.Axis = AxisIndex;
				Piece.Line = Line;
				Piece.bFromHole = bFromHole;
				Piece.MiddleCell = MiddleCell;
				Piece.MiddleOrdinal = MiddleOrdinal;
				Piece.Ordinal = PieceOrdinal;
				Piece.LineId = LineId;
				Piece.Start = Start;
				Piece.End = End;
			}
		}
	}

	// Where the two families cross.
	TArray<TArray<TTuple<double, int32, double>>> Crossings;
	Crossings.SetNum(Pieces.Num());
	for (int32 First = 0; First < Pieces.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Pieces.Num(); ++Second)
		{
			FPiece& A = Pieces[First];
			FPiece& B = Pieces[Second];
			double T = 0;
			double S = 0;
			if (A.Axis != B.Axis && SegmentCross(A.Start, A.End, B.Start, B.End, T, S))
			{
				Crossings[First].Emplace(T, Second, S);
				Crossings[Second].Emplace(S, First, T);
			}
		}
	}
	for (int32 Index = 0; Index < Pieces.Num(); ++Index)
	{
		Crossings[Index].Sort([](const TTuple<double, int32, double>& X, const TTuple<double, int32, double>& Y) { return X.Get<0>() < Y.Get<0>(); });
		for (const TTuple<double, int32, double>& Crossing : Crossings[Index])
		{
			Pieces[Index].Breaks.Add(Crossing.Get<0>());
			Pieces[Index].Across.Emplace(Crossing.Get<1>(), Crossing.Get<2>());
		}
	}

	// Stretches between crossings; a merge leaves some out, and so does running alongside an obstacle or under a raised road,
	// or crossing a street beside one, nearer than half the spacing: the street along an obstacle is the street nearest it,
	// the ground under a raised road is open, and the land between them takes lots. And so does running along one of the
	// block's own roads within the room the two need side by side (Frame.Room): a stretch whose middle lies there, within
	// 30 degrees of the way the road runs, would lie on it -- the street along it is that road. So would one whose middle is
	// clear that runs a metre or more beside the road nearest it, nearer than that road's reach and the fill's own, within
	// 30 degrees of it: in to the road at a slant, or into a corner of the block along it. One crossing the room to the road
	// is laid as ever.
	const FBorderRoom Room = BorderRoomOf(Frame, Region, true);
	// Whether a point of a road of the fill running Way lies so beside the block's road nearest it (Frame.Streets): the
	// boundary, water, walls and ways on foot are no roads.
	const auto BesideRoad = [&Frame](const FVector2D& Point, const FVector2D& Way)
	{
		const FDreamCityFillStreet* Nearest = nullptr;
		FVector2D RoadWay = FVector2D::ZeroVector;
		double Distance = TNumericLimits<double>::Max();
		for (const FDreamCityFillStreet& Street : Frame.Streets)
		{
			for (int32 Index = 1; Index < Street.Line.Num(); ++Index)
			{
				const double To = FVector2D::Distance(Point, NearestOnSegment(Street.Line[Index - 1], Street.Line[Index], Point));
				if (To < Distance)
				{
					Distance = To;
					Nearest = &Street;
					RoadWay = (Street.Line[Index] - Street.Line[Index - 1]).GetSafeNormal();
				}
			}
		}
		return Nearest && Nearest->Reach >= 0 && Distance < Nearest->Reach + Frame.Reach && FBorderRoom::Glances(Point - Way, Point, RoadWay);
	};
	const auto StopsOf = [](const FPiece& Piece)
	{
		TArray<double> Stops = { 0.0 };
		Stops.Append(Piece.Breaks);
		Stops.Add(1.0);
		return Stops;
	};
	// A stretch's name on its line: its piece's ordinal and its own, counted from where the piece starts; or, the piece from a
	// hole, from the streets across it -- the one it starts at (that street's index, 0), at the piece's start the one it ends
	// at (the index, 1), and where none crosses the piece the cell its middle lies in (the cell, 2 + MiddleOrdinal). None of
	// those counts the stretches from the hole, so a hole grown or shrunk renames only what it reaches.
	const auto StretchKeyOf = [&Pieces](const FPiece& Piece, const int32 Stretch)
	{
		if (!Piece.bFromHole)
		{
			return TPair<int64, int32>(Piece.Ordinal, Stretch);
		}
		if (Piece.Across.IsEmpty())
		{
			return TPair<int64, int32>(Piece.MiddleCell, 2 + Piece.MiddleOrdinal);
		}
		return Stretch == 0 ? TPair<int64, int32>(Pieces[Piece.Across[0].Key].Line, 1) : TPair<int64, int32>(Pieces[Piece.Across[Stretch - 1].Key].Line, 0);
	};
	for (FPiece& Piece : Pieces)
	{
		const TArray<double> Stops = StopsOf(Piece);
		const double Spacing = Piece.Axis == 0 ? Settings.Cell.Y : Settings.Cell.X;
		const FVector2D Way = (Piece.End - Piece.Start).GetSafeNormal();
		for (int32 Stretch = 0; Stretch + 1 < Stops.Num(); ++Stretch)
		{
			const TPair<int64, int32> Key = StretchKeyOf(Piece, Stretch);
			FDreamCityRandom Random(DreamCity::SeedFor(DreamCity::SeedFor(Frame.Seed, Piece.LineId), FString::Printf(TEXT("%s%lld/%d"), Piece.bFromHole ? TEXT("hole/") : TEXT(""), Key.Key, Key.Value)));
			const auto Near = [&Region, &Piece, Spacing](const double At)
			{
				const FVector2D Point = FMath::Lerp(Piece.Start, Piece.End, At);
				return (!Region.IsPlain() && Region.Beside(Point, Piece.End - Piece.Start) < 0.5 * Spacing) || Region.Under(Point, Piece.End - Piece.Start) < 0.5 * Spacing;
			};
			const auto AlongRoad = [&Room, &Piece, &Way](const double At)
			{
				const FVector2D Point = FMath::Lerp(Piece.Start, Piece.End, At);
				if (!Room.bOn || InsideRings(Room.Inner, Point))
				{
					return false;
				}
				FVector2D RoadWay;
				Room.NearestRoad(Point, RoadWay);
				return FBorderRoom::Glances(Point - Way, Point, RoadWay);
			};
			const double Middle = (Stops[Stretch] + Stops[Stretch + 1]) * 0.5;
			bool bBeside = AlongRoad(Middle);
			// Its middle clear: how much of it lies beside a road so, each half metre of it as it lies there.
			const FVector2D From = FMath::Lerp(Piece.Start, Piece.End, Stops[Stretch]);
			const FVector2D To = FMath::Lerp(Piece.Start, Piece.End, Stops[Stretch + 1]);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / 50.0));
			int32 Beside = 0;
			for (int32 Step = 0; Room.bOn && !bBeside && Step < Steps; ++Step)
			{
				Beside += BesideRoad(FMath::Lerp(From, To, (Step + 0.5) / Steps), Way) ? 1 : 0;
			}
			bBeside = bBeside || Beside * FVector2D::Distance(From, To) / Steps >= 100.0;
			const bool bAlongside = Near(Middle) || (Stretch > 0 && Near(Stops[Stretch])) || (Stretch + 2 < Stops.Num() && Near(Stops[Stretch + 1])) || bBeside;

			Piece.Kept.Add(Random.Fraction() >= Settings.Merge && !bAlongside);
		}
	}
	// A street ends only where another runs on, or at the edge: one that ends at a crossing the street across left out on
	// both sides is left out back to the crossing before, until none does.
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (FPiece& Piece : Pieces)
		{
			for (int32 Break = 0; Break < Piece.Across.Num(); ++Break)
			{
				if (Piece.Kept[Break] == Piece.Kept[Break + 1])
				{
					continue;
				}
				const FPiece& Other = Pieces[Piece.Across[Break].Key];
				const int32 There = Other.Breaks.IndexOfByKey(Piece.Across[Break].Value);
				if (There != INDEX_NONE && !Other.Kept[There] && !Other.Kept[There + 1])
				{
					Piece.Kept[Piece.Kept[Break] ? Break : Break + 1] = false;
					bChanged = true;
				}
			}
		}
	}
	// Each run of what is laid is a road.
	for (FPiece& Piece : Pieces)
	{
		const TArray<double> Stops = StopsOf(Piece);
		const int32 Stretches = Stops.Num() - 1;
		const TArray<bool>& Kept = Piece.Kept;
		for (int32 Stretch = 0; Stretch < Stretches;)
		{
			if (!Kept[Stretch])
			{
				++Stretch;
				continue;
			}
			const int32 First = Stretch;
			while (Stretch < Stretches && Kept[Stretch])
			{
				++Stretch;
			}
			FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
			FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
			// Named by its first stretch; one starting at a hole by its last, away from it, as the hole may grow and take its
			// first stretch, and with it the name of every lot along it.
			const TPair<int64, int32> Key = StretchKeyOf(Piece, First == 0 && Piece.bFromHole ? Stretch - 1 : First);
			Builder.Text(TEXT("grid")).Id(Frame.Face).Int(Piece.Axis).Int(Piece.Line);
			if (Piece.bFromHole)
			{
				Builder.Text(TEXT("from a hole"));
			}
			Builder.Int(Key.Key).Int(Key.Value);
			Road.ParentEdge = Builder.Build();
			Road.Recipe = Builder.Recipe();
			Road.Class = Settings.Class;
			for (int32 Stop = First; Stop <= Stretch; ++Stop)
			{
				Road.Points.Add(FMath::Lerp(Piece.Start, Piece.End, Stops[Stop]));
			}
		}
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });

	// Back alleys down the middle of the cells, along their long sides: midway between streets k and k + 1 of that axis,
	// cut to the block and broken where the streets across it cross, each stretch drawn from street k's stream. A middle
	// lying along the block's edge would only cut a sliver off the lots there, and is left out.
	if (Settings.Alley > 0)
	{
		const int32 AlleyAxis = Settings.Cell.X >= Settings.Cell.Y ? 0 : 1;
		const FVector2D Along = AlleyAxis == 0 ? U : V;
		const FVector2D Across = AlleyAxis == 0 ? V : U;
		const double Spacing = AlleyAxis == 0 ? Settings.Cell.Y : Settings.Cell.X;
		const double From = AlleyAxis == 0 ? MinV : MinU;
		const double To = AlleyAxis == 0 ? MaxV : MaxU;
		for (int64 Line = FMath::FloorToInt64(From / Spacing) - 1; Line <= FMath::CeilToInt64(To / Spacing); ++Line)
		{
			const double Offset = (OffsetOf(AlleyAxis, Line) + OffsetOf(AlleyAxis, Line + 1)) * 0.5;
			const FVector2D Origin = Frame.Anchor + Across * Offset;
			const uint64 Stream = DreamCity::SeedFor(Frame.Seed, LineIdOf(AlleyAxis, Line));
			const TArray<TPair<double, double>> Spans = InsideSpans(Region.Rings, Origin, Along);
			TMap<int64, int32> MiddlesIn;
			int32 Ordinal = 0;
			for (int32 Span = 0; Span < Spans.Num(); ++Span)
			{
				const FVector2D Start = Origin + Along * Spans[Span].Key;
				const FVector2D End = Origin + Along * Spans[Span].Value;
				// Each stop, and the street across there: each stretch named as a street's is (StretchKeyOf).
				const bool bFromHole = FromHole(Start);
				const int64 MiddleCell = bFromHole ? CellOf(AlleyAxis, FVector2D::DotProduct((Start + End) * 0.5 - Frame.Anchor, Along)) : 0;
				const int32 MiddleOrdinal = bFromHole ? MiddlesIn.FindOrAdd(MiddleCell)++ : 0;
				const int32 SpanOrdinal = bFromHole ? 0 : Ordinal++;
				TArray<TPair<double, int64>> Stops = { TPair<double, int64>(0.0, 0) };
				for (const FPiece& Piece : Pieces)
				{
					double T = 0;
					double S = 0;
					if (Piece.Axis != AlleyAxis && SegmentCross(Start, End, Piece.Start, Piece.End, T, S))
					{
						Stops.Emplace(T, Piece.Line);
					}
				}
				Stops.Sort([](const TPair<double, int64>& X, const TPair<double, int64>& Y) { return X.Key < Y.Key; });
				Stops.Emplace(1.0, 0);
				for (int32 Stretch = 0; Stretch + 1 < Stops.Num(); ++Stretch)
				{
					const TPair<int64, int32> Key = !bFromHole ? TPair<int64, int32>(SpanOrdinal, Stretch)
						: Stops.Num() == 2 ? TPair<int64, int32>(MiddleCell, 2 + MiddleOrdinal)
						: Stretch == 0 ? TPair<int64, int32>(Stops[1].Value, 1) : TPair<int64, int32>(Stops[Stretch].Value, 0);
					FDreamCityRandom Random(DreamCity::SeedFor(Stream, FString::Printf(TEXT("alley/%s%lld/%d"), bFromHole ? TEXT("hole/") : TEXT(""), Key.Key, Key.Value)));
					const bool bAlley = Random.Fraction() < Settings.Alley;
					const FVector2D A = FMath::Lerp(Start, End, Stops[Stretch].Key);
					const FVector2D B = FMath::Lerp(Start, End, Stops[Stretch + 1].Key);
					if (!bAlley || FVector2D::Distance(A, B) < 2.0 * Settings.AlleyWidth
						|| Region.ToRoads((A + B) * 0.5) < 0.5 * Settings.MinGap * Spacing)
					{
						continue;
					}
					FDreamCityFillAlley& Alley = Result.Alleys.AddDefaulted_GetRef();
					Alley.Points = { A, B };
					Alley.Width = Settings.AlleyWidth;
				}
			}
		}
	}
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** A jittered hexagonal lattice over a block, a row beyond it all round, and each point's Voronoi cell. */
	struct FLattice
	{
		TArray<FIntPoint> Indices;
		TArray<FVector2D> Sites;
		TArray<uint64> Seeds;
		TArray<FLabelledConvex> Cells;
	};

	/** SeedOf gives each lattice point the seed its jitter is drawn from. */
	FLattice BuildLattice(const FDreamCityFillFrame& Frame, const double Spacing, const double Jitter, const TFunctionRef<uint64(int32 I, int32 J)> SeedOf)
	{
		FLattice Lattice;
		const FVector2D U = Frame.Axis.GetSafeNormal();
		const FVector2D V(-U.Y, U.X);
		const double Row = Spacing * UE_DOUBLE_HALF_SQRT_3;

		double MinU = TNumericLimits<double>::Max();
		double MaxU = TNumericLimits<double>::Lowest();
		double MinV = MinU;
		double MaxV = MaxU;
		for (const FVector2D& Point : Frame.Polygon)
		{
			const FVector2D Local = Point - Frame.Anchor;
			MinU = FMath::Min(MinU, FVector2D::DotProduct(Local, U));
			MaxU = FMath::Max(MaxU, FVector2D::DotProduct(Local, U));
			MinV = FMath::Min(MinV, FVector2D::DotProduct(Local, V));
			MaxV = FMath::Max(MaxV, FVector2D::DotProduct(Local, V));
		}
		for (int32 J = FMath::FloorToInt32(MinV / Row) - 1; J <= FMath::CeilToInt32(MaxV / Row) + 1; ++J)
		{
			for (int32 I = FMath::FloorToInt32(MinU / Spacing) - 2; I <= FMath::CeilToInt32(MaxU / Spacing) + 1; ++I)
			{
				const uint64 Seed = SeedOf(I, J);
				FDreamCityRandom Random(Seed);
				const double Angle = Random.Fraction() * UE_DOUBLE_TWO_PI;
				const double Radius = Jitter * 0.5 * Spacing * FMath::Sqrt(Random.Fraction());
				Lattice.Indices.Add(FIntPoint(I, J));
				Lattice.Seeds.Add(Seed);
				Lattice.Sites.Add(Frame.Anchor + U * (I * Spacing + ((J & 1) ? Spacing * 0.5 : 0.0)) + V * (J * Row)
					+ FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
		}

		// Each cell: a square well round its site, cut by the bisector with every site near enough to matter.
		Lattice.Cells.SetNum(Lattice.Sites.Num());
		for (int32 A = 0; A < Lattice.Sites.Num(); ++A)
		{
			const FVector2D& Center = Lattice.Sites[A];
			const double Half = 2.0 * Spacing;
			FLabelledConvex& Cell = Lattice.Cells[A];
			Cell.Points = { Center + FVector2D(-Half, -Half), Center + FVector2D(Half, -Half), Center + FVector2D(Half, Half), Center + FVector2D(-Half, Half) };
			Cell.Labels = { INDEX_NONE, INDEX_NONE, INDEX_NONE, INDEX_NONE };
			for (int32 B = 0; B < Lattice.Sites.Num(); ++B)
			{
				if (B != A && FVector2D::DistSquared(Center, Lattice.Sites[B]) < FMath::Square(3.0 * Spacing))
				{
					Cell = ClipConvex(Cell, (Center + Lattice.Sites[B]) * 0.5, Lattice.Sites[B] - Center, B);
				}
			}
		}
		return Lattice;
	}

	/** Lattice order: row, then column. Borders are taken once, from the earlier of their two points. */
	bool LatticeLess(const FIntPoint& A, const FIntPoint& B)
	{
		return A.Y != B.Y ? A.Y < B.Y : A.X < B.X;
	}

	/**
	 * Every border between two cells, cut to where the fill may lay its roads, as pieces numbered along it. Visit is told
	 * the two cells, the piece's number (pieces left out for being short keep theirs) and its ends.
	 */
	void ForEachBorder(const FFillRegion& Region, const FLattice& Lattice, const double MinLength,
		const TFunctionRef<void(int32 A, int32 B, int32 Piece, const FVector2D& Start, const FVector2D& End)> Visit)
	{
		for (int32 A = 0; A < Lattice.Sites.Num(); ++A)
		{
			const FLabelledConvex& Cell = Lattice.Cells[A];
			for (int32 Edge = 0; Edge < Cell.Points.Num(); ++Edge)
			{
				const int32 B = Cell.Labels[Edge];
				if (B == INDEX_NONE || !LatticeLess(Lattice.Indices[A], Lattice.Indices[B]))
				{
					continue;
				}
				const FVector2D Start = Cell.Points[Edge];
				const FVector2D End = Cell.Points[(Edge + 1) % Cell.Points.Num()];
				int32 Piece = 0;
				for (const TPair<double, double>& Span : InsideSpans(Region.Rings, Start, End - Start))
				{
					const double From = FMath::Max(Span.Key, 0.0);
					const double To = FMath::Min(Span.Value, 1.0);
					if (To <= From)
					{
						continue;
					}
					const int32 Index = Piece++;
					const FVector2D PieceStart = FMath::Lerp(Start, End, From);
					const FVector2D PieceEnd = FMath::Lerp(Start, End, To);
					if (FVector2D::Distance(PieceStart, PieceEnd) >= MinLength)
					{
						Visit(A, B, Index, PieceStart, PieceEnd);
					}
				}
			}
		}
	}
}

FDreamCityFillResult FillPatchwork(const FDreamCityFillFrame& Frame, const FDreamCityPatchworkSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Spacing <= 0)
	{
		return Result;
	}
	const auto PatchId = [&Frame](const int32 I, const int32 J)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::District, Frame.District).Text(TEXT("patch")).Id(Frame.Face).Int(I).Int(J).Build();
	};
	const FLattice Lattice = BuildLattice(Frame, Settings.Spacing, Settings.Jitter, [&Frame, &PatchId](const int32 I, const int32 J)
	{
		return DreamCity::SeedFor(Frame.Seed, PatchId(I, J));
	});

	// The patches are the cells' shares of the block.
	TArray<int32> PatchOf;
	PatchOf.Init(INDEX_NONE, Lattice.Sites.Num());
	for (int32 A = 0; A < Lattice.Sites.Num(); ++A)
	{
		TArray<FVector2D> Share = ClipToConvex(Frame.Polygon, Lattice.Cells[A].Points);
		if (Share.Num() >= 3 && SignedArea(Share) > 1.0)
		{
			PatchOf[A] = Result.Patches.Num();
			FDreamCityPatch& Patch = Result.Patches.AddDefaulted_GetRef();
			Patch.Lattice = Lattice.Indices[A];
			Patch.Id = PatchId(Patch.Lattice.X, Patch.Lattice.Y);
			Patch.Site = Lattice.Sites[A];
			Patch.Seed = Lattice.Seeds[A];
			Patch.Polygon = MoveTemp(Share);
		}
	}

	// A road along each border two patches share, where it runs inside the block, keeping room by the block's roads where
	// the patchwork does (Room, FBorderRoom).
	const FFillRegion Region = RegionOf(Frame);
	const FBorderRoom Room = BorderRoomOf(Frame, Region, Settings.bRoom);
	// Keeping no room, every border is laid as drawn and one shorter than MinRoad left out as it is found; keeping room,
	// MinRoad counts a border as carried on.
	const double MinRoad = Settings.MinRoad * Settings.Spacing;
	ForEachBorder(Region, Lattice, Room.bOn ? 0.0 : MinRoad, [&](const int32 A, const int32 B, const int32 Piece, const FVector2D& Drawn0, const FVector2D& Drawn1)
	{
		if (PatchOf[A] == INDEX_NONE || PatchOf[B] == INDEX_NONE)
		{
			return;
		}
		FVector2D Start;
		FVector2D End;
		if (!Room.Lay(Drawn0, Drawn1, Start, End) || (Room.bOn && FVector2D::Distance(Start, End) < MinRoad))
		{
			return;
		}
		const FDreamCityId& First = Result.Patches[PatchOf[A]].Id;
		const FDreamCityId& Second = Result.Patches[PatchOf[B]].Id;
		FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("patchwork")).Id(Frame.Face).Id(First < Second ? First : Second).Id(First < Second ? Second : First).Int(Piece);
		Road.ParentEdge = Builder.Build();
		Road.Recipe = Builder.Recipe();
		Road.Class = Settings.Class;
		Road.Points = { Start, End };
	});
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

FDreamCityFillResult FillOrganic(const FDreamCityFillFrame& Frame, const FDreamCityOrganicSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Spacing <= 0)
	{
		return Result;
	}
	const FLattice Lattice = BuildLattice(Frame, Settings.Spacing, Settings.Jitter, [&Frame](const int32 I, const int32 J)
	{
		return DreamCity::SeedFor(Frame.Seed, FString::Printf(TEXT("organic/%d/%d"), I, J));
	});

	// A street along every border between two cells, unless the draw for that border drops it; and none to a corner of three
	// cells within the room a lane needs beside the block's roads (FBorderRoom), and none wholly within that room. A lane to
	// such a corner is carried on the way it runs to the road, meeting it as far from the block's corner as the room where
	// that lies nearer; one that would meet it within 30 degrees of it is left out -- it would run beside it -- and so is a
	// chord from road to road across a corner of the block, running no metre outside the room.
	const FFillRegion Region = RegionOf(Frame);
	FBorderRoom Room = BorderRoomOf(Frame, Region, true);
	Room.bLeaveGlancing = true;
	Room.bOffCorners = true;
	Room.bLeaveChords = true;
	const double MinRoad = Settings.MinRoad * Settings.Spacing;
	ForEachBorder(Region, Lattice, Room.bOn ? 0.0 : MinRoad, [&](const int32 A, const int32 B, const int32 Piece, const FVector2D& Drawn0, const FVector2D& Drawn1)
	{
		const FIntPoint& First = Lattice.Indices[A];
		const FIntPoint& Second = Lattice.Indices[B];
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("organic")).Id(Frame.Face).Int(First.X).Int(First.Y).Int(Second.X).Int(Second.Y).Int(Piece);
		const FDreamCityId Id = Builder.Build();
		FDreamCityRandom Random(DreamCity::SeedFor(Frame.Seed, Id));
		if (Random.Fraction() < Settings.Drop)
		{
			return;
		}
		FVector2D Start;
		FVector2D End;
		if (!Room.Lay(Drawn0, Drawn1, Start, End) || (Room.bOn && FVector2D::Distance(Start, End) < MinRoad))
		{
			return;
		}
		FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
		Road.ParentEdge = Id;
		Road.Recipe = Builder.Recipe();
		Road.Class = Settings.Class;
		Road.Points = { Start, End };
	});
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** An angle brought into [-45, 45) degrees: how far a cross turns, the short way. */
	double QuarterTurn(const double Angle)
	{
		return Angle - UE_DOUBLE_HALF_PI * FMath::FloorToDouble((Angle + UE_DOUBLE_PI * 0.25) / UE_DOUBLE_HALF_PI);
	}

	/**
	 * A cross field: at every point, the two directions at right angles that streets there run in, from the lines
	 * given. A line and a line at right angles to it ask for the same cross, so a cross is an angle modulo 90 degrees.
	 *
	 * Where the lines allow it -- one open line, or one closed ring whose cross comes back to where it started, as round
	 * any block with square corners -- the cross's angle is followed along the line without its 90-degree jumps and
	 * interpolated as a number: each segment weighs in with its length over its squared distance. A block between two
	 * concentric arcs then gets streets along the rings and out from the centre, everywhere. Otherwise -- several lines,
	 * or a ring the cross turns round, as a round block -- the crosses are blended as vectors (cos 4a, sin 4a), each
	 * segment by its length over the square of its squared distance, so the nearest lines rule. Both are softened so a
	 * point on a line is not infinitely sure.
	 */
	class FCrossField
	{
	public:
		FCrossField(const TArray<TArray<FVector2D>>& Lines, const double InSoft)
			: Soft(InSoft)
		{
			for (const TArray<FVector2D>& Line : Lines)
			{
				bool bFirst = true;
				double Previous = 0;
				for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
				{
					const FVector2D Along = Line[Index + 1] - Line[Index];
					const double Length = Along.Size();
					if (Length < UE_KINDA_SMALL_NUMBER)
					{
						continue;
					}
					const double Angle = FMath::Atan2(Along.Y, Along.X);
					FSegment& Segment = Segments.AddDefaulted_GetRef();
					Segment.A = Line[Index];
					Segment.B = Line[Index + 1];
					Segment.Length = Length;
					Segment.Cross = FVector2D(FMath::Cos(4.0 * Angle), FMath::Sin(4.0 * Angle));
					Segment.Unwrapped = bFirst ? Angle - UE_DOUBLE_HALF_PI * FMath::FloorToDouble(Angle / UE_DOUBLE_HALF_PI) : Segments.Last(1).Unwrapped + QuarterTurn(Angle - Previous);
					Previous = Angle;
					bFirst = false;
				}
			}
			bScalar = Lines.Num() == 1 && !Segments.IsEmpty();
			if (bScalar && Lines[0].Num() > 2 && Lines[0][0].Equals(Lines[0].Last(), UE_KINDA_SMALL_NUMBER))
			{
				// A ring: the cross must come back to its first angle once round, turning at the closing corner too.
				const FSegment& First = Segments[0];
				const FSegment& Last = Segments.Last();
				const double FirstAngle = FMath::Atan2(First.B.Y - First.A.Y, First.B.X - First.A.X);
				const double LastAngle = FMath::Atan2(Last.B.Y - Last.A.Y, Last.B.X - Last.A.X);
				bScalar = FMath::Abs(Last.Unwrapped + QuarterTurn(FirstAngle - LastAngle) - First.Unwrapped) < UE_DOUBLE_PI * 0.25;
			}
		}

		/** Of the cross at Point, the direction nearest Along; Along itself where the lines pull every way at once. */
		FVector2D Toward(const FVector2D& Point, const FVector2D& Along) const
		{
			double Angle = 0;
			if (bScalar)
			{
				double Sum = 0;
				double Total = 0;
				for (const FSegment& Segment : Segments)
				{
					double T = 0;
					const double Distance = DreamCityGeometry::DistanceToSegment(Point, Segment.A, Segment.B, T);
					const double Weight = Segment.Length / (Distance * Distance + Soft);
					Sum += Segment.Unwrapped * Weight;
					Total += Weight;
				}
				Angle = Sum / Total;
			}
			else
			{
				FVector2D Sum = FVector2D::ZeroVector;
				double Total = 0;
				for (const FSegment& Segment : Segments)
				{
					double T = 0;
					const double Distance = DreamCityGeometry::DistanceToSegment(Point, Segment.A, Segment.B, T);
					const double Weight = Segment.Length / FMath::Square(Distance * Distance + Soft);
					Sum += Segment.Cross * Weight;
					Total += Weight;
				}
				if (Total <= 0 || Sum.Size() < 1e-3 * Total)
				{
					return Along;
				}
				Angle = FMath::Atan2(Sum.Y, Sum.X) * 0.25;
			}
			const FVector2D First(FMath::Cos(Angle), FMath::Sin(Angle));
			const FVector2D Choices[] = { First, FVector2D(-First.Y, First.X), -First, FVector2D(First.Y, -First.X) };
			FVector2D Best = Choices[0];
			for (const FVector2D& Choice : Choices)
			{
				if (FVector2D::DotProduct(Choice, Along) > FVector2D::DotProduct(Best, Along))
				{
					Best = Choice;
				}
			}
			return Best;
		}

	private:
		struct FSegment
		{
			FVector2D A;
			FVector2D B;
			double Length = 0;

			/** The cross as (cos 4a, sin 4a), and its angle followed along the line, radians. */
			FVector2D Cross;
			double Unwrapped = 0;
		};

		TArray<FSegment> Segments;
		double Soft = 1.0;
		bool bScalar = false;
	};

	/** Points of the streets traced so far and of the block's edge, each with the way its line runs there. */
	class FRunningPoints
	{
	public:
		explicit FRunningPoints(const double InCell)
			: Cell(InCell)
		{
		}

		void Add(const FVector2D& Point, const FVector2D& Direction)
		{
			Cells.FindOrAdd(CellOf(Point)).Add({ Point, Direction });
		}

		/** Whether a point within Radius runs within 45 degrees of Direction, either way. */
		bool Near(const FVector2D& Point, const FVector2D& Direction, const double Radius) const
		{
			const FIntPoint Min = CellOf(Point - FVector2D(Radius, Radius));
			const FIntPoint Max = CellOf(Point + FVector2D(Radius, Radius));
			for (int32 X = Min.X; X <= Max.X; ++X)
			{
				for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
				{
					const TArray<FEntry>* Entries = Cells.Find(FIntPoint(X, Y));
					if (!Entries)
					{
						continue;
					}
					for (const FEntry& Entry : *Entries)
					{
						if (FVector2D::DistSquared(Entry.Point, Point) < Radius * Radius && FMath::Abs(FVector2D::DotProduct(Entry.Direction, Direction)) >= UE_DOUBLE_HALF_SQRT_2)
						{
							return true;
						}
					}
				}
			}
			return false;
		}

	private:
		struct FEntry
		{
			FVector2D Point;
			FVector2D Direction;
		};

		FIntPoint CellOf(const FVector2D& Point) const
		{
			return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
		}

		double Cell = 1.0;
		TMap<FIntPoint, TArray<FEntry>> Cells;
	};

	/** Where a step from A, where the fill may lay roads, to B leaves it: the fraction along the step; false if it does
	 *  not. */
	bool StepLeaves(const TArray<TArray<FVector2D>>& Rings, const FVector2D& A, const FVector2D& B, double& OutT)
	{
		const FVector2D R = B - A;
		bool bFound = false;
		OutT = 1.0;
		for (const TArray<FVector2D>& Outline : Rings)
		{
			for (int32 Index = 0; Index < Outline.Num(); ++Index)
			{
				const FVector2D& C = Outline[Index];
				const FVector2D S = Outline[(Index + 1) % Outline.Num()] - C;
				const double Denominator = Cross(R, S);
				if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = Cross(C - A, S) / Denominator;
				const double U = Cross(C - A, R) / Denominator;
				if (T > 0 && T <= 1 && U >= 0 && U <= 1 && T <= OutT)
				{
					OutT = T;
					bFound = true;
				}
			}
		}
		// A step ending a hair outside without crossing an edge has grazed a vertex: it leaves where it ends.
		return bFound || !InsideRings(Rings, B);
	}

	enum class EStreetEnd : uint8
	{
		/** It left where the fill may lay roads: it ends on one of the block's roads, or at an obstacle. */
		Outline,
		/** It came alongside another street, or ran out of steps: it ends inside the block. */
		Loose,
		/** It came round to where it started. */
		Closed,
	};

	/** What a street traced so far has: its points and how far along it each lies, from its seed (negative behind). */
	struct FTracedPoints
	{
		TArray<FVector2D> Points;
		TArray<FVector2D> Directions;
		TArray<double> Arcs;
	};

	struct FTraceRules
	{
		const TArray<TArray<FVector2D>>* Rings = nullptr;
		const FCrossField* Field = nullptr;
		const FRunningPoints* Others = nullptr;
		double Step = 0;
		double Stop = 0;
		int32 MaxSteps = 0;
	};

	/**
	 * One half of a street, from its seed along Direction, by fourth-order Runge-Kutta over the field, each step
	 * keeping to the direction of the last. Own holds the street's points so far; the half's are added to it.
	 */
	EStreetEnd TraceHalf(const FTraceRules& Rules, const FVector2D& Seed, FVector2D Direction, const bool bForward, FTracedPoints& Own, TArray<FVector2D>& OutPoints)
	{
		const FCrossField& Field = *Rules.Field;
		const double Step = Rules.Step;
		FVector2D Point = Seed;
		double Arc = 0;
		for (int32 Count = 0; Count < Rules.MaxSteps; ++Count)
		{
			const FVector2D K1 = Field.Toward(Point, Direction);
			const FVector2D K2 = Field.Toward(Point + K1 * (Step * 0.5), K1);
			const FVector2D K3 = Field.Toward(Point + K2 * (Step * 0.5), K2);
			const FVector2D K4 = Field.Toward(Point + K3 * Step, K3);
			FVector2D Heading = (K1 + K2 * 2.0 + K3 * 2.0 + K4).GetSafeNormal();
			if (Heading.IsNearlyZero())
			{
				Heading = K1;
			}
			const FVector2D Next = Point + Heading * Step;
			const double NextArc = Arc + Step;

			double T = 1.0;
			if (StepLeaves(*Rules.Rings, Point, Next, T))
			{
				OutPoints.Add(FMath::Lerp(Point, Next, T));
				return EStreetEnd::Outline;
			}
			if (bForward && NextArc > 4.0 * Rules.Stop && FVector2D::Distance(Next, Seed) < 1.5 * Step)
			{
				OutPoints.Add(Seed);
				return EStreetEnd::Closed;
			}
			if (Rules.Others->Near(Next, Heading, Rules.Stop))
			{
				return EStreetEnd::Loose;
			}
			// Its own earlier points count too, but not those just behind it, nor, going forward, those round its seed,
			// so that a street coming round to its start can close.
			const double SignedArc = bForward ? NextArc : -NextArc;
			for (int32 Index = 0; Index < Own.Points.Num(); ++Index)
			{
				const double Apart = FMath::Abs(Own.Arcs[Index] - SignedArc);
				if (Apart > 3.0 * Rules.Stop && !(bForward && Own.Arcs[Index] >= 0 && Own.Arcs[Index] < 2.0 * Rules.Stop)
					&& FVector2D::DistSquared(Own.Points[Index], Next) < Rules.Stop * Rules.Stop
					&& FMath::Abs(FVector2D::DotProduct(Own.Directions[Index], Heading)) >= UE_DOUBLE_HALF_SQRT_2)
				{
					return EStreetEnd::Loose;
				}
			}
			OutPoints.Add(Next);
			Own.Points.Add(Next);
			Own.Directions.Add(Heading);
			Own.Arcs.Add(SignedArc);
			Point = Next;
			Direction = Heading;
			Arc = NextArc;
		}
		return EStreetEnd::Loose;
	}

	/** Douglas-Peucker: the points of a polyline that keep every one dropped within Tolerance of what is left. */
	TArray<FVector2D> Simplified(const TArray<FVector2D>& Points, const double Tolerance)
	{
		if (Points.Num() <= 2)
		{
			return Points;
		}
		TArray<bool> Keep;
		Keep.Init(false, Points.Num());
		Keep[0] = true;
		Keep.Last() = true;
		TArray<TPair<int32, int32>> Spans = { TPair<int32, int32>(0, Points.Num() - 1) };
		while (!Spans.IsEmpty())
		{
			const TPair<int32, int32> Span = Spans.Pop();
			int32 Farthest = INDEX_NONE;
			double Worst = Tolerance;
			for (int32 Index = Span.Key + 1; Index < Span.Value; ++Index)
			{
				double T = 0;
				const double Distance = DreamCityGeometry::DistanceToSegment(Points[Index], Points[Span.Key], Points[Span.Value], T);
				if (Distance > Worst)
				{
					Worst = Distance;
					Farthest = Index;
				}
			}
			if (Farthest != INDEX_NONE)
			{
				Keep[Farthest] = true;
				Spans.Emplace(Span.Key, Farthest);
				Spans.Emplace(Farthest, Span.Value);
			}
		}
		TArray<FVector2D> Out;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (Keep[Index])
			{
				Out.Add(Points[Index]);
			}
		}
		return Out;
	}

	struct FTensorStreet
	{
		int32 Family = 0;
		int32 Across = 0;
		int32 Ordinal = 0;
		TArray<FVector2D> Points;
		TArray<double> Arcs;
		bool bLooseStart = false;
		bool bLooseEnd = false;

		/** What is kept of it, as distances along it. */
		double From = 0;
		double To = 0;
		bool bKept = true;

		FVector2D At(const double Distance) const
		{
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				if (Distance <= Arcs[Index + 1])
				{
					const double Span = Arcs[Index + 1] - Arcs[Index];
					return Span > 0 ? FMath::Lerp(Points[Index], Points[Index + 1], FMath::Clamp((Distance - Arcs[Index]) / Span, 0.0, 1.0)) : Points[Index];
				}
			}
			return Points.Last();
		}
	};

	struct FTensorCrossing
	{
		int32 A = INDEX_NONE;
		int32 B = INDEX_NONE;
		double AlongA = 0;
		double AlongB = 0;
	};
}

FDreamCityFillResult FillTensor(const FDreamCityFillFrame& Frame, const FDreamCityTensorSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Spacing <= 0)
	{
		return Result;
	}
	const FFillRegion Region = RegionOf(Frame);
	const double Spacing = Settings.Spacing;
	const FVector2D U = Frame.Axis.GetSafeNormal();
	const FVector2D V(-U.Y, U.X);

	FTraceRules Rules;
	Rules.Rings = &Region.Rings;
	Rules.Step = FMath::Clamp(Spacing / 8.0, 50.0, 1000.0);
	// A street stops when it comes this near another running its way; a seed this near one starts none that way.
	Rules.Stop = 0.45 * Spacing;
	const double Separation = 0.65 * Spacing;
	double Perimeter = 0;
	for (const TArray<FVector2D>& Outline : Region.Rings)
	{
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			Perimeter += FVector2D::Distance(Outline[Index], Outline[(Index + 1) % Outline.Num()]);
		}
	}
	Rules.MaxSteps = FMath::Min(FMath::CeilToInt32(2.0 * Perimeter / Rules.Step) + 16, 20000);

	// The field: the lines named, or the edges of where the fill may lay roads -- the block's own roads, and round its
	// holes and obstacles.
	TArray<TArray<FVector2D>> Lines = Settings.Field;
	if (Lines.IsEmpty())
	{
		for (const TArray<FVector2D>& Outline : Region.Rings)
		{
			TArray<FVector2D>& Ring = Lines.Add_GetRef(Outline);
			Ring.Add(Outline[0]);
		}
	}
	const FCrossField Field(Lines, FMath::Square(0.05 * Spacing));
	Rules.Field = &Field;

	// Those edges run their own way: a street coming alongside one stops, as at another street.
	FRunningPoints Running(Rules.Stop);
	Rules.Others = &Running;
	for (const TArray<FVector2D>& Outline : Region.Rings)
	{
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			const FVector2D& A = Outline[Index];
			const FVector2D& B = Outline[(Index + 1) % Outline.Num()];
			const double Length = FVector2D::Distance(A, B);
			const int32 Samples = FMath::Max(1, FMath::CeilToInt32(Length / (Rules.Step * 0.5)));
			for (int32 Sample = 0; Sample < Samples; ++Sample)
			{
				Running.Add(FMath::Lerp(A, B, static_cast<double>(Sample) / Samples), (B - A).GetSafeNormal());
			}
		}
	}

	// Seeds on the lattice, in order of their place along the axis, then across it.
	double MinU = TNumericLimits<double>::Max();
	double MaxU = TNumericLimits<double>::Lowest();
	double MinV = MinU;
	double MaxV = MaxU;
	for (const FVector2D& Point : Frame.Polygon)
	{
		const FVector2D Local = Point - Frame.Anchor;
		MinU = FMath::Min(MinU, FVector2D::DotProduct(Local, U));
		MaxU = FMath::Max(MaxU, FVector2D::DotProduct(Local, U));
		MinV = FMath::Min(MinV, FVector2D::DotProduct(Local, V));
		MaxV = FMath::Max(MaxV, FVector2D::DotProduct(Local, V));
	}
	TArray<FTensorStreet> Streets;
	TMap<FIntPoint, int32> Started;
	for (int32 I = FMath::FloorToInt32(MinU / Spacing); I <= FMath::CeilToInt32(MaxU / Spacing); ++I)
	{
		for (int32 J = FMath::FloorToInt32(MinV / Spacing); J <= FMath::CeilToInt32(MaxV / Spacing); ++J)
		{
			const FVector2D Seed = Frame.Anchor + U * (I * Spacing) + V * (J * Spacing);
			if (!InsideRings(Region.Rings, Seed) || DistanceToOutline(Region.Rings, Seed) < Settings.MinGap * Spacing)
			{
				continue;
			}
			for (int32 Family = 0; Family < 2; ++Family)
			{
				const FVector2D Direction = Field.Toward(Seed, Family == 0 ? U : V);
				if (Running.Near(Seed, Direction, Separation))
				{
					continue;
				}
				FTracedPoints Own;
				Own.Points.Add(Seed);
				Own.Directions.Add(Direction);
				Own.Arcs.Add(0.0);
				TArray<FVector2D> Ahead;
				TArray<FVector2D> Behind;
				const EStreetEnd AheadEnd = TraceHalf(Rules, Seed, Direction, true, Own, Ahead);
				const EStreetEnd BehindEnd = AheadEnd == EStreetEnd::Closed ? EStreetEnd::Closed : TraceHalf(Rules, Seed, -Direction, false, Own, Behind);

				FTensorStreet& Street = Streets.AddDefaulted_GetRef();
				Street.Family = Family;
				Street.Across = Family == 0 ? J : I;
				Street.Ordinal = Started.FindOrAdd(FIntPoint(Family, Street.Across))++;
				Street.bLooseStart = BehindEnd == EStreetEnd::Loose;
				Street.bLooseEnd = AheadEnd == EStreetEnd::Loose;
				TArray<FVector2D> Traced;
				for (int32 Index = Behind.Num() - 1; Index >= 0; --Index)
				{
					Traced.Add(Behind[Index]);
				}
				Traced.Add(Seed);
				Traced.Append(Ahead);
				Street.Points = Simplified(Traced, 10.0);
				for (int32 Index = 0; Index < Own.Points.Num(); ++Index)
				{
					Running.Add(Own.Points[Index], Own.Directions[Index]);
				}
			}
		}
	}
	for (FTensorStreet& Street : Streets)
	{
		Street.Arcs.Add(0.0);
		for (int32 Index = 1; Index < Street.Points.Num(); ++Index)
		{
			Street.Arcs.Add(Street.Arcs.Last() + FVector2D::Distance(Street.Points[Index - 1], Street.Points[Index]));
		}
		Street.To = Street.Arcs.Last();
	}

	// Where streets cross.
	TArray<FBox2D> Bounds;
	for (const FTensorStreet& Street : Streets)
	{
		Bounds.Add(FBox2D(Street.Points));
	}
	TArray<FTensorCrossing> Crossings;
	for (int32 A = 0; A < Streets.Num(); ++A)
	{
		for (int32 B = A + 1; B < Streets.Num(); ++B)
		{
			if (!Bounds[A].Intersect(Bounds[B]))
			{
				continue;
			}
			const FTensorStreet& First = Streets[A];
			const FTensorStreet& Second = Streets[B];
			for (int32 SegmentA = 0; SegmentA + 1 < First.Points.Num(); ++SegmentA)
			{
				for (int32 SegmentB = 0; SegmentB + 1 < Second.Points.Num(); ++SegmentB)
				{
					double T = 0;
					double S = 0;
					if (SegmentCross(First.Points[SegmentA], First.Points[SegmentA + 1], Second.Points[SegmentB], Second.Points[SegmentB + 1], T, S))
					{
						Crossings.Add({ A, B, FMath::Lerp(First.Arcs[SegmentA], First.Arcs[SegmentA + 1], T), FMath::Lerp(Second.Arcs[SegmentB], Second.Arcs[SegmentB + 1], S) });
					}
				}
			}
		}
	}

	// A loose end is cut back to the last street it crosses, and a street too short is left out, until nothing more
	// changes: leaving one out may leave another's end loose.
	constexpr double Slack = 1e-6;
	for (bool bChanged = true; bChanged;)
	{
		bChanged = false;
		for (int32 Index = 0; Index < Streets.Num(); ++Index)
		{
			FTensorStreet& Street = Streets[Index];
			if (!Street.bKept)
			{
				continue;
			}
			double First = TNumericLimits<double>::Max();
			double Last = TNumericLimits<double>::Lowest();
			for (const FTensorCrossing& Crossing : Crossings)
			{
				if (Crossing.A != Index && Crossing.B != Index)
				{
					continue;
				}
				const bool bMineA = Crossing.A == Index;
				const FTensorStreet& Other = Streets[bMineA ? Crossing.B : Crossing.A];
				const double Theirs = bMineA ? Crossing.AlongB : Crossing.AlongA;
				if (Other.bKept && Theirs >= Other.From - Slack && Theirs <= Other.To + Slack)
				{
					const double Mine = bMineA ? Crossing.AlongA : Crossing.AlongB;
					First = FMath::Min(First, Mine);
					Last = FMath::Max(Last, Mine);
				}
			}
			const bool bCrossed = First <= Last;
			const double From = Street.bLooseStart ? First : 0.0;
			const double To = Street.bLooseEnd ? Last : Street.Arcs.Last();
			if (((Street.bLooseStart || Street.bLooseEnd) && !bCrossed) || To - From < Settings.MinRoad * Spacing)
			{
				Street.bKept = false;
				bChanged = true;
			}
			else if (From != Street.From || To != Street.To)
			{
				Street.From = From;
				Street.To = To;
				bChanged = true;
			}
		}
	}

	for (const FTensorStreet& Street : Streets)
	{
		if (!Street.bKept)
		{
			continue;
		}
		FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("tensor")).Id(Frame.Face).Int(Street.Family).Int(Street.Across).Int(Street.Ordinal);
		Road.ParentEdge = Builder.Build();
		Road.Recipe = Builder.Recipe();
		Road.Class = Settings.Class;
		Road.Points.Add(Street.From > 0 ? Street.At(Street.From) : Street.Points[0]);
		for (int32 Index = 1; Index + 1 < Street.Points.Num(); ++Index)
		{
			if (Street.Arcs[Index] > Street.From && Street.Arcs[Index] < Street.To)
			{
				Road.Points.Add(Street.Points[Index]);
			}
		}
		Road.Points.Add(Street.To < Street.Arcs.Last() ? Street.At(Street.To) : Street.Points.Last());
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** A polygon's smallest bounding rectangle among those with a side along one of its edges: its longer side's
	 *  direction, and the polygon's extent along it and across it. The first edge wins a tie. */
	struct FFieldBox
	{
		FVector2D Long = FVector2D(1, 0);
		FVector2D Short = FVector2D(0, 1);
		double MinLong = 0;
		double MaxLong = 0;
		double MinShort = 0;
		double MaxShort = 0;
	};

	/** The box round a polygon along Long and across it, its longer side first. */
	FFieldBox AlignedBox(const TArray<FVector2D>& Polygon, const FVector2D& Along)
	{
		FFieldBox Box;
		Box.Long = Along.GetSafeNormal();
		Box.Short = FVector2D(-Box.Long.Y, Box.Long.X);
		Box.MinLong = Box.MinShort = TNumericLimits<double>::Max();
		Box.MaxLong = Box.MaxShort = TNumericLimits<double>::Lowest();
		for (const FVector2D& Point : Polygon)
		{
			const double L = FVector2D::DotProduct(Point, Box.Long);
			const double S = FVector2D::DotProduct(Point, Box.Short);
			Box.MinLong = FMath::Min(Box.MinLong, L);
			Box.MaxLong = FMath::Max(Box.MaxLong, L);
			Box.MinShort = FMath::Min(Box.MinShort, S);
			Box.MaxShort = FMath::Max(Box.MaxShort, S);
		}
		if (Box.MaxShort - Box.MinShort > Box.MaxLong - Box.MinLong)
		{
			Swap(Box.Long, Box.Short);
			Box.Short = -Box.Short;
			Swap(Box.MinLong, Box.MinShort);
			Swap(Box.MaxLong, Box.MaxShort);
			const double MinShort = -Box.MaxShort;
			Box.MaxShort = -Box.MinShort;
			Box.MinShort = MinShort;
		}
		return Box;
	}

	FFieldBox SmallestBox(const TArray<FVector2D>& Polygon)
	{
		FFieldBox Best;
		double BestArea = TNumericLimits<double>::Max();
		for (int32 Edge = 0; Edge < Polygon.Num(); ++Edge)
		{
			const FVector2D Along = (Polygon[(Edge + 1) % Polygon.Num()] - Polygon[Edge]).GetSafeNormal();
			if (Along.IsNearlyZero())
			{
				continue;
			}
			const FVector2D Across(-Along.Y, Along.X);
			FFieldBox Box;
			Box.MinLong = Box.MinShort = TNumericLimits<double>::Max();
			Box.MaxLong = Box.MaxShort = TNumericLimits<double>::Lowest();
			for (const FVector2D& Point : Polygon)
			{
				const double A = FVector2D::DotProduct(Point, Along);
				const double B = FVector2D::DotProduct(Point, Across);
				Box.MinLong = FMath::Min(Box.MinLong, A);
				Box.MaxLong = FMath::Max(Box.MaxLong, A);
				Box.MinShort = FMath::Min(Box.MinShort, B);
				Box.MaxShort = FMath::Max(Box.MaxShort, B);
			}
			const double Area = (Box.MaxLong - Box.MinLong) * (Box.MaxShort - Box.MinShort);
			if (Area < BestArea - UE_KINDA_SMALL_NUMBER)
			{
				BestArea = Area;
				Box.Long = Along;
				Box.Short = Across;
				if (Box.MaxShort - Box.MinShort > Box.MaxLong - Box.MinLong)
				{
					Swap(Box.Long, Box.Short);
					Swap(Box.MinLong, Box.MinShort);
					Swap(Box.MaxLong, Box.MaxShort);
				}
				Best = Box;
			}
		}
		return Best;
	}

	/** The parts of a polygon on one side of the line where Point . Normal is Value: below it, or above it. */
	TArray<TArray<FVector2D>> SideOf(const TArray<FVector2D>& Polygon, const FVector2D& Normal, const double Value, const bool bAbove)
	{
		// The half-plane as a rectangle well round the polygon, so the boolean's grid stays as fine as the polygon's.
		const FVector2D Along(-Normal.Y, Normal.X);
		const FBox2D Bounds(Polygon);
		const double Reach = Bounds.GetSize().Size() + 100.0;
		const FVector2D Centre = Bounds.GetCenter();
		const FVector2D Base = Centre - Normal * (FVector2D::DotProduct(Centre, Normal) - Value);
		const FVector2D Far = Normal * (bAbove ? Reach : -Reach);
		const TArray<FVector2D> Half = { Base - Along * Reach, Base + Along * Reach, Base + Far + Along * Reach, Base + Far - Along * Reach };
		TArray<TArray<FVector2D>> Parts;
		for (const DreamCityGeometry::FPolygon& Piece : DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Polygon) }, { DreamCityGeometry::RingPolygon(Half) }))
		{
			TArray<FVector2D> Ring = Piece.GetOuter().GetVertices();
			if (Ring.Num() >= 3 && FMath::Abs(SignedArea(Ring)) > 1.0)
			{
				if (SignedArea(Ring) < 0)
				{
					Algo::Reverse(Ring);
				}
				Parts.Add(MoveTemp(Ring));
			}
		}
		return Parts;
	}
}

FDreamCityFillResult FillFields(const FDreamCityFillFrame& Frame, const FDreamCityFieldSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.SizeMin <= 0 || Settings.SizeMax < Settings.SizeMin)
	{
		return Result;
	}
	const FFillRegion Region = RegionOf(Frame);
	// Twenty cuts deep is a field a million times smaller than the block: a guard, never reached at sensible sizes.
	constexpr int32 MaxDepth = 20;
	struct FPiece
	{
		TArray<FVector2D> Polygon;
		FString Path;
		int32 Depth = 0;
	};
	TArray<FVector2D> Whole = Frame.Polygon;
	if (SignedArea(Whole) < 0)
	{
		Algo::Reverse(Whole);
	}
	TArray<FPiece> Pending = { { MoveTemp(Whole), FString(), 0 } };
	while (!Pending.IsEmpty())
	{
		FPiece Piece = Pending.Pop(EAllowShrinking::No);
		const FDreamCityId PieceId = FDreamCityIdBuilder(EDreamCityIdKind::Edge, Frame.District).Text(TEXT("fields")).Id(Frame.Face).Text(Piece.Path).Build();
		FDreamCityRandom Random(FDreamCityIdBuilder(EDreamCityIdKind::Seed).Id(PieceId).Text(TEXT("fields")).Build().Value);
		const double Size = FMath::Lerp(Settings.SizeMin, Settings.SizeMax, Random.Fraction());
		const double Cut = 0.35 + 0.3 * Random.Fraction();
		const FFieldBox Box = Settings.bOriented ? AlignedBox(Piece.Polygon, Frame.Axis.GetSafeNormal().GetRotated(FMath::RadiansToDegrees(Settings.Orient)))
			: SmallestBox(Piece.Polygon);
		const double Length = Box.MaxLong - Box.MinLong;
		if (Length <= Size || Piece.Depth >= MaxDepth)
		{
			continue;
		}

		// The cut across the longer side, and a track along each run of it inside the piece; where a hole or an obstacle
		// breaks a run, a track along each part of it, the parts after the first numbered after it.
		const double Value = Box.MinLong + Cut * Length;
		const FVector2D Origin = Box.Long * Value;
		const TArray<TPair<double, double>> Spans = InsideSpans(Piece.Polygon, Origin, Box.Short);
		const TArray<TPair<double, double>> Open = Region.IsPlain() ? TArray<TPair<double, double>>() : InsideSpans(Region.Rings, Origin, Box.Short);
		for (int32 Span = 0; Span < Spans.Num(); ++Span)
		{
			TArray<TPair<double, double>> Parts;
			if (Region.IsPlain())
			{
				Parts.Add(Spans[Span]);
			}
			for (const TPair<double, double>& Free : Open)
			{
				const double From = FMath::Max(Spans[Span].Key, Free.Key);
				const double To = FMath::Min(Spans[Span].Value, Free.Value);
				if (To > From)
				{
					Parts.Emplace(From, To);
				}
			}
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				const FVector2D Start = Origin + Box.Short * Parts[Part].Key;
				const FVector2D End = Origin + Box.Short * Parts[Part].Value;
				if (FVector2D::Distance(Start, End) < Settings.MinRoad * Settings.SizeMin)
				{
					continue;
				}
				FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
				FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
				Builder.Text(TEXT("fields")).Id(Frame.Face).Text(Piece.Path).Int(Span);
				if (Part > 0)
				{
					Builder.Int(Part);
				}
				Road.ParentEdge = Builder.Build();
				Road.Recipe = Builder.Recipe();
				Road.Class = Settings.Class;
				Road.Points = { Start, End };
			}
		}

		// The two sides, each part named after its side and, where there are several, counted along the cut.
		for (int32 Side = 0; Side < 2; ++Side)
		{
			TArray<TArray<FVector2D>> Parts = SideOf(Piece.Polygon, Box.Long, Value, Side == 1);
			const auto Along = [&Box](const TArray<FVector2D>& Part)
			{
				FVector2D Sum = FVector2D::ZeroVector;
				for (const FVector2D& Point : Part)
				{
					Sum += Point / Part.Num();
				}
				return FVector2D::DotProduct(Sum, Box.Short);
			};
			Parts.Sort([&Along](const TArray<FVector2D>& A, const TArray<FVector2D>& B) { return Along(A) < Along(B); });
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				const FString Path = Piece.Path + (Side == 0 ? TEXT("/0") : TEXT("/1")) + (Part > 0 ? FString::Printf(TEXT(".%d"), Part) : FString());
				Pending.Add({ MoveTemp(Parts[Part]), Path, Piece.Depth + 1 });
			}
		}
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCityFillsPrivate
{
	/** A straight run of a block's outline, k counted from the anchor's corner. */
	struct FLoopRun
	{
		int32 Index = 0;
		FVector2D Start = FVector2D::ZeroVector;
		FVector2D Direction = FVector2D(1, 0);
		double Length = 0;

		/** How far the road along it reaches out from its middle: the less, the quieter. */
		double Reach = 0;
	};

	/** A corner of the outline turns more than this, radians. */
	constexpr double LoopCorner = UE_DOUBLE_PI / 12.0;

	/** A run bending more than this off its chord is parted where it does, cm. */
	constexpr double LoopBend = 150.0;

	/** How far apart a lane's checks along it lie, cm. */
	constexpr double LoopStep = 100.0;

	/** How far from the corner At a lane keeps along the run leaving it along Way: what the frame says of the end there of the
	 *  road that runs along the run, where it says it and that is more than Otherwise; else Otherwise. */
	double KeepAt(const FDreamCityFillFrame& Frame, const FVector2D& At, const FVector2D& Way, const double Otherwise)
	{
		for (const FDreamCityFillStreet& Street : Frame.Streets)
		{
			if (Street.Line.Num() < 2)
			{
				continue;
			}
			for (const bool bStart : { true, false })
			{
				const FVector2D& End = bStart ? Street.Line[0] : Street.Line.Last();
				const FVector2D& Next = bStart ? Street.Line[1] : Street.Line.Last(1);
				const double Keep = bStart ? Street.StartKeep : Street.EndKeep;
				if (Keep >= 0 && FVector2D::Distance(End, At) < 1.0 && FVector2D::DotProduct((Next - End).GetSafeNormal(), Way) > 0.9)
				{
					return FMath::Max(Keep, Otherwise);
				}
			}
		}
		return Otherwise;
	}

	/** Where along Run no leg of a lane stands, cm from its start, ascending by where each begins: about each junction on the
	 *  road along it between its corners -- a T whose third road leaves on the road's far side, as where a grid's line is
	 *  merged away -- what the frame says the road keeps from it each way (KeepAt), as at a corner. Where it says nothing,
	 *  nothing. */
	TArray<TPair<double, double>> KeptAlong(const FDreamCityFillFrame& Frame, const FLoopRun& Run)
	{
		TArray<TPair<double, double>> Kept;
		const FVector2D In(-Run.Direction.Y, Run.Direction.X);
		for (const FDreamCityFillStreet& Street : Frame.Streets)
		{
			if (Street.Line.Num() < 2)
			{
				continue;
			}
			for (const FVector2D& End : { Street.Line[0], Street.Line.Last() })
			{
				const double Along = FVector2D::DotProduct(End - Run.Start, Run.Direction);
				if (Along <= 1.0 || Along >= Run.Length - 1.0 || FMath::Abs(FVector2D::DotProduct(End - Run.Start, In)) > LoopBend + 1.0)
				{
					continue;
				}
				const double Behind = KeepAt(Frame, End, -Run.Direction, 0.0);
				const double Ahead = KeepAt(Frame, End, Run.Direction, 0.0);
				if (Behind > 0.0 || Ahead > 0.0)
				{
					Kept.AddUnique({ Along - Behind, Along + Ahead });
				}
			}
		}
		Kept.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
		return Kept;
	}

	TArray<FLoopRun> LoopRunsOf(const FDreamCityFillFrame& Frame)
	{
		TArray<FLoopRun> Runs;
		const TArray<FVector2D>& Ring = Frame.Polygon;
		const int32 Num = Ring.Num();
		const auto At = [&Ring, Num](const int32 Index) -> const FVector2D& { return Ring[((Index % Num) + Num) % Num]; };
		const auto IsCorner = [&At](const int32 Index)
		{
			const FVector2D In = At(Index) - At(Index - 1);
			const FVector2D Out = At(Index + 1) - At(Index);
			if (In.IsNearlyZero() || Out.IsNearlyZero())
			{
				return false;
			}
			return FMath::Abs(FMath::Atan2(Cross(In, Out), FVector2D::DotProduct(In, Out))) > LoopCorner;
		};
		// From the corner at or after the point nearest the anchor; all round from that point where there is none.
		int32 Nearest = 0;
		for (int32 Index = 1; Index < Num; ++Index)
		{
			if (FVector2D::DistSquared(Ring[Index], Frame.Anchor) < FVector2D::DistSquared(Ring[Nearest], Frame.Anchor))
			{
				Nearest = Index;
			}
		}
		int32 First = Nearest;
		for (int32 Step = 0; Step < Num; ++Step)
		{
			if (IsCorner(Nearest + Step))
			{
				First = Nearest + Step;
				break;
			}
		}
		int32 From = First;
		while (From < First + Num)
		{
			int32 To = From + 1;
			while (To < First + Num && !IsCorner(To))
			{
				// Bending too far off the chord to the next point parts the run at this one.
				const FVector2D A = At(From);
				const FVector2D B = At(To + 1);
				bool bBends = false;
				for (int32 Between = From + 1; Between <= To && !bBends; ++Between)
				{
					bBends = FVector2D::Distance(At(Between), NearestOnSegment(A, B, At(Between))) > LoopBend;
				}
				if (bBends)
				{
					break;
				}
				++To;
			}
			const FVector2D A = At(From);
			const FVector2D B = At(To);
			if (FVector2D::Distance(A, B) > 1.0)
			{
				FLoopRun& Run = Runs.AddDefaulted_GetRef();
				Run.Index = Runs.Num() - 1;
				Run.Start = A;
				Run.Direction = (B - A).GetSafeNormal();
				Run.Length = FVector2D::Distance(A, B);
				// The road nearest its middle.
				const FVector2D Middle = (A + B) * 0.5;
				double Best = TNumericLimits<double>::Max();
				for (const FDreamCityFillStreet& Street : Frame.Streets)
				{
					if (Street.Line.Num() >= 2)
					{
						const double Distance = DreamCityGeometry::ClosestOnPolyline(Middle, Street.Line, false).Distance;
						if (Distance < Best)
						{
							Best = Distance;
							Run.Reach = Street.Reach;
						}
					}
				}
			}
			From = To;
		}
		return Runs;
	}

	/** A lane's U: off the road at Base0, Depth in, along to Base1 and back, its turns Radius round. Its legs start a
	 *  little outside the road's middle, to be cut where they cross it. */
	TArray<FVector2D> LoopLane(const FVector2D& Base0, const FVector2D& Base1, const FVector2D& Along, const FVector2D& In, const double Depth, const double Radius)
	{
		constexpr int32 TurnSteps = 4;
		constexpr double Outside = 300.0;
		TArray<FVector2D> Points;
		Points.Add(Base0 - In * Outside);
		const FVector2D Turn0 = Base0 + In * (Depth - Radius) + Along * Radius;
		for (int32 Step = 0; Step <= TurnSteps; ++Step)
		{
			const double Angle = UE_DOUBLE_HALF_PI * Step / TurnSteps;
			Points.Add(Turn0 + (Along * -FMath::Cos(Angle) + In * FMath::Sin(Angle)) * Radius);
		}
		const FVector2D Turn1 = Base1 + In * (Depth - Radius) - Along * Radius;
		for (int32 Step = 0; Step <= TurnSteps; ++Step)
		{
			const double Angle = UE_DOUBLE_HALF_PI * Step / TurnSteps;
			Points.Add(Turn1 + (Along * FMath::Sin(Angle) + In * FMath::Cos(Angle)) * Radius);
		}
		Points.Add(Base1 - In * Outside);
		return Points;
	}

	/** Points along a polyline, Step apart, its ends included. */
	TArray<FVector2D> Samples(const TArray<FVector2D>& Line, const double Step)
	{
		TArray<FVector2D> Out;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const int32 Count = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(Line[Index], Line[Index + 1]) / Step));
			for (int32 Sample = 0; Sample < Count; ++Sample)
			{
				Out.Add(FMath::Lerp(Line[Index], Line[Index + 1], double(Sample) / Count));
			}
		}
		if (!Line.IsEmpty())
		{
			Out.Add(Line.Last());
		}
		return Out;
	}
}

FDreamCityFillResult FillLoop(const FDreamCityFillFrame& Frame, const FDreamCityLoopSettings& Settings)
{
	using namespace DreamCityFillsPrivate;

	FDreamCityFillResult Result;
	if (Frame.Polygon.Num() < 3 || Settings.Depth <= 0 || Settings.Span <= 0)
	{
		return Result;
	}
	const FFillRegion Region = RegionOf(Frame);
	TArray<FLoopRun> Runs = LoopRunsOf(Frame);
	Runs.Sort([](const FLoopRun& A, const FLoopRun& B)
	{
		const int64 ReachA = FMath::RoundToInt64(A.Reach / 10.0);
		const int64 ReachB = FMath::RoundToInt64(B.Reach / 10.0);
		if (ReachA != ReachB)
		{
			return ReachA < ReachB;
		}
		const int64 LengthA = FMath::RoundToInt64(A.Length / 10.0);
		const int64 LengthB = FMath::RoundToInt64(B.Length / 10.0);
		return LengthA != LengthB ? LengthA > LengthB : A.Index < B.Index;
	});

	// Each lane laid: its points, and the ground it holds between it and its road, as far out as a road of the fill needs.
	struct FLaid
	{
		TArray<FVector2D> Samples;
		TArray<FVector2D> Held;
	};
	TArray<FLaid> Laid;
	const double Room = Frame.Room;
	const double Ends = Room + 200.0;
	const double Gap = Settings.Depth;
	for (const FLoopRun& Run : Runs)
	{
		const double FromStart = KeepAt(Frame, Run.Start, Run.Direction, Ends);
		const double FromEnd = KeepAt(Frame, Run.Start + Run.Direction * Run.Length, -Run.Direction, Ends);
		const double Usable = Run.Length - FromStart - FromEnd;
		if (Run.Reach < 0.0 || Usable < Settings.MinSpan)
		{
			continue;
		}
		int32 Count = FMath::Max(1, FMath::CeilToInt32((Usable + Gap) / (Settings.Span + Gap)));
		while (Count > 1 && (Usable - (Count - 1) * Gap) / Count < Settings.MinSpan)
		{
			--Count;
		}
		const double Each = (Usable - (Count - 1) * Gap) / Count;
		const FVector2D In(-Run.Direction.Y, Run.Direction.X);
		const TArray<TPair<double, double>> Kept = KeptAlong(Frame, Run);
		for (int32 Lane = 0; Lane < Count; ++Lane)
		{
			// Nor does a leg stand nearer a junction along the road than the road keeps from it: one that would is drawn back to
			// the edge of what is kept, toward the other leg, and a lane left shorter than MinSpan is not laid.
			const double Laid0 = FromStart + Lane * (Each + Gap);
			double Leg0 = Laid0;
			double Leg1 = Laid0 + Each;
			for (const TPair<double, double>& Around : Kept)
			{
				Leg0 = Leg0 > Around.Key && Leg0 < Around.Value ? Around.Value : Leg0;
			}
			for (int32 Index = Kept.Num() - 1; Index >= 0; --Index)
			{
				Leg1 = Leg1 > Kept[Index].Key && Leg1 < Kept[Index].Value ? Kept[Index].Key : Leg1;
			}
			const bool bDrawn = Leg0 != Laid0 || Leg1 != Laid0 + Each;
			const double Width = bDrawn ? Leg1 - Leg0 : Each;
			if (bDrawn && Width < Settings.MinSpan)
			{
				continue;
			}
			const FVector2D Base0 = Run.Start + Run.Direction * Leg0;
			const FVector2D Base1 = Base0 + Run.Direction * Width;
			// As deep as the block allows, down to half the depth asked, and never so shallow it runs beside its road.
			for (double Depth = Settings.Depth; Depth >= Settings.Depth * 0.5 - 1.0 && Depth >= Room - 1.0; Depth -= Settings.Depth * 0.125)
			{
				const double Radius = FMath::Min3(Settings.Radius, Depth * 0.5, Width * 0.5);
				TArray<FVector2D> Points = LoopLane(Base0, Base1, Run.Direction, In, Depth, Radius);
				const TArray<FVector2D> Checks = Samples(Points, LoopStep);
				const TArray<FVector2D> Held = {
					Base0 - Run.Direction * Room - In * Room, Base1 + Run.Direction * Room - In * Room,
					Base1 + Run.Direction * Room + In * (Depth + Room), Base0 - Run.Direction * Room + In * (Depth + Room) };
				bool bFits = true;
				for (const FVector2D& Point : Checks)
				{
					const double Deep = FVector2D::DotProduct(Point - Run.Start, In);
					if (Deep <= 1.0)
					{
						continue;
					}
					// As far from the block's edge as a road needs; nearer its own road, no nearer anything else than to that,
					// so a leg by a sharp corner does not run along the road beside.
					const double Clear = Deep >= Room - 1.0 ? Room : Deep - LoopBend - 50.0;
					if (!InsideRings(Region.Rings, Point) || DistanceToOutline(Region.Rings, Point) < Clear)
					{
						bFits = false;
						break;
					}
					for (const FLaid& Other : Laid)
					{
						if (DreamCityGeometry::PointInRing(Point, Other.Held))
						{
							bFits = false;
							break;
						}
					}
					if (!bFits)
					{
						break;
					}
				}
				for (int32 Other = 0; Other < Laid.Num() && bFits; ++Other)
				{
					bFits = !Laid[Other].Samples.ContainsByPredicate([&Held](const FVector2D& Point) { return DreamCityGeometry::PointInRing(Point, Held); });
				}
				if (!bFits)
				{
					continue;
				}
				// Its legs cut where they leave the block, on its road.
				for (const bool bLast : { false, true })
				{
					const FVector2D Inner = bLast ? Points.Last(1) : Points[1];
					for (const TPair<double, double>& Span : InsideSpans(Region.Rings, Inner, -In))
					{
						if (Span.Key <= 0.0 && Span.Value >= 0.0)
						{
							(bLast ? Points.Last() : Points[0]) = Inner - In * Span.Value;
						}
					}
				}
				FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
				Builder.Text(TEXT("loop")).Id(Frame.Face).Int(Run.Index).Int(Lane);
				FDreamCityFillRoad& Road = Result.Roads.AddDefaulted_GetRef();
				Road.ParentEdge = Builder.Build();
				Road.Recipe = Builder.Recipe();
				Road.Class = Settings.Class;
				Road.Points = MoveTemp(Points);
				Laid.Add({ Checks, Held });
				break;
			}
		}
	}
	Result.Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
	return Result;
}

namespace DreamCity
{
	FDreamCityFillFrame FillFrameOf(const FDreamCityNetwork& Network, const FDreamCityBlock& Block, const FDreamCityId& District, const uint64 DistrictSeed,
		const bool bRecordRecipes, const int32 Part)
	{
		FDreamCityFillFrame Frame;
		Frame.District = District;
		Frame.Face = Block.Id;
		Frame.Seed = SeedFor(DistrictSeed, Block.Id);
		Frame.bRecordRecipes = bRecordRecipes;
		Frame.Centroid = Block.Centroid;
		Frame.Area = Block.Area;
		if (Block.Shape.IsValidIndex(Part))
		{
			const FDreamCityArea& Shape = Block.Shape[Part];
			Frame.Polygon = Shape.Outer.Points;
			for (const FDreamCityRing& Hole : Shape.Holes)
			{
				Frame.Holes.Add(Hole.Points);
			}
			// A block of one part with no hole is asked at its own centroid, to the last bit; any other at its part's outline's,
			// which no hole moves -- a ring round a square in it grown or shrunk turns no grid in it -- by its part's area.
			if (Block.Shape.Num() > 1 || !Shape.Holes.IsEmpty())
			{
				Frame.Centroid = DreamCityGeometry::Centroid(Shape.Outer.Points);
				Frame.Area = DreamCityGeometry::SignedArea(Shape.Outer.Points);
				for (const FDreamCityRing& Hole : Shape.Holes)
				{
					Frame.Area -= FMath::Abs(DreamCityGeometry::SignedArea(Hole.Points));
				}
			}
		}
		for (const FDreamCityBlockSide& Side : Block.Sides)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Side.SubEdge];
			FDreamCityFillStreet& Street = Frame.Streets.AddDefaulted_GetRef();
			for (const FVector& Point : Edge.Points)
			{
				Street.Line.Add(FVector2D(Point));
			}
			// The boundary, water and walls are no roads to leave by.
			const bool bRoad = !Network.ParentEdges.IsValidIndex(Edge.ParentIndex) || Network.ParentEdges[Edge.ParentIndex].Kind == EDreamCityRoadKind::Road;
			Street.Reach = bRoad ? Edge.Width * 0.5 + FMath::Max(Edge.Sidewalk, 0.0) : -1.0;
		}

		// The sides the anchor and the axis are taken from: those along the part's outline. A ring of roads loose inside the block
		// is a hole, and whatever a hand does to it -- a square grown or shrunk -- moves no grid round it; another part's sides
		// are that part's. Where none is found along it, as a part the union moved off its roads would leave, every side.
		TArray<const FDreamCityBlockSide*> Outline;
		if (Frame.Polygon.Num() >= 3)
		{
			constexpr double OnOutline = 10.0;
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				const TArray<FVector>& Points = Network.SubEdges[Side.SubEdge].Points;
				if (Points.Num() < 2)
				{
					continue;
				}
				const int32 Middle = (Points.Num() - 1) / 2;
				const FVector2D Probe = (FVector2D(Points[Middle]) + FVector2D(Points[Middle + 1])) * 0.5;
				if (DreamCityGeometry::ClosestOnPolyline(Probe, Frame.Polygon, /*bClosed=*/true).Distance <= OnOutline)
				{
					Outline.Add(&Side);
				}
			}
		}
		if (Outline.IsEmpty())
		{
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				Outline.Add(&Side);
			}
		}

		// The anchor: the outline's node with the smallest identity.
		int32 Anchor = INDEX_NONE;
		for (const FDreamCityBlockSide* Side : Outline)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Side->SubEdge];
			for (const int32 Node : { Edge.StartNode, Edge.EndNode })
			{
				if (Anchor == INDEX_NONE || Network.Nodes[Node].Id < Network.Nodes[Anchor].Id)
				{
					Anchor = Node;
				}
			}
		}
		if (Anchor == INDEX_NONE)
		{
			return Frame;
		}
		Frame.Anchor = FVector2D(Network.Nodes[Anchor].Position);
		// A part past the first is a block of its own to its fill: its identity the block's and its anchor's, its seed from that.
		if (Part > 0)
		{
			Frame.Face = FDreamCityIdBuilder(EDreamCityIdKind::Face).Id(Block.Id).Text(TEXT("part")).Id(Network.Nodes[Anchor].Id).Build();
			Frame.Seed = SeedFor(DistrictSeed, Frame.Face);
		}

		// The axis: along the outline's road with the smallest parent edge leaving the anchor -- toward its next junction where a
		// hand bent it or moved one of its junctions, not along the first stretch the hand gave it.
		const FDreamCitySubEdge* Best = nullptr;
		for (const FDreamCityBlockSide* Side : Outline)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Side->SubEdge];
			if ((Edge.StartNode == Anchor || Edge.EndNode == Anchor) && (!Best || Edge.Parent < Best->Parent || (Edge.Parent == Best->Parent && Edge.Id < Best->Id)))
			{
				Best = &Edge;
			}
		}
		if (Best && Best->Points.Num() >= 2)
		{
			const bool bFromStart = Best->StartNode == Anchor;
			const FVector2D From(bFromStart ? Best->Points[0] : Best->Points.Last());
			FVector2D To(bFromStart ? Best->Points[1] : Best->Points.Last(1));
			// Held (FDreamCityParentEdge::bHeld): its chord.
			if (Network.ParentEdges.IsValidIndex(Best->ParentIndex) && Network.ParentEdges[Best->ParentIndex].bHeld)
			{
				To = FVector2D(bFromStart ? Best->Points.Last() : Best->Points[0]);
			}
			Frame.Axis = (To - From).GetSafeNormal();
		}
		return Frame;
	}
}

void DreamCity::JoinFillEnds(const FDreamCityFillFrame& Frame, FDreamCityFillResult& Result, const double Reach)
{
	using namespace DreamCityFillsPrivate;

	// An end this near a road is on it.
	constexpr double Touch = 1.0;
	const FFillRegion Region = RegionOf(Frame);
	// The streets along obstacles are MeetObstacles', laid after this: a kept one is no road of the fill's here.
	const auto Joins = [&Result](const int32 Road) { return !Result.Roads[Road].Along.IsValid(); };
	for (int32 Road = 0; Road < Result.Roads.Num(); ++Road)
	{
		for (const bool bLast : { false, true })
		{
			// A road drawn by hand ends where the hand put it, met to the block's edge as kept roads are (DreamCityKeptStreets.h).
			TArray<FVector2D>& Points = Result.Roads[Road].Points;
			if (Points.Num() < 2 || !Joins(Road) || Result.Roads[Road].bDrawnNew || (bLast ? Result.Roads[Road].bEndHeld : Result.Roads[Road].bStartHeld))
			{
				continue;
			}
			const int32 EndIndex = bLast ? Points.Num() - 1 : 0;
			const FVector2D End = Points[EndIndex];
			const FVector2D Before = Points[bLast ? EndIndex - 1 : 1];

			// The nearest place it could be joined to, unless it is joined already.
			double Nearest = TNumericLimits<double>::Max();
			FVector2D Target = End;
			bool bJoined = false;
			const auto Consider = [&End, &Nearest, &Target, &bJoined](const FVector2D& A, const FVector2D& B)
			{
				const FVector2D Point = NearestOnSegment(A, B, End);
				const double Distance = FVector2D::Distance(End, Point);
				bJoined |= Distance <= Touch;
				if (Distance < Nearest)
				{
					Nearest = Distance;
					Target = Point;
				}
			};
			// The block's roads, round it and its holes; an end at an obstacle is MeetObstacles' to settle.
			for (int32 Ring = 0; Ring < Region.Rings.Num(); ++Ring)
			{
				const TArray<FVector2D>& Edges = Region.Rings[Ring];
				for (int32 Index = 0; Index < Edges.Num(); ++Index)
				{
					const FVector2D& A = Edges[Index];
					const FVector2D& B = Edges[(Index + 1) % Edges.Num()];
					if (Region.Along[Ring][Index] == INDEX_NONE)
					{
						Consider(A, B);
					}
					else
					{
						bJoined |= FVector2D::Distance(End, NearestOnSegment(A, B, End)) <= Touch;
					}
				}
			}
			for (int32 Other = 0; Other < Result.Roads.Num(); ++Other)
			{
				const TArray<FVector2D>& OtherPoints = Result.Roads[Other].Points;
				for (int32 Index = 1; Other != Road && Joins(Other) && Index < OtherPoints.Num(); ++Index)
				{
					Consider(OtherPoints[Index - 1], OtherPoints[Index]);
				}
			}
			if (bJoined || Nearest > Reach || (Points.Num() == 2 && FVector2D::Distance(Before, Target) < Touch))
			{
				continue;
			}

			// What is added is not across another road.
			bool bCrosses = false;
			for (int32 Other = 0; Other < Result.Roads.Num() && !bCrosses; ++Other)
			{
				const TArray<FVector2D>& OtherPoints = Result.Roads[Other].Points;
				for (int32 Index = 1; Other != Road && Joins(Other) && Index < OtherPoints.Num() && !bCrosses; ++Index)
				{
					double T = 0;
					double U = 0;
					bCrosses = SegmentCross(End, Target, OtherPoints[Index - 1], OtherPoints[Index], T, U);
				}
			}
			if (!bCrosses)
			{
				Points[EndIndex] = Target;
			}
		}
	}

	// Ends on the block's roads nearer each other than two roads need side by side meet at one place on them, halfway
	// between, the nearest two first: one junction there, not two whose surfaces run into each other.
	if (Frame.Room <= 0)
	{
		return;
	}
	struct FEnd
	{
		int32 Road = INDEX_NONE;
		bool bLast = false;
	};
	TArray<FEnd> Ends;
	for (int32 Road = 0; Road < Result.Roads.Num(); ++Road)
	{
		if (Result.Roads[Road].bClosed || Result.Roads[Road].Points.Num() < 2 || !Joins(Road) || Result.Roads[Road].bDrawnNew)
		{
			continue;
		}
		for (const bool bLast : { false, true })
		{
			if (Region.ToRoads(bLast ? Result.Roads[Road].Points.Last() : Result.Roads[Road].Points[0]) <= Touch)
			{
				Ends.Add({ Road, bLast });
			}
		}
	}
	const auto PointOf = [&Result](const FEnd& End) -> FVector2D& { return End.bLast ? Result.Roads[End.Road].Points.Last() : Result.Roads[End.Road].Points[0]; };
	TArray<TTuple<double, int32, int32>> Pairs;
	for (int32 First = 0; First < Ends.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Ends.Num(); ++Second)
		{
			const double Apart = FVector2D::Distance(PointOf(Ends[First]), PointOf(Ends[Second]));
			if (Ends[First].Road != Ends[Second].Road && Apart > Touch && Apart < Frame.Room)
			{
				Pairs.Emplace(Apart, First, Second);
			}
		}
	}
	Pairs.StableSort([](const TTuple<double, int32, int32>& X, const TTuple<double, int32, int32>& Y) { return X.Get<0>() < Y.Get<0>(); });
	TArray<bool> Met;
	Met.Init(false, Ends.Num());
	// Ends that meet already are one junction, and none of them is taken off it to meet another: joined again, ends stay
	// as they were joined.
	for (int32 First = 0; First < Ends.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Ends.Num(); ++Second)
		{
			if (Ends[First].Road != Ends[Second].Road && FVector2D::Distance(PointOf(Ends[First]), PointOf(Ends[Second])) <= Touch)
			{
				Met[First] = Met[Second] = true;
			}
		}
	}
	const auto Length = [&Result](const int32 Road)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Result.Roads[Road].Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(Result.Roads[Road].Points[Index - 1], Result.Roads[Road].Points[Index]);
		}
		return Sum;
	};
	// The way a road comes to an end, from the point before it.
	const auto Arriving = [&Result](const FEnd& End, const FVector2D& At)
	{
		const TArray<FVector2D>& Points = Result.Roads[End.Road].Points;
		return (At - (End.bLast ? Points.Last(1) : Points[1])).GetSafeNormal();
	};
	for (const TTuple<double, int32, int32>& Pair : Pairs)
	{
		const FEnd& First = Ends[Pair.Get<1>()];
		const FEnd& Second = Ends[Pair.Get<2>()];
		const FVector2D Middle = (PointOf(First) + PointOf(Second)) * 0.5;
		// Not two that would come to it side by side, and run together before they meet; nor a road no longer than the room.
		if (Met[Pair.Get<1>()] || Met[Pair.Get<2>()] || Length(First.Road) < Frame.Room || Length(Second.Road) < Frame.Room
			|| FMath::Abs(FVector2D::DotProduct(Arriving(First, Middle), Arriving(Second, Middle))) > FMath::Cos(FMath::DegreesToRadians(30.0)))
		{
			continue;
		}
		Met[Pair.Get<1>()] = Met[Pair.Get<2>()] = true;
		// On the nearest of the block's roads to it.
		FVector2D Place = Middle;
		double Best = TNumericLimits<double>::Max();
		for (int32 Ring = 0; Ring < Region.Rings.Num(); ++Ring)
		{
			for (int32 Index = 0; Index < Region.Rings[Ring].Num(); ++Index)
			{
				if (Region.Along[Ring][Index] != INDEX_NONE)
				{
					continue;
				}
				const FVector2D On = NearestOnSegment(Region.Rings[Ring][Index], Region.Rings[Ring][(Index + 1) % Region.Rings[Ring].Num()], Middle);
				if (FVector2D::Distance(On, Middle) < Best)
				{
					Best = FVector2D::Distance(On, Middle);
					Place = On;
				}
			}
		}
		PointOf(Ends[Pair.Get<1>()]) = Place;
		PointOf(Ends[Pair.Get<2>()]) = Place;
	}
}

void DreamCity::MeetObstacles(const FDreamCityFillFrame& Frame, FDreamCityFillResult& Result)
{
	using namespace DreamCityFillsPrivate;

	if (Frame.Obstacles.IsEmpty() || Result.Roads.IsEmpty())
	{
		return;
	}
	const FFillRegion Region = RegionOf(Frame);
	// A point this near a road, or an obstacle's edge, is on it.
	constexpr double Touch = 1.0;

	// The stretches of the edge along an obstacle: each run of a ring's edges along the same obstacle, or a whole ring.
	struct FStretch
	{
		int32 Obstacle = INDEX_NONE;
		TArray<FVector2D> Points;
		bool bClosed = false;
	};
	TArray<FStretch> Stretches;
	for (int32 Ring = 0; Ring < Region.Rings.Num(); ++Ring)
	{
		const TArray<FVector2D>& Points = Region.Rings[Ring];
		const TArray<int32>& Along = Region.Along[Ring];
		const int32 Num = Points.Num();
		// Counted from where what an edge runs along changes, so no stretch is broken where the ring closes.
		int32 Start = INDEX_NONE;
		for (int32 Index = 0; Index < Num && Start == INDEX_NONE; ++Index)
		{
			if (Along[Index] != Along[(Index + Num - 1) % Num])
			{
				Start = Index;
			}
		}
		if (Start == INDEX_NONE)
		{
			if (Num >= 3 && Along[0] != INDEX_NONE)
			{
				Stretches.Add({ Along[0], Points, true });
			}
			continue;
		}
		for (int32 Step = 0; Step < Num;)
		{
			const int32 First = (Start + Step) % Num;
			int32 Count = 1;
			while (Step + Count < Num && Along[(First + Count) % Num] == Along[First])
			{
				++Count;
			}
			if (Along[First] != INDEX_NONE)
			{
				FStretch& Stretch = Stretches.AddDefaulted_GetRef();
				Stretch.Obstacle = Along[First];
				for (int32 Point = 0; Point <= Count; ++Point)
				{
					Stretch.Points.Add(Points[(First + Point) % Num]);
				}
			}
			Step += Count;
		}
	}
	if (Stretches.IsEmpty())
	{
		return;
	}

	const auto Near = [](const TArray<FVector2D>& Points, const bool bClosed, const FVector2D& Point)
	{
		const int32 Edges = bClosed ? Points.Num() : Points.Num() - 1;
		for (int32 Index = 0; Index < Edges; ++Index)
		{
			if (FVector2D::Distance(Point, NearestOnSegment(Points[Index], Points[(Index + 1) % Points.Num()], Point)) <= Touch)
			{
				return true;
			}
		}
		return false;
	};
	// Whether a point is on one of the block's roads, round it or round its holes.
	const auto OnBlockRoad = [&Region](const FVector2D& Point)
	{
		for (int32 Ring = 0; Ring < Region.Rings.Num(); ++Ring)
		{
			const TArray<FVector2D>& Points = Region.Rings[Ring];
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				if (Region.Along[Ring][Index] == INDEX_NONE
					&& FVector2D::Distance(Point, NearestOnSegment(Points[Index], Points[(Index + 1) % Points.Num()], Point)) <= Touch)
				{
					return true;
				}
			}
		}
		return false;
	};
	const auto StretchAt = [&Stretches, &Near](const FVector2D& Point)
	{
		for (int32 Stretch = 0; Stretch < Stretches.Num(); ++Stretch)
		{
			if (Near(Stretches[Stretch].Points, Stretches[Stretch].bClosed, Point))
			{
				return Stretch;
			}
		}
		return int32(INDEX_NONE);
	};

	// Beside a stretch of a frontage the fill's roads reach, a street along it is to run, of the fill's class: the fill's other
	// roads keep off its middle as two of its roads keep apart (twice Frame.Reach), unless they cross to it. A run of a road
	// that near such a stretch, and not ending the road on it or on one of the block's roads, is taken out -- the whole road
	// where all of it lies so -- and an end that leaves there is carried on to the stretch the way the road runs, or straight to
	// its nearest point where that way misses it. A road that comes nowhere so near is left as the fill laid it, to the bit,
	// and so is one that runs across that room to the stretch; a part after the first that a taken run leaves is numbered after
	// it. A stretch no road reaches has no street along it, and nothing is kept off it.
	if (Frame.Reach > 0)
	{
		const double Within = 2.0 * Frame.Reach;
		TArray<int32> Frontages;
		for (int32 Stretch = 0; Stretch < Stretches.Num(); ++Stretch)
		{
			const FStretch& Each = Stretches[Stretch];
			if (!Frame.Obstacles[Each.Obstacle].bFrontage || Each.Points.Num() < 2)
			{
				continue;
			}
			const bool bReached = Result.Roads.ContainsByPredicate([&Each, &Near, &OnBlockRoad](const FDreamCityFillRoad& Road)
			{
				return !Road.bClosed && Road.Points.Num() >= 2 && ((!OnBlockRoad(Road.Points[0]) && Near(Each.Points, Each.bClosed, Road.Points[0]))
					|| (!OnBlockRoad(Road.Points.Last()) && Near(Each.Points, Each.bClosed, Road.Points.Last())));
			});
			if (bReached)
			{
				Frontages.Add(Stretch);
			}
		}
		const auto OnFrontage = [&Stretches, &Frontages, &Near](const FVector2D& Point)
		{
			return Frontages.ContainsByPredicate([&Stretches, &Near, &Point](const int32 Stretch) { return Near(Stretches[Stretch].Points, Stretches[Stretch].bClosed, Point); });
		};
		// The frontage nearest a point, and where it is carried on to that from there, going Way.
		const auto OnTo = [&Stretches, &Frontages, Within](const FVector2D& Point, const FVector2D& Way)
		{
			int32 Nearest = Frontages[0];
			double Best = TNumericLimits<double>::Max();
			for (const int32 Stretch : Frontages)
			{
				const double Distance = FVector2D::Distance(Point, NearestOnLine(Stretches[Stretch].Points, Stretches[Stretch].bClosed, Point));
				if (Distance < Best)
				{
					Best = Distance;
					Nearest = Stretch;
				}
			}
			const FStretch& Line = Stretches[Nearest];
			const double Along = RayToLine(Point, Way, 2.0 * Within, Line.Points, Line.bClosed);
			return Along >= 0.0 ? Point + Way * Along : NearestOnLine(Line.Points, Line.bClosed, Point);
		};
		TArray<FDreamCityFillRoad> Laid;
		for (FDreamCityFillRoad& Road : Result.Roads)
		{
			if (Frontages.IsEmpty() || Road.bClosed || Road.Along.IsValid() || Road.bDrawn || Road.bHeld || Road.Points.Num() < 2)
			{
				Laid.Add(MoveTemp(Road));
				continue;
			}
			const TArray<FVector2D>& Points = Road.Points;
			TArray<double> At = { 0.0 };
			for (int32 Index = 1; Index < Points.Num(); ++Index)
			{
				At.Add(At.Last() + FVector2D::Distance(Points[Index - 1], Points[Index]));
			}
			const double Length = At.Last();
			// Where it runs that near a frontage, as lengths along it, joined where they meet.
			TArray<TPair<double, double>> Spans;
			for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
			{
				for (const int32 Stretch : Frontages)
				{
					const TArray<FVector2D>& Line = Stretches[Stretch].Points;
					const int32 Edges = Stretches[Stretch].bClosed ? Line.Num() : Line.Num() - 1;
					for (int32 Edge = 0; Edge < Edges; ++Edge)
					{
						double From = 0.0;
						double To = 0.0;
						if (NearSpan(Points[Index], Points[Index + 1], Line[Edge], Line[(Edge + 1) % Line.Num()], Within, From, To))
						{
							const double Span = At[Index + 1] - At[Index];
							Spans.Emplace(At[Index] + From * Span, At[Index] + To * Span);
						}
					}
				}
			}
			Spans.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
			TArray<TPair<double, double>> Runs;
			for (const TPair<double, double>& Span : Spans)
			{
				if (!Runs.IsEmpty() && Span.Key <= Runs.Last().Value + Touch)
				{
					Runs.Last().Value = FMath::Max(Runs.Last().Value, Span.Value);
				}
				else
				{
					Runs.Add(Span);
				}
			}
			// A run that ends the road on the frontage or a block road -- or at an end a hand holds -- stays; any other goes.
			const bool bStartStays = Road.bStartHeld || OnFrontage(Points[0]) || OnBlockRoad(Points[0]);
			const bool bEndStays = Road.bEndHeld || OnFrontage(Points.Last()) || OnBlockRoad(Points.Last());
			TArray<TPair<double, double>> Taken;
			for (const TPair<double, double>& Run : Runs)
			{
				const bool bAtStart = Run.Key <= Touch;
				const bool bAtEnd = Run.Value >= Length - Touch;
				const bool bStays = bAtStart && bAtEnd ? bStartStays && bEndStays : bAtStart ? bStartStays : bAtEnd && bEndStays;
				if (!bStays)
				{
					Taken.Add(Run);
				}
			}
			if (Taken.IsEmpty())
			{
				Laid.Add(MoveTemp(Road));
				continue;
			}
			// The point a length along it -- either end as it is -- and the way it runs there.
			const auto PointAt = [&Points, &At, Length](const double Along, FVector2D& OutWay)
			{
				int32 Index = 0;
				while (Index + 2 < Points.Num() && At[Index + 1] < Along)
				{
					++Index;
				}
				const double Span = At[Index + 1] - At[Index];
				OutWay = (Points[Index + 1] - Points[Index]).GetSafeNormal();
				if (Along <= Touch || Along >= Length - Touch)
				{
					return Along <= Touch ? Points[0] : Points.Last();
				}
				return Span > 0.0 ? FMath::Lerp(Points[Index], Points[Index + 1], FMath::Clamp((Along - At[Index]) / Span, 0.0, 1.0)) : Points[Index];
			};
			int32 Part = 0;
			const auto LayPart = [&](const double Begin, const bool bBeginTaken, const double Finish, const bool bFinishTaken)
			{
				// A piece left between two runs taken, shorter than the room it keeps, goes with them.
				if (Finish - Begin <= Touch || (bBeginTaken && bFinishTaken && Finish - Begin < Within))
				{
					return;
				}
				FVector2D BeginWay;
				FVector2D FinishWay;
				TArray<FVector2D> Piece = { PointAt(Begin, BeginWay) };
				for (int32 Index = 0; Index < Points.Num(); ++Index)
				{
					if (At[Index] > Begin + Touch && At[Index] < Finish - Touch)
					{
						Piece.Add(Points[Index]);
					}
				}
				Piece.Add(PointAt(Finish, FinishWay));
				if (bBeginTaken)
				{
					const FVector2D To = OnTo(Piece[0], -BeginWay);
					if (FVector2D::Distance(To, Piece[0]) > Touch)
					{
						Piece.Insert(To, 0);
					}
				}
				if (bFinishTaken)
				{
					const FVector2D To = OnTo(Piece.Last(), FinishWay);
					if (FVector2D::Distance(To, Piece.Last()) > Touch)
					{
						Piece.Add(To);
					}
				}
				FDreamCityFillRoad& Out = Laid.Add_GetRef(Road);
				Out.Points = MoveTemp(Piece);
				Out.bStartHeld = Road.bStartHeld && !bBeginTaken && Begin <= Touch;
				Out.bEndHeld = Road.bEndHeld && !bFinishTaken && Finish >= Length - Touch;
				if (Part > 0)
				{
					FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
					Builder.Text(TEXT("beside")).Id(Road.ParentEdge).Int(Part);
					Out.ParentEdge = Builder.Build();
					Out.Recipe = Builder.Recipe();
				}
				++Part;
			};
			double From = 0.0;
			bool bFromTaken = false;
			for (const TPair<double, double>& Run : Taken)
			{
				LayPart(From, bFromTaken, Run.Key, true);
				From = Run.Value;
				bFromTaken = true;
			}
			LayPart(From, bFromTaken, Length, false);
		}
		Result.Roads = MoveTemp(Laid);
	}

	// What reaches each stretch; and the ends at an obstacle with no frontage, to be taken back.
	TArray<FDreamCityFillRoad>& Roads = Result.Roads;
	TArray<TArray<int32>> Reaching;
	Reaching.SetNum(Stretches.Num());
	TArray<TPair<int32, bool>> Hanging;
	for (int32 Road = 0; Road < Roads.Num(); ++Road)
	{
		if (Roads[Road].bClosed || Roads[Road].Points.Num() < 2)
		{
			continue;
		}
		for (const bool bLast : { false, true })
		{
			const FVector2D End = bLast ? Roads[Road].Points.Last() : Roads[Road].Points[0];
			const int32 Stretch = OnBlockRoad(End) ? INDEX_NONE : StretchAt(End);
			if (Stretch == INDEX_NONE)
			{
				continue;
			}
			if (Frame.Obstacles[Stretches[Stretch].Obstacle].bFrontage)
			{
				Reaching[Stretch].AddUnique(Road);
			}
			else
			{
				Hanging.Emplace(Road, bLast);
			}
		}
	}

	// A street along all of each stretch of a frontage the fill's roads reach, unless one runs along it already: a street kept
	// as a fill laid it before, which this is the fill's again.
	TSet<FDreamCityId> Taken;
	for (const FDreamCityFillRoad& Road : Roads)
	{
		if (Road.Along.IsValid())
		{
			Taken.Add(Road.ParentEdge);
		}
	}
	for (int32 Stretch = 0; Stretch < Stretches.Num(); ++Stretch)
	{
		const FDreamCityId& Ground = Frame.Obstacles[Stretches[Stretch].Obstacle].Id;
		const bool bLaid = Roads.ContainsByPredicate([&Stretches, Stretch, &Ground, &Near](const FDreamCityFillRoad& Road)
		{
			return Road.Along == Ground && Road.Points.Num() >= 2 && Near(Stretches[Stretch].Points, Stretches[Stretch].bClosed, Road.Points[Road.Points.Num() / 2]);
		});
		if (Reaching[Stretch].IsEmpty() || bLaid)
		{
			continue;
		}
		int32 First = Reaching[Stretch][0];
		for (const int32 Road : Reaching[Stretch])
		{
			if (Roads[Road].ParentEdge < Roads[First].ParentEdge)
			{
				First = Road;
			}
		}
		FDreamCityIdBuilder Builder(EDreamCityIdKind::Edge, Frame.District, Frame.bRecordRecipes);
		Builder.Text(TEXT("frontage")).Id(Frame.Face).Id(Frame.Obstacles[Stretches[Stretch].Obstacle].Id).Id(Roads[First].ParentEdge);
		FDreamCityId Id = Builder.Build();
		// Two stretches of one obstacle the same road reaches first, as either side of a ground it runs between: counted on.
		for (int32 Again = 1; Taken.Contains(Id); ++Again)
		{
			Builder.Int(Again);
			Id = Builder.Build();
		}
		Taken.Add(Id);
		FDreamCityFillRoad Frontage;
		Frontage.ParentEdge = Id;
		Frontage.Recipe = Builder.Recipe();
		Frontage.Class = Roads[First].Class;
		Frontage.Points = Stretches[Stretch].Points;
		Frontage.bClosed = Stretches[Stretch].bClosed;
		Frontage.Along = Frame.Obstacles[Stretches[Stretch].Obstacle].Id;
		Roads.Add(MoveTemp(Frontage));
	}

	// The rest taken back: each to the nearest road that crosses it or ends on it, or left out where none does; and what
	// ended on what was taken away, in turn.
	TArray<bool> Gone;
	Gone.Init(false, Roads.Num());
	const auto OnRoad = [&Roads, &Gone, &Near](const FVector2D& Point, const int32 Except)
	{
		for (int32 Other = 0; Other < Roads.Num(); ++Other)
		{
			if (Other != Except && !Gone[Other] && Near(Roads[Other].Points, Roads[Other].bClosed, Point))
			{
				return true;
			}
		}
		return false;
	};
	// Every end that lay on what was taken away, and now lies on nothing.
	const auto Loosened = [&Roads, &Gone, &Hanging, &Near, &OnRoad, &OnBlockRoad](const TArray<FVector2D>& Away)
	{
		for (int32 Other = 0; Other < Roads.Num(); ++Other)
		{
			if (Gone[Other] || Roads[Other].bClosed || Roads[Other].Points.Num() < 2)
			{
				continue;
			}
			for (const bool bLast : { false, true })
			{
				const FVector2D End = bLast ? Roads[Other].Points.Last() : Roads[Other].Points[0];
				if (Near(Away, false, End) && !OnBlockRoad(End) && !OnRoad(End, Other))
				{
					Hanging.Emplace(Other, bLast);
				}
			}
		}
	};
	while (!Hanging.IsEmpty())
	{
		const TPair<int32, bool> Next = Hanging.Pop(EAllowShrinking::No);
		const int32 Road = Next.Key;
		if (Gone[Road])
		{
			continue;
		}
		// Its points from the end taken back.
		TArray<FVector2D> Ordered = Roads[Road].Points;
		if (Next.Value)
		{
			Algo::Reverse(Ordered);
		}
		// The nearest place along it another road crosses it or ends on it, past the end itself.
		double Arc = 0;
		double Best = TNumericLimits<double>::Max();
		int32 BestSegment = INDEX_NONE;
		FVector2D BestPoint = FVector2D::ZeroVector;
		for (int32 Segment = 0; Segment + 1 < Ordered.Num() && BestSegment == INDEX_NONE; ++Segment)
		{
			const FVector2D& A = Ordered[Segment];
			const FVector2D& B = Ordered[Segment + 1];
			const double Length = FVector2D::Distance(A, B);
			const auto Offer = [&](const double Along, const FVector2D& Point)
			{
				const double At = Arc + Along * Length;
				if (At > Touch && At < Best)
				{
					Best = At;
					BestPoint = Point;
				}
			};
			for (int32 Other = 0; Other < Roads.Num(); ++Other)
			{
				if (Other == Road || Gone[Other])
				{
					continue;
				}
				const TArray<FVector2D>& Theirs = Roads[Other].Points;
				const int32 Edges = Roads[Other].bClosed ? Theirs.Num() : Theirs.Num() - 1;
				for (int32 Index = 0; Index < Edges; ++Index)
				{
					const FVector2D& C = Theirs[Index];
					const FVector2D& D = Theirs[(Index + 1) % Theirs.Num()];
					double T = 0;
					double U = 0;
					if (SegmentCross(A, B, C, D, T, U))
					{
						Offer(T, FMath::Lerp(A, B, T));
					}
					// This road passing through a point of theirs, or ending on them.
					if (FVector2D::Distance(B, NearestOnSegment(C, D, B)) <= Touch)
					{
						Offer(1.0, B);
					}
				}
				if (!Roads[Other].bClosed)
				{
					for (const FVector2D& Their : { Theirs[0], Theirs.Last() })
					{
						const FVector2D On = NearestOnSegment(A, B, Their);
						if (FVector2D::Distance(On, Their) <= Touch && Length > 0)
						{
							Offer(FVector2D::Distance(A, On) / Length, On);
						}
					}
				}
			}
			if (Best < TNumericLimits<double>::Max())
			{
				BestSegment = Segment;
			}
			Arc += Length;
		}
		double Total = 0;
		for (int32 Index = 1; Index < Ordered.Num(); ++Index)
		{
			Total += FVector2D::Distance(Ordered[Index - 1], Ordered[Index]);
		}
		// Taken back to nothing, or all but a hand's breadth of it, it is left out.
		TArray<FVector2D> Away;
		if (BestSegment == INDEX_NONE || Total - Best < 10.0 * Touch)
		{
			Gone[Road] = true;
			Away = Ordered;
		}
		else
		{
			for (int32 Index = 0; Index <= BestSegment; ++Index)
			{
				Away.Add(Ordered[Index]);
			}
			Away.Add(BestPoint);
			TArray<FVector2D> Kept = { BestPoint };
			for (int32 Index = BestSegment + 1; Index < Ordered.Num(); ++Index)
			{
				if (FVector2D::Distance(Ordered[Index], Kept.Last()) > Touch)
				{
					Kept.Add(Ordered[Index]);
				}
			}
			if (Kept.Num() < 2)
			{
				Gone[Road] = true;
				Away = Ordered;
			}
			else
			{
				if (Next.Value)
				{
					Algo::Reverse(Kept);
				}
				Roads[Road].Points = MoveTemp(Kept);
			}
		}
		Loosened(Away);
	}
	for (int32 Road = Roads.Num() - 1; Road >= 0; --Road)
	{
		if (Gone[Road])
		{
			Roads.RemoveAt(Road);
		}
	}
	Roads.Sort([](const FDreamCityFillRoad& A, const FDreamCityFillRoad& B) { return A.ParentEdge < B.ParentEdge; });
}