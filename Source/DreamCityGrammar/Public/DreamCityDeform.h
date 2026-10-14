// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDeform.generated.h"

/**
 * A corner of a triangle of a mesh that is being bent: where it is, what the mesh authored there besides, and whatever
 * the caller carries along with it.
 */
struct FDreamCityMeshCorner
{
	/** The most floats a corner carries: two texture coordinates, a colour and seven more channels. */
	static constexpr int32 MaxCarried = 20;

	/** In the straightened space going into a bend, in the world coming out. */
	FVector Position = FVector::ZeroVector;

	/** Unit, in the same space as Position; zero where the mesh has none. */
	FVector Normal = FVector::ZeroVector;

	/** Unit, with the sign of the binormal: Normal x Tangent times it. A zero tangent means none. */
	FVector Tangent = FVector::ZeroVector;
	double BinormalSign = 1.0;

	/** Texture coordinates and colours, in whatever order the caller packs them: they are mixed where a triangle is cut
	 *  and otherwise kept. */
	float Carried[MaxCarried] = {};

	/** The corner T of the way from A to B: its position and the first Carried floats mixed, its normal and tangent mixed
	 *  and made unit again where both have one. */
	static DREAMCITYGRAMMAR_API FDreamCityMeshCorner Mixed(const FDreamCityMeshCorner& A, const FDreamCityMeshCorner& B, double T, int32 Carried);
};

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
	 * The frame the map has where a point of the straightened space is: what a unit along the curve, a unit to its right
	 * and a unit up become in the world there. The map is a turn of them only on a straight stretch; round a bend the
	 * along is longer or shorter and the across leans, as the offset is mitred. Of a point on a joint, the stretch after.
	 */
	void Frame(const FVector& Straight, FVector& OutAlong, FVector& OutAcross, FVector& OutUp) const;

	/**
	 * Triangles bent along the curve, three corners each in the straightened space, Carried floats of each mixed where
	 * a triangle crosses a joint: it is cut there, so every part lies along one stretch, and the corners go through Map.
	 * The parts keep the way their triangle winds. A corner's normal goes by the inverse transpose of the frame the map
	 * has where the corner is and its tangent by the frame itself, so a surface stays square to its normal and a texture
	 * keeps lying along its tangent however the curve turns it; the binormal sign is kept unless the frame mirrors.
	 */
	void BendTriangles(TConstArrayView<FDreamCityMeshCorner> Corners, int32 Carried, TArray<FDreamCityMeshCorner>& OutCorners) const;

private:
	/** The stretch U lies on: the first for U before the curve, the last past it. */
	int32 StretchAt(double U) const;

	/** Where a point goes along a stretch, and if asked the world vectors a unit along and a unit across become there. */
	FVector MapIn(int32 Stretch, const FVector& Straight, FVector* OutAlong = nullptr, FVector* OutAcross = nullptr) const;

	/** A corner bent along a stretch: its place, its normal and its tangent. */
	FDreamCityMeshCorner BendCorner(int32 Stretch, const FDreamCityMeshCorner& Corner) const;
};
