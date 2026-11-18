// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGeometry.h"

#include "Curve/PolygonIntersectionUtils.h"
#include "Curve/PolygonOffsetUtils.h"

namespace DreamCityGeometry
{
	namespace
	{
		using UE::Geometry::FPolygon2d;

		/** Round joins and ends get at most this many segments per radian: ten degrees a step keeps a road end
		 *  within a few centimetres of its true arc without a hundred vertices per corner. */
		constexpr double RoundStepsPerRadian = 6.0;

		FPolygon2d MakeRing(TConstArrayView<FVector2D> Ring, const bool bClockwise)
		{
			TArray<FVector2D> Points(Ring.GetData(), Ring.Num());
			FPolygon2d Polygon(Points);
			if (Polygon.IsClockwise() != bClockwise)
			{
				Polygon.Reverse();
			}
			return Polygon;
		}
	}

	double SignedArea(const TConstArrayView<FVector2D> Ring)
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

	FVector2D Centroid(const TConstArrayView<FVector2D> Ring)
	{
		double Area = 0;
		FVector2D Sum = FVector2D::ZeroVector;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const double Cross = A.X * B.Y - B.X * A.Y;
			Area += Cross;
			Sum += (A + B) * Cross;
		}
		if (FMath::Abs(Area) < UE_DOUBLE_SMALL_NUMBER)
		{
			FVector2D Mean = FVector2D::ZeroVector;
			for (const FVector2D& Point : Ring)
			{
				Mean += Point;
			}
			return Ring.Num() > 0 ? Mean / Ring.Num() : Mean;
		}
		return Sum / (3.0 * Area);
	}

	bool PointInRing(const FVector2D& Point, const TConstArrayView<FVector2D> Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y))
			{
				const double X = A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y);
				if (Point.X < X)
				{
					bInside = !bInside;
				}
			}
		}
		return bInside;
	}

	bool Overlaps(const TConstArrayView<FVector2D> Ring, const TConstArrayView<FVector2D> Footprint)
	{
		for (const FVector2D& Point : Footprint)
		{
			if (PointInRing(Point, Ring))
			{
				return true;
			}
		}
		if (Footprint.Num() < 3)
		{
			return false;
		}
		for (const FVector2D& Point : Ring)
		{
			if (PointInRing(Point, Footprint))
			{
				return true;
			}
		}
		// Two edges crossing: each one's ends either side of the other.
		const auto Side = [](const FVector2D& P, const FVector2D& Q, const FVector2D& R) { return FVector2D::CrossProduct(Q - P, R - P); };
		for (int32 A = 0; A < Ring.Num(); ++A)
		{
			const FVector2D& P = Ring[A];
			const FVector2D& Q = Ring[(A + 1) % Ring.Num()];
			for (int32 B = 0; B < Footprint.Num(); ++B)
			{
				const FVector2D& R = Footprint[B];
				const FVector2D& S = Footprint[(B + 1) % Footprint.Num()];
				if ((Side(R, S, P) > 0.0) != (Side(R, S, Q) > 0.0) && (Side(P, Q, R) > 0.0) != (Side(P, Q, S) > 0.0))
				{
					return true;
				}
			}
		}
		return false;
	}

	bool PointInPolygon(const FVector2D& Point, const FPolygon& Polygon)
	{
		if (!PointInRing(Point, Polygon.GetOuter().GetVertices()))
		{
			return false;
		}
		for (const FPolygon2d& Hole : Polygon.GetHoles())
		{
			if (PointInRing(Point, Hole.GetVertices()))
			{
				return false;
			}
		}
		return true;
	}

	double PolygonArea(const FPolygon& Polygon)
	{
		double Area = FMath::Abs(SignedArea(Polygon.GetOuter().GetVertices()));
		for (const FPolygon2d& Hole : Polygon.GetHoles())
		{
			Area -= FMath::Abs(SignedArea(Hole.GetVertices()));
		}
		return Area;
	}

	double PolygonsArea(const TConstArrayView<FPolygon> Polygons)
	{
		double Area = 0;
		for (const FPolygon& Polygon : Polygons)
		{
			Area += PolygonArea(Polygon);
		}
		return Area;
	}

	FBox2D PolygonBounds(const FPolygon& Polygon)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Polygon.GetOuter().GetVertices())
		{
			Box += Point;
		}
		return Box;
	}

	double DistanceToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B, double& OutT)
	{
		const FVector2D AB = B - A;
		const double LengthSquared = AB.SizeSquared();
		OutT = LengthSquared > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / LengthSquared, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(Point, A + AB * OutT);
	}

	namespace
	{
		template <typename PointType>
		FVector2D Flat(const PointType& Point)
		{
			return FVector2D(Point.X, Point.Y);
		}

		template <typename PointType>
		FPolylineHit ClosestOnPolylineImpl(const FVector2D& Point, const TConstArrayView<PointType> Points, const bool bClosed)
		{
			FPolylineHit Best;
			const int32 NumSegments = bClosed ? Points.Num() : Points.Num() - 1;
			for (int32 Segment = 0; Segment < NumSegments; ++Segment)
			{
				double T = 0;
				const double Distance = DistanceToSegment(Point, Flat(Points[Segment]), Flat(Points[(Segment + 1) % Points.Num()]), T);
				// Strictly smaller: the first of two equally close segments wins, so the answer never depends on
				// anything but the order of the points.
				if (Distance < Best.Distance)
				{
					Best.Segment = Segment;
					Best.T = T;
					Best.Distance = Distance;
				}
			}
			return Best;
		}
	}

	FPolylineHit ClosestOnPolyline(const FVector2D& Point, const TConstArrayView<FVector> Points, const bool bClosed)
	{
		return ClosestOnPolylineImpl(Point, Points, bClosed);
	}

	FPolylineHit ClosestOnPolyline(const FVector2D& Point, const TConstArrayView<FVector2D> Points, const bool bClosed)
	{
		return ClosestOnPolylineImpl(Point, Points, bClosed);
	}

	FVector PointAtParam(const TConstArrayView<FVector> Points, const bool bClosed, const double Param)
	{
		if (Points.IsEmpty())
		{
			return FVector::ZeroVector;
		}
		const int32 NumSegments = bClosed ? Points.Num() : Points.Num() - 1;
		if (NumSegments <= 0)
		{
			return Points[0];
		}
		const int32 Segment = FMath::Clamp(FMath::FloorToInt32(Param), 0, NumSegments - 1);
		const double T = FMath::Clamp(Param - Segment, 0.0, 1.0);
		return FMath::Lerp(Points[Segment], Points[(Segment + 1) % Points.Num()], T);
	}

	FPolygon RingPolygon(const TConstArrayView<FVector2D> Ring)
	{
		return FPolygon(MakeRing(Ring, /*bClockwise=*/false));
	}

	FPolygon ToPolygon(const FDreamCityArea& Area)
	{
		FPolygon Polygon(MakeRing(Area.Outer.Points, /*bClockwise=*/false));
		for (const FDreamCityRing& Hole : Area.Holes)
		{
			Polygon.AddHole(MakeRing(Hole.Points, /*bClockwise=*/true), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
		}
		return Polygon;
	}

	FDreamCityArea ToArea(const FPolygon& Polygon)
	{
		FDreamCityArea Area;
		Area.Outer.Points = Polygon.GetOuter().GetVertices();
		if (SignedArea(Area.Outer.Points) < 0)
		{
			Algo::Reverse(Area.Outer.Points);
		}
		for (const FPolygon2d& Hole : Polygon.GetHoles())
		{
			FDreamCityRing& Ring = Area.Holes.AddDefaulted_GetRef();
			Ring.Points = Hole.GetVertices();
			if (SignedArea(Ring.Points) > 0)
			{
				Algo::Reverse(Ring.Points);
			}
		}
		return Area;
	}

	TArray<FPolygon> Buffer(const TConstArrayView<FVector2D> Polyline, const bool bClosed, const double Radius)
	{
		if (Polyline.Num() < 2 || Radius <= 0)
		{
			return {};
		}
		TArray<FVector2D> Points(Polyline.GetData(), Polyline.Num());
		TArray<TArrayView<FVector2D>> Paths;
		Paths.Add(Points);
		UE::Geometry::FOffsetPolygon2d Offset(Paths);
		// Clipper2 grows an open path by half the offset on each side: the offset is the full width.
		Offset.Offset = Radius * 2.0;
		Offset.JoinType = UE::Geometry::EPolygonOffsetJoinType::Round;
		Offset.EndType = bClosed ? UE::Geometry::EPolygonOffsetEndType::Joined : UE::Geometry::EPolygonOffsetEndType::Round;
		Offset.MaxStepsPerRadian = RoundStepsPerRadian;
		if (!Offset.ComputeResult())
		{
			return {};
		}
		// On the booleans' grid: the engine grew it on a grid of its own, drawn round the path.
		return Union(Offset.Result);
	}

	namespace
	{
		/** Two polygons with no area at the world's far corners: they widen a call's bounds to the one frame every boolean snaps
		 *  to, and change nothing else -- a hair at each corner, some 10,000 km from any city, crossing nothing a city holds. One
		 *  line spanning the frame would cross it, and the boolean would leave a corner on every edge it crossed. */
		void AddWorld(TArray<FPolygon>& Polygons)
		{
			constexpr double Reach = 1073741824.0;
			for (const double Corner : { -Reach, Reach })
			{
				TArray<FVector2D> Degenerate = { FVector2D(Corner, Corner), FVector2D(Corner - FMath::Sign(Corner), Corner), FVector2D(Corner, Corner) };
				Polygons.Add(FPolygon(FPolygon2d(Degenerate)));
			}
		}

		/** What a boolean makes, to a hundredth of a micron: the grid's snapping brings a point back a hair short of where
		 *  it was given -- 0 as -1.2e-7 -- and rounded it is where it was given again, a corner a city's points are drawn to
		 *  a micron with among them. And without corners nearer each other than a micron, which the snapping can leave where
		 *  two edges cross at one point twice, each crossing snapped to its own grid point: two such are one corner, with no
		 *  edge between that a lot or a building could turn on. */
		TArray<FPolygon> Settled(TArray<FPolygon>&& Polygons)
		{
			constexpr double Step = 1.0e-6;
			constexpr double Same = 1.0e-4;
			const auto Ring = [](const TArray<FVector2D>& Points)
			{
				TArray<FVector2D> Out;
				Out.Reserve(Points.Num());
				for (const FVector2D& Point : Points)
				{
					const FVector2D Rounded(FMath::RoundToDouble(Point.X / Step) * Step, FMath::RoundToDouble(Point.Y / Step) * Step);
					if (Out.IsEmpty() || FVector2D::Distance(Out.Last(), Rounded) >= Same)
					{
						Out.Add(Rounded);
					}
				}
				while (Out.Num() > 1 && FVector2D::Distance(Out[0], Out.Last()) < Same)
				{
					Out.Pop();
				}
				return Out;
			};
			TArray<FPolygon> Out;
			Out.Reserve(Polygons.Num());
			for (const FPolygon& Polygon : Polygons)
			{
				const TArray<FVector2D> Outer = Ring(Polygon.GetOuter().GetVertices());
				if (Outer.Num() < 3)
				{
					continue;
				}
				FPolygon& Made = Out.Emplace_GetRef(FPolygon2d(Outer));
				for (const FPolygon2d& Hole : Polygon.GetHoles())
				{
					const TArray<FVector2D> Inner = Ring(Hole.GetVertices());
					if (Inner.Num() >= 3)
					{
						Made.AddHole(FPolygon2d(Inner), /*bCheckContainment=*/false, /*bCheckOrientation=*/false);
					}
				}
			}
			return Out;
		}
	}

	TArray<FPolygon> Union(const TConstArrayView<FPolygon> Polygons)
	{
		TArray<FPolygon> Result;
		if (!Polygons.IsEmpty())
		{
			TArray<FPolygon> Subjects(Polygons.GetData(), Polygons.Num());
			AddWorld(Subjects);
			UE::Geometry::PolygonsUnion(Subjects, Result, /*bCopyInputOnFailure=*/false);
		}
		return Settled(MoveTemp(Result));
	}

	TArray<FPolygon> Difference(const TConstArrayView<FPolygon> Subjects, const TConstArrayView<FPolygon> Clips)
	{
		TArray<FPolygon> Result;
		if (Subjects.IsEmpty())
		{
			return Result;
		}
		TArray<FPolygon> Framed(Clips.GetData(), Clips.Num());
		AddWorld(Framed);
		UE::Geometry::PolygonsDifference(Subjects, Framed, Result);
		return Settled(MoveTemp(Result));
	}

	TArray<FPolygon> Intersection(const TConstArrayView<FPolygon> Subjects, const TConstArrayView<FPolygon> Clips)
	{
		TArray<FPolygon> Result;
		if (Subjects.IsEmpty() || Clips.IsEmpty())
		{
			return Result;
		}
		TArray<FPolygon> Framed(Clips.GetData(), Clips.Num());
		AddWorld(Framed);
		UE::Geometry::PolygonsIntersection(Subjects, Framed, Result);
		return Settled(MoveTemp(Result));
	}

	TArray<FPolygon> WithoutHoles(const FPolygon& Polygon)
	{
		TArray<FPolygon> Done;
		TArray<FPolygon> Pending = { Polygon };
		for (int32 Guard = 0; !Pending.IsEmpty() && Guard < 64; ++Guard)
		{
			const FPolygon Current = Pending.Pop(EAllowShrinking::No);
			if (!Current.HasHoles())
			{
				Done.Add(Current);
				continue;
			}
			// A point strictly inside the first hole: off the middle of its longest edge, on the hole's side.
			const TArray<FVector2D>& Hole = Current.GetHoles()[0].GetVertices();
			int32 Longest = 0;
			for (int32 Index = 1; Index < Hole.Num(); ++Index)
			{
				if (FVector2D::DistSquared(Hole[Index], Hole[(Index + 1) % Hole.Num()]) > FVector2D::DistSquared(Hole[Longest], Hole[(Longest + 1) % Hole.Num()]))
				{
					Longest = Index;
				}
			}
			const FVector2D A = Hole[Longest];
			const FVector2D B = Hole[(Longest + 1) % Hole.Num()];
			const FVector2D Along = (B - A).GetSafeNormal();
			const bool bClockwise = SignedArea(Hole) < 0;
			const FVector2D IntoHole = bClockwise ? FVector2D(Along.Y, -Along.X) : FVector2D(-Along.Y, Along.X);
			const double CutX = ((A + B) * 0.5 + IntoHole * 0.5).X;

			const FBox2D Bounds = PolygonBounds(Current).ExpandBy(100.0);
			const FPolygon Left = RingPolygon({ Bounds.Min, FVector2D(CutX, Bounds.Min.Y), FVector2D(CutX, Bounds.Max.Y), FVector2D(Bounds.Min.X, Bounds.Max.Y) });
			const FPolygon Right = RingPolygon({ FVector2D(CutX, Bounds.Min.Y), FVector2D(Bounds.Max.X, Bounds.Min.Y), Bounds.Max, FVector2D(CutX, Bounds.Max.Y) });
			Pending.Append(Intersection({ Current }, { Left }));
			Pending.Append(Intersection({ Current }, { Right }));
		}
		return Done;
	}

	TArray<FPolygon> Offset(const TConstArrayView<FPolygon> Polygons, const double Distance)
	{
		TArray<FPolygon> Result;
		if (!Polygons.IsEmpty())
		{
			UE::Geometry::PolygonsOffset(Distance, Polygons, Result, /*bCopyInputOnFailure=*/false, /*MiterLimit=*/2.0,
				UE::Geometry::EPolygonOffsetJoinType::Miter, UE::Geometry::EPolygonOffsetEndType::Polygon);
		}
		// On the booleans' grid: the engine offset it on a grid of its own, drawn round the input, so an edge it kept where it
		// was would lie a hair off the same edge cut by a boolean.
		return Union(Result);
	}

	TArray<TArray<FVector2D>> ClipPolylines(const TConstArrayView<TArray<FVector2D>> Polylines, const TConstArrayView<FPolygon> Polygons)
	{
		TArray<TArray<FVector2D>> Result;
		if (Polylines.IsEmpty() || Polygons.IsEmpty())
		{
			return Result;
		}
		TArray<TArray<FVector2D>> Copies(Polylines.GetData(), Polylines.Num());
		TArray<TArrayView<FVector2D>> Views;
		for (TArray<FVector2D>& Copy : Copies)
		{
			Views.Add(Copy);
		}
		TArray<FPolygon> Clips(Polygons.GetData(), Polygons.Num());
		AddWorld(Clips);
		UE::Geometry::PathsIntersection(Views, Clips, Result);
		return Result;
	}

	TArray<FVector2D> SimplifyRing(const TConstArrayView<FVector2D> Ring, const double MinEdge, const double MaxDeviation)
	{
		TArray<FVector2D> Points(Ring.GetData(), Ring.Num());
		bool bChanged = true;
		while (bChanged && Points.Num() > 3)
		{
			bChanged = false;
			for (int32 Index = 0; Index < Points.Num() && Points.Num() > 3; ++Index)
			{
				const FVector2D& Previous = Points[(Index + Points.Num() - 1) % Points.Num()];
				const FVector2D& Current = Points[Index];
				const FVector2D& Next = Points[(Index + 1) % Points.Num()];
				bool bDrop = FVector2D::Distance(Previous, Current) < MinEdge;
				if (!bDrop)
				{
					// Straight on: the vertex lies on the segment between its neighbours, to within the deviation.
					double T = 0;
					bDrop = DistanceToSegment(Current, Previous, Next, T) <= MaxDeviation && T > 0 && T < 1;
				}
				if (bDrop)
				{
					Points.RemoveAt(Index);
					bChanged = true;
					--Index;
				}
			}
		}
		return Points;
	}

	TArray<FVector2D> RemoveCracks(const TConstArrayView<FVector2D> Ring, const double Tolerance)
	{
		TArray<FVector2D> Points(Ring.GetData(), Ring.Num());
		bool bChanged = true;
		while (bChanged && Points.Num() > 3)
		{
			bChanged = false;
			for (int32 Index = 0; Index < Points.Num() && Points.Num() > 3; ++Index)
			{
				const FVector2D ToPrevious = Points[(Index + Points.Num() - 1) % Points.Num()] - Points[Index];
				const FVector2D ToNext = Points[(Index + 1) % Points.Num()] - Points[Index];
				const double Longer = FMath::Max(ToPrevious.Size(), ToNext.Size());
				// The ring doubles back here: both neighbours lie the same way, the nearer on the line to the
				// farther. Without the tip it runs straight from one to the other and encloses the same area.
				if (Longer > 0 && FVector2D::DotProduct(ToPrevious, ToNext) > 0
					&& FMath::Abs(FVector2D::CrossProduct(ToPrevious, ToNext)) / Longer <= Tolerance)
				{
					Points.RemoveAt(Index);
					bChanged = true;
					--Index;
				}
			}
		}
		return Points;
	}

	TArray<FVector2D> StartAtSmallestVertex(const TConstArrayView<FVector2D> Ring)
	{
		if (Ring.IsEmpty())
		{
			return {};
		}
		int32 Start = 0;
		for (int32 Index = 1; Index < Ring.Num(); ++Index)
		{
			if (Ring[Index].X < Ring[Start].X || (Ring[Index].X == Ring[Start].X && Ring[Index].Y < Ring[Start].Y))
			{
				Start = Index;
			}
		}
		TArray<FVector2D> Rotated;
		Rotated.Reserve(Ring.Num());
		for (int32 Offset = 0; Offset < Ring.Num(); ++Offset)
		{
			Rotated.Add(Ring[(Start + Offset) % Ring.Num()]);
		}
		return Rotated;
	}
}
