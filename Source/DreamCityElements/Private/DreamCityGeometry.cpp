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
		return Offset.Result;
	}

	namespace
	{
		/** A polygon with no area spanning the frame: it widens the call's bounds and changes nothing else. */
		void AddFrame(TArray<FPolygon>& Polygons, const FBox2D& Frame)
		{
			if (Frame.bIsValid)
			{
				TArray<FVector2D> Degenerate = { Frame.Min, Frame.Max, Frame.Min };
				Polygons.Add(FPolygon(FPolygon2d(Degenerate)));
			}
		}
	}

	FBox2D WorldFrame()
	{
		constexpr double Reach = 1073741824.0;
		return FBox2D(FVector2D(-Reach, -Reach), FVector2D(Reach, Reach));
	}

	TArray<FPolygon> Union(const TConstArrayView<FPolygon> Polygons, const FBox2D& Frame)
	{
		TArray<FPolygon> Result;
		if (!Polygons.IsEmpty())
		{
			TArray<FPolygon> Subjects(Polygons.GetData(), Polygons.Num());
			AddFrame(Subjects, Frame);
			UE::Geometry::PolygonsUnion(Subjects, Result, /*bCopyInputOnFailure=*/false);
		}
		return Result;
	}

	TArray<FPolygon> Difference(const TConstArrayView<FPolygon> Subjects, const TConstArrayView<FPolygon> Clips, const FBox2D& Frame)
	{
		TArray<FPolygon> Result;
		if (Subjects.IsEmpty())
		{
			return Result;
		}
		TArray<FPolygon> Framed(Clips.GetData(), Clips.Num());
		AddFrame(Framed, Frame);
		if (Framed.IsEmpty())
		{
			return Union(Subjects, Frame);
		}
		UE::Geometry::PolygonsDifference(Subjects, Framed, Result);
		return Result;
	}

	TArray<FPolygon> Intersection(const TConstArrayView<FPolygon> Subjects, const TConstArrayView<FPolygon> Clips, const FBox2D& Frame)
	{
		TArray<FPolygon> Result;
		if (Subjects.IsEmpty() || Clips.IsEmpty())
		{
			return Result;
		}
		TArray<FPolygon> Framed(Clips.GetData(), Clips.Num());
		AddFrame(Framed, Frame);
		UE::Geometry::PolygonsIntersection(Subjects, Framed, Result);
		return Result;
	}

	TArray<FPolygon> Offset(const TConstArrayView<FPolygon> Polygons, const double Distance)
	{
		TArray<FPolygon> Result;
		if (!Polygons.IsEmpty())
		{
			UE::Geometry::PolygonsOffset(Distance, Polygons, Result, /*bCopyInputOnFailure=*/false, /*MiterLimit=*/2.0,
				UE::Geometry::EPolygonOffsetJoinType::Miter, UE::Geometry::EPolygonOffsetEndType::Polygon);
		}
		return Result;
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
		UE::Geometry::PathsIntersection(Views, Polygons, Result);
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
