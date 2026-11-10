// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityRoof.generated.h"

/**
 * Roofs. Over a convex footprint, in closed form: with every edge k of the footprint given a pitch, the roof surface
 * is
 *
 *     Z(p) = EaveZ + min_k tan(pitch_k) * d_k(p)
 *
 * where d_k(p) is the signed distance from p to edge k's line, positive inside. The edge that attains the minimum
 * owns the point, so each pitched edge gets one planar facet; where two edges tie is a ridge or a hip. A gable edge
 * has a pitch of 90 degrees: it never attains the minimum, the facets of its neighbours run up to it, and the wall
 * under them becomes a gable end. Hip, gable, shed and flat roofs are the same formula with different pitches.
 *
 * Overhang moves an edge's eave out; the formula carries on below the eave, so corners extend along their
 * bisectors. The formula only holds for convex footprints -- on a concave one a far edge steals the minimum -- so a
 * concave footprint is roofed by its weighted straight skeleton (SolveBySkeleton): each pitched edge's eave moving in as
 * the roof rises, each gable standing, the facets what each sweeps; over a reflex corner, a valley.
 */

UENUM()
enum class EDreamCityRoofLineKind : uint8
{
	/** Horizontal: where two facets meet at the top. */
	Ridge,
	/** Sloping: where two facets meet over a convex corner. */
	Hip,
	/** Sloping: where two facets meet over a reflex corner, falling in. */
	Valley,
};

struct FDreamCityRoofEdge
{
	/** Degrees from the horizontal. 90 or more is a gable. */
	double Pitch = 0;
	bool bGable = false;
	/** How far the roof reaches beyond the edge, cm, measured horizontally. */
	double Overhang = 0;
};

enum class EDreamCityRoofFallback : uint8
{
	None,
	/** The footprint is concave and its skeleton could not be had: the roof is flat. */
	Concave,
	/** Every edge stands at 90 degrees or more: there is no slope to build, so the roof is flat. */
	NoPitchedEdge,
	/** The footprint has no area or the inputs do not match it: no roof. */
	Degenerate,
};

struct FDreamCityRoofFace
{
	/** In the footprint's plane coordinates; Z is the height above the eave. Counter-clockwise seen from outside. */
	TArray<FVector> Points;
	/** The footprint edge the face belongs to: the edge a facet slopes up from, or a gable end's edge. INDEX_NONE for
	 *  the single face of a flat roof, and for a step: the wall where the roof stands at two heights either side of it. */
	int32 Edge = INDEX_NONE;
	/** Standing: a gable end, or a step. */
	bool bGable = false;
	/** Outward unit normal. */
	FVector Normal = FVector::UpVector;
};

struct FDreamCityRoofLine
{
	FVector A = FVector::ZeroVector;
	FVector B = FVector::ZeroVector;
	EDreamCityRoofLineKind Kind = EDreamCityRoofLineKind::Ridge;
	/** The two edges whose facets meet here, smaller first. */
	int32 EdgeA = INDEX_NONE;
	int32 EdgeB = INDEX_NONE;
};

struct FDreamCityRoofResult
{
	/** Facets in edge order, then gable ends in edge order. A flat roof is one face. */
	TArray<FDreamCityRoofFace> Faces;
	TArray<FDreamCityRoofLine> Lines;
	bool bFlat = false;
	EDreamCityRoofFallback Fallback = EDreamCityRoofFallback::None;
};

namespace DreamCity::Roof
{
	/** A pitch at or above this many degrees is a gable. */
	inline constexpr double GablePitch = 89.99;

	/** A roof line that rises less than 1 in 50 is a ridge, though the eaves either side are not quite parallel. */
	inline bool IsLevel(const FDreamCityRoofLine& Line)
	{
		return FMath::Abs(Line.A.Z - Line.B.Z) <= FVector2D::Distance(FVector2D(Line.A), FVector2D(Line.B)) / 50.0 + 1e-6;
	}

	/**
	 * Solves the roof over a counter-clockwise footprint; Edges[i] describes the edge from Polygon[i] to Polygon[i + 1].
	 * Where every edge is a gable, the edges along the longest -- within 45 degrees of it -- slope after all, and the roof
	 * runs the footprint's length with gables at its ends.
	 */
	DREAMCITYGRAMMAR_API FDreamCityRoofResult Solve(TArrayView<const FVector2D> Polygon, TArrayView<const FDreamCityRoofEdge> Edges);

	/**
	 * The roof over any simple footprint by its weighted straight skeleton: each pitched edge's line moving in by
	 * 1 / tan(pitch) for each unit the roof rises, each gable standing at its overhang, from as low as the lowest eave over
	 * its overhang; each facet what its edge sweeps, cut back to its own eave's overhang. Over a convex footprint it is the
	 * closed form's roof; Solve uses it over a concave one. Concave, and flat, where the skeleton could not be had.
	 */
	DREAMCITYGRAMMAR_API FDreamCityRoofResult SolveBySkeleton(TArrayView<const FVector2D> Polygon, TArrayView<const FDreamCityRoofEdge> Edges);

	/** Z(p) above the eave, by the closed form itself, for checking a solved roof against. Gable edges are left out of
	 *  the minimum; with no pitched edge the roof is flat and this is 0. */
	DREAMCITYGRAMMAR_API double HeightAt(TArrayView<const FVector2D> Polygon, TArrayView<const FDreamCityRoofEdge> Edges, const FVector2D& Point);
}
