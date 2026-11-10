// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * A polygon in a plane whose edges remember where they came from: Edges[i] tags the edge from Points[i] to
 * Points[(i + 1) % Num]. The grammar tags each edge with the footprint edge it derives from, so setbacks, splits and
 * roofs keep each face's category; cuts get a tag of the caller's choosing.
 *
 * Polygons are wound counter-clockwise (positive signed area).
 */
struct DREAMCITYGRAMMAR_API FDreamCityTrackedPolygon
{
	TArray<FVector2D> Points;
	TArray<int32> Edges;

	int32 Num() const
	{
		return Points.Num();
	}

	bool IsEmpty() const
	{
		return Points.Num() < 3;
	}
};

namespace DreamCity::Polygon
{
	/** Shoelace area; positive for counter-clockwise. */
	DREAMCITYGRAMMAR_API double SignedArea(TArrayView<const FVector2D> Points);

	/** The area centroid; the vertex mean for a polygon without area. */
	DREAMCITYGRAMMAR_API FVector2D Centroid(TArrayView<const FVector2D> Points);

	/** Whether a counter-clockwise polygon turns left (or goes straight) at every vertex. Tolerance is in cm. */
	DREAMCITYGRAMMAR_API bool IsConvex(TArrayView<const FVector2D> Points, double Tolerance = 1e-6);

	/** Whether no two edges that are not neighbours touch. */
	DREAMCITYGRAMMAR_API bool IsSimple(TArrayView<const FVector2D> Points);

	/** Even-odd containment. */
	DREAMCITYGRAMMAR_API bool Contains(TArrayView<const FVector2D> Points, const FVector2D& Point);

	/** How far into a polygon its inside reaches from its edges at most: the radius of the largest circle it holds, to within
	 *  Precision. Set in by that much or more all round, nothing of it is left. */
	DREAMCITYGRAMMAR_API double Inradius(TArrayView<const FVector2D> Points, double Precision = 1.0);

	/** What of a polygon lies inside an axis-aligned box: each piece counter-clockwise, none where the two do not meet. */
	DREAMCITYGRAMMAR_API TArray<TArray<FVector2D>> InsideBox(TArrayView<const FVector2D> Points, const FBox2D& Box);

	/**
	 * Keeps the part with Normal . p >= Offset. The edges that run along the cut are tagged CutTag; every other
	 * edge keeps its tag. Works on concave polygons too, but a cut that leaves several pieces joins them by
	 * zero-width bridges along the cut line.
	 */
	DREAMCITYGRAMMAR_API void ClipHalfPlane(FDreamCityTrackedPolygon& Polygon, const FVector2D& Normal, double Offset, int32 CutTag);

	/**
	 * Moves each edge along its inward normal by Inward[i] (negative moves it out) and reconnects them. A convex
	 * polygon is offset exactly, as the intersection of the moved half-planes, so an edge that shrinks to nothing simply
	 * disappears -- but where, moved out, a corner of that would lie further from it than twice the furthest distance, two
	 * of its edges running on almost straight at different distances, it is mitred as a concave one is. A concave one moved
	 * only in loses what each edge sweeps and, at each corner, the mitre between its moved edges -- or, where that mitre
	 * would lie past twice their distance, only the triangle to their moved ends, so a needle narrower than its setbacks
	 * goes and two edges at different distances that run on almost straight step; of several pieces the largest is kept. A
	 * concave one that moves out anywhere is mitred, with the same steps; an edge of no length goes, an edge that turns round
	 * is removed and its neighbours met directly. Where that crosses itself -- an edge moved in across a neck narrower than
	 * its distance -- the edges that move out are moved first, alone, and then those that move in, each by the distance of
	 * the edge it was moved from, as an inset takes them. Every edge keeps the tag of the edge it was moved from.
	 */
	DREAMCITYGRAMMAR_API bool Offset(const FDreamCityTrackedPolygon& In, TArrayView<const double> Inward, FDreamCityTrackedPolygon& Out);

	/** Drops repeated points and zero-length edges, and joins edges with the same tag that continue in a straight line. */
	DREAMCITYGRAMMAR_API void Clean(FDreamCityTrackedPolygon& Polygon, double Tolerance = 1e-6);

	/**
	 * Rotates the vertex order so the polygon starts where the run of edges with the smallest non-negative tag
	 * begins: derived polygons then count their faces from the same place as the footprint they came from.
	 */
	DREAMCITYGRAMMAR_API void StartAtSmallestTag(FDreamCityTrackedPolygon& Polygon);
}
