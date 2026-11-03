// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Curve/GeneralPolygon2.h"
#include "DreamCityLayoutTypes.h"

// Plane geometry the layout shares: X and Y in centimetres, Z ignored unless a function says otherwise.
// Booleans and offsets go through the engine's GeometryAlgorithms (Clipper2 underneath), which is
// deterministic for identical input.

namespace DreamCityGeometry
{
	using FPolygon = UE::Geometry::FGeneralPolygon2d;

	double SignedArea(TConstArrayView<FVector2D> Ring);

	FVector2D Centroid(TConstArrayView<FVector2D> Ring);

	/** Even-odd test; a point on the ring may go either way. */
	bool PointInRing(const FVector2D& Point, TConstArrayView<FVector2D> Ring);

	/** Inside the outer ring and outside every hole. */
	bool PointInPolygon(const FVector2D& Point, const FPolygon& Polygon);

	double PolygonArea(const FPolygon& Polygon);

	double PolygonsArea(TConstArrayView<FPolygon> Polygons);

	FBox2D PolygonBounds(const FPolygon& Polygon);

	/** Distance from a point to the segment A-B; OutT is where the closest point lies, 0 at A, 1 at B. */
	double DistanceToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B, double& OutT);

	/** The closest point of a polyline (X and Y of its points) to a point. */
	struct FPolylineHit
	{
		int32 Segment = INDEX_NONE;
		double T = 0;
		double Distance = TNumericLimits<double>::Max();

		/** Segment index plus the fraction along it. */
		double Param() const
		{
			return Segment + T;
		}
	};

	FPolylineHit ClosestOnPolyline(const FVector2D& Point, TConstArrayView<FVector> Points, bool bClosed);
	FPolylineHit ClosestOnPolyline(const FVector2D& Point, TConstArrayView<FVector2D> Points, bool bClosed);

	/** The point at a parameter (segment index plus fraction) of a polyline, heights interpolated. */
	FVector PointAtParam(TConstArrayView<FVector> Points, bool bClosed, double Param);

	FPolygon ToPolygon(const FDreamCityArea& Area);
	FDreamCityArea ToArea(const FPolygon& Polygon);
	FPolygon RingPolygon(TConstArrayView<FVector2D> Ring);

	/** The surface of a road: the polyline grown by Radius on both sides, with round joins and ends. */
	TArray<FPolygon> Buffer(TConstArrayView<FVector2D> Polyline, bool bClosed, double Radius);

	/**
	 * Booleans. The engine snaps each call's input to an integer grid spanning that call's bounds, so the same
	 * boundary used in two calls can land on two grids and leave hairline slivers between pieces that should
	 * meet. Passing a Frame that contains every input pins the grid: calls with one frame snap alike, and
	 * pieces cut from one another share their edges exactly.
	 */
	TArray<FPolygon> Union(TConstArrayView<FPolygon> Polygons, const FBox2D& Frame = FBox2D(ForceInit));
	TArray<FPolygon> Difference(TConstArrayView<FPolygon> Subjects, TConstArrayView<FPolygon> Clips, const FBox2D& Frame = FBox2D(ForceInit));
	TArray<FPolygon> Intersection(TConstArrayView<FPolygon> Subjects, TConstArrayView<FPolygon> Clips, const FBox2D& Frame = FBox2D(ForceInit));

	/** A frame no city reaches past, 2^30 cm (some 10,000 km) either way of the origin. Booleans framed by it snap to one grid,
	 *  some 2.4e-7 cm fine, whatever else they or the city hold: what they make in one place stays as it was when something
	 *  changes somewhere else -- a frame drawn round what a city holds moves when what lies at its edge moves. */
	FBox2D WorldFrame();

	/** Grows (positive) or shrinks (negative) polygons, mitred. */
	TArray<FPolygon> Offset(TConstArrayView<FPolygon> Polygons, double Distance);

	/** The parts of open polylines inside the polygons. */
	TArray<TArray<FVector2D>> ClipPolylines(TConstArrayView<TArray<FVector2D>> Polylines, TConstArrayView<FPolygon> Polygons);

	/** Drops vertices closer than MinEdge to the previous one, and vertices lying within MaxDeviation of the
	 *  segment between their neighbours, until none is left to drop. A real corner, however slight, stays: lots
	 *  share corners with their neighbours, and dropping one would part them. */
	TArray<FVector2D> SimplifyRing(TConstArrayView<FVector2D> Ring, double MinEdge, double MaxDeviation);

	/** Removes zero-width cracks and needles: a vertex where the ring turns right back, its nearer neighbour
	 *  within Tolerance of the line to its farther one, is the tip of a walk out and back along one line. Tips
	 *  go until none is left. */
	TArray<FVector2D> RemoveCracks(TConstArrayView<FVector2D> Ring, double Tolerance);

	/** Rings rotated so the vertex with the smallest X (then Y) comes first. */
	TArray<FVector2D> StartAtSmallestVertex(TConstArrayView<FVector2D> Ring);
}
