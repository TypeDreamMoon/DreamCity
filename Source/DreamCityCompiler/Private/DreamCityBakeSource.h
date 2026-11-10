// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DreamCityDeform.h"

struct FDreamCityPlacedPiece;

// The triangles of a placed piece's mesh as the bake reads them when it draws a piece as surfaces instead of laying it
// as an instance: a piece cut at a tiling's edge (CutPiece) and one bent along a curve (DeformPiece). A triangle comes
// as the engine builds the mesh to draw it -- its normals and tangents as its build settings make them, its vertex
// colours and its texture coordinates -- so that the surface it becomes is drawn as the instance would be.

namespace DreamCityBakeSource
{
	/** One triangle of a mesh's source, placed. */
	struct FPlacedTriangle
	{
		/**
		 * The corners in the order the mesh winds them -- (c - a) x (b - a) faces out -- placed by a transform: positions
		 * moved, normals and tangents turned by it (the normal by the inverse of its scale, so a mirrored piece still
		 * faces out; the binormal's sign flipped by a mirror). What the layout says is filled: the first texture coordinate
		 * in cm, a metre to a unit, then the colour and the other channels as authored, in FDreamCityMeshCorner::Carried.
		 */
		FDreamCityMeshCorner Corners[3];

		/** Which way it faces out, placed: its corners' normals added, else as the engine winds it. */
		FVector Facing = FVector::ZeroVector;

		/** What the piece is made of there, as the city names a material: the piece's own for that material slot, else
		 *  its mesh's. */
		const FString* Material = nullptr;
	};

	/**
	 * Calls Visit for every triangle of the mesh Piece draws, in the mesh's order, placed by Placed, with what the
	 * surface they go into keeps of each vertex. False, and Visit not called, when the piece has no mesh or the mesh no
	 * source to read -- a cooked mesh, or one not there.
	 *
	 * The mesh is built as the engine builds it to draw it, minus the lightmap coordinates, which a surface merged of
	 * many pieces cannot use. Within a Scope it is built once, however many pieces name it.
	 */
	bool Read(const FDreamCityPlacedPiece& Piece, const FTransform& Placed, TFunctionRef<void(const FDreamCitySurfaceLayout&, const FPlacedTriangle&)> Visit);

	/** Whether Placed turns what it places inside out. */
	bool IsMirrored(const FTransform& Placed);

	/**
	 * A tinted piece's tint into the colour its corners carry, as the instance's custom data would give it to the kit's
	 * materials, which multiply their colour by both: a layout that carries no colour is given white first. Nothing for a
	 * piece without a tint, or a layout with no room left.
	 */
	void Tint(const FDreamCityPlacedPiece& Piece, FDreamCitySurfaceLayout& Layout, TArray<FDreamCityMeshCorner>& Corners);

	/** What Read reads of a mesh, as a key that changes whenever what it reads would: the mesh's source as last committed,
	 *  the settings it is built with and its materials. Empty when it has no source to read. */
	FString SourceOf(const FString& Mesh);

	/** Within it, on this thread, a mesh is read once. A bake is one. */
	class FScope
	{
	public:
		FScope();
		~FScope();

		FScope(const FScope&) = delete;
		FScope& operator=(const FScope&) = delete;

	private:
		void* Outer = nullptr;
		void* Meshes = nullptr;
	};
}
