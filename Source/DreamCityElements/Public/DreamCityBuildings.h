// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DreamCityGrammarOutput.h"

// A lot's building as a bake makes it, made the one way for everything that makes it: the bake, the Expand Building
// node and the cities grown at run time. The grammar expands the lot; each piece it emits is then placed -- turned into
// its scope's axes, a box where it has no mesh, changed by hand -- and the polygons and pieces gathered by material and
// by mesh. Placing and gathering live here and nowhere else, so a building made at run time is the baked one to the bit.

/** A kit piece where a bake puts it. */
struct FDreamCityPlacedPiece
{
	/** As the city names it; empty for a slot drawn as the engine's unit cube made the slot's box. */
	FString Mesh;

	FTransform Transform;

	/** H(Instance, scope): what hands change it by. */
	FDreamCityId Instance;

	/** Per material slot of its mesh, the material it is made of; empty or none keeps the mesh's own. A mesh given by
	 *  hand keeps all its own. */
	TArray<FString> Materials;

	/** Its tint, linear, when its rule tints it. */
	bool bTinted = false;
	FLinearColor Tint = FLinearColor::White;

	/** World space: of a piece laid offline where its tiling's edge cuts it, what of it to draw (FDreamCityGrammarInstance::Clip). */
	TArray<FVector> Clip;

	/** Of a piece laid with Fit = Deform where its scope is bent, with a mesh: what the mesh is bent along, and the
	 *  mesh placed in the space that curve measures (FDreamCityGrammarInstance::Curve), as Transform places it in the
	 *  world, hands included. Empty for every other piece. */
	FDreamCityDeformCurve Curve;
	FTransform Straight;
};

/** One lot's building: its pieces placed, in the order the grammar emitted them, those hidden by hand left out; its
 *  polygons as the grammar made them. */
struct FDreamCityBuilding
{
	FDreamCityId Lot;
	TArray<FDreamCityPlacedPiece> Pieces;
	TArray<FDreamCityGrammarPolygon> Polygons;
	TArray<FDreamCityDiagnostic> Diagnostics;
};

/** Where buildings are gathered as a bake gathers them: polygons into a building surface per material, pieces into a
 *  group per mesh and materials, each surface and group made when it is first needed and filled in the order things
 *  come. */
struct DREAMCITYELEMENTS_API FDreamCityBuildingTarget
{
	TArray<FDreamCitySurfaceMesh>* Surfaces = nullptr;
	TArray<FDreamCityInstanceGroup>* Instances = nullptr;

	FDreamCityBuildingTarget() = default;

	FDreamCityBuildingTarget(TArray<FDreamCitySurfaceMesh>& InSurfaces, TArray<FDreamCityInstanceGroup>& InInstances)
		: Surfaces(&InSurfaces)
		, Instances(&InInstances)
	{
	}

	/** Its polygons, then its pieces. */
	void Add(const FDreamCityBuilding& Building);

	/** A polygon into the surface of its material; one drawn in a mesh's material loads the mesh to find it. */
	void AddPolygon(const FDreamCityGrammarPolygon& Polygon);
	void AddPiece(const FDreamCityPlacedPiece& Piece, const FDreamCityId& Lot);

	/** Triangles into the surface of a material, three corners each, wound out (FDreamCitySurfaceMesh::AddTriangles). */
	void AddTriangles(const FString& Material, TConstArrayView<FVector> Corners, TConstArrayView<FVector2D> CornerUVs);

private:
	FDreamCitySurfaceMesh& SurfaceFor(const FString& Material);

	TMap<FString, int32> SurfaceOf;
	TMap<FString, int32> GroupOf;

	/** The first material of each mesh a polygon was drawn in, as it was found. */
	TMap<FString, FString> MaterialOfMesh;
};

namespace DreamCity
{
	/**
	 * Where a bake puts one piece the grammar emitted. Its mesh is the one given by hand, else its kit slot's, else the
	 * path its rule named; a mesh MeshExists does not know is no mesh. A mesh is turned into the scope's axes by its
	 * slot's MeshRotation and stretched along them as the grammar stretched the slot's box -- the instance's scale runs
	 * along the scope's axes, so each is carried to the mesh axis turned onto it. With no mesh the piece is the engine's
	 * unit cube made the slot's box, where the slot's pivot puts it. A piece moved by hand is moved last, in its own
	 * frame. False when nothing is placed: hidden by hand, or no mesh and no slot to make a box of.
	 *
	 * A piece that carries a curve to be bent along (FDreamCityGrammarInstance::Curve) and has a mesh is placed in the
	 * space the curve measures too, the same way and moved by hand the same way: that is OutStraight, set only then.
	 * OutTransform is where it lies on its chord, for whatever cannot bend its mesh.
	 */
	DREAMCITYELEMENTS_API bool PlacePiece(const FDreamCityGrammarInstance& Instance, const FDreamCityKit* Kit, const FDreamCityInstanceOverride* Override,
		TFunctionRef<bool(const FString&)> MeshExists, FString& OutMesh, FTransform& OutTransform, FTransform* OutStraight = nullptr);

	/** Every piece of one expansion placed with PlacePiece, in order, those placed nowhere left out. */
	DREAMCITYELEMENTS_API TArray<FDreamCityPlacedPiece> PlacePieces(TConstArrayView<FDreamCityGrammarInstance> Instances, const FDreamCityKit* Kit,
		TFunctionRef<const FDreamCityInstanceOverride*(const FDreamCityId&)> OverrideOf, TFunctionRef<bool(const FString&)> MeshExists);

	/**
	 * A lot's building made from what its city's asset keeps: expanded with the grammar it names and that grammar's kit,
	 * its pieces placed with the bake's overrides and the meshes the bake found. Empty when the asset holds no such
	 * grammar. Any thread; the same lot gives the same building to the bit as the bake made.
	 */
	DREAMCITYELEMENTS_API FDreamCityBuilding GrowBuilding(const FDreamCityLot& Lot, const FDreamCityExpansion& Expansion);
}
