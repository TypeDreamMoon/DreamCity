// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDeform.generated.h"

/**
 * A curve a piece's mesh is bent along (mesh(..., Fit = Deform)): a polyline of joints, each with where the curve
 * passes it and how far along the straightened space it lies, and the map of that space onto the curve.
 *
 * The straightened space is measured along the curve: X is how far along it, Y how far to the right of it, Z how high.
 * A point goes to where the curve is at its X, plus its Y along the curve's right there and its Z up, so what lies
 * across the curve keeps its offset whatever the curve does. Between two joints the curve and its right are
 * interpolated; the right at a joint is mitred, the one vector that stands the offset square to both stretches, so
 * what meets at a joint meets at every offset, and a mesh crossing it is one surface, not a piece per stretch each on
 * its own chord. Past the first joint and the last, the end stretch carries on.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityDeformCurve
{
	GENERATED_BODY()

	/** Per joint, how far along the straightened space the curve is there, cm; increasing. */
	UPROPERTY()
	TArray<double> Stations;

	/** Per joint, where the curve passes it, world space. */
	UPROPERTY()
	TArray<FVector> Points;

	/** Per joint, what one unit to the curve's right is there in the world: level, to the right of the way the curve
	 *  runs, and longer than a unit round a bend, as a mitre is. */
	UPROPERTY()
	TArray<FVector> Sides;

	/** Whether there is no curve. */
	bool IsEmpty() const
	{
		return Points.Num() < 2;
	}

	/** The curve through the points, Stations[i] along the straightened space at Points[i]; empty for fewer than two. */
	static FDreamCityDeformCurve Through(TConstArrayView<FVector> InPoints, TConstArrayView<double> InStations);

	/** The joints of the stretches that From to To along the straightened space lie on, the sides they have in this
	 *  curve: what a piece standing there needs of it. */
	FDreamCityDeformCurve Slice(double From, double To) const;

	/** Whether bending along it would only turn and move what it bends, as one straight, level stretch run at a
	 *  centimetre to the centimetre does: nothing is then worth keeping of it. */
	bool IsRigid() const;

	/** Where a point of the straightened space goes. A point of no curve stays. */
	FVector Map(const FVector& Straight) const;

	/**
	 * Triangles bent along the curve, three corners each in the straightened space with a texture coordinate to each: a
	 * triangle crossing a joint is cut there, so every part lies along one stretch, and the corners go through Map. The
	 * parts keep the way their triangle winds and carry its texture coordinates to the cuts.
	 */
	void BendTriangles(TConstArrayView<FVector> Corners, TConstArrayView<FVector2D> UVs, TArray<FVector>& OutCorners, TArray<FVector2D>& OutUVs) const;

private:
	/** The stretch U lies on: the first for U before the curve, the last past it. */
	int32 StretchAt(double U) const;
};
