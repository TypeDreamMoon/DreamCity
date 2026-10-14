// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityPlacedPiece;

// The triangles of a placed piece's mesh as the bake reads them when it draws a piece as surfaces instead of laying it
// as an instance: a piece cut at a tiling's edge (CutPiece) and one bent along a curve (DeformPiece).

namespace DreamCityBakeSource
{
	/** One triangle of a mesh's source. */
	struct FTriangle
	{
		/** In the mesh's own space, in the order the mesh winds them: (c - a) x (b - a) faces out. */
		FVector Positions[3];

		/** As the surfaces draw them, cm: the mesh's own, a metre to a unit, are a hundredth of that. */
		FVector2D UVs[3];

		/** The mesh's own, in its space; zero where it has none. */
		FVector Normals[3];

		/** What the piece is made of there, as the city names a material: the piece's own for that material slot, else
		 *  its mesh's. */
		const FString* Material = nullptr;
	};

	/**
	 * Calls Visit for every triangle of the source of the mesh Piece draws, in the mesh's order. False, and Visit not
	 * called, when the piece has no mesh or the mesh no source to read -- a cooked mesh, or one not there.
	 */
	bool Read(const FDreamCityPlacedPiece& Piece, TFunctionRef<void(const FTriangle&)> Visit);

	/** Which way a triangle faces once Placed has placed it, as its corners' normals say -- turned by the rotation and
	 *  by the inverse of the scale, so a mirrored piece still faces out; zero where it has none. */
	FVector FacingOf(const FTriangle& Triangle, const FTransform& Placed);

	/** Whether Placed turns what it places inside out. */
	bool IsMirrored(const FTransform& Placed);
}
