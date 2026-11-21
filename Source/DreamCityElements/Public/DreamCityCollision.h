// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.h"
#include "PhysicsEngine/AggregateGeom.h"

class UPhysicalMaterial;
class UStaticMesh;
struct FDreamCityInstanceGroup;

/** What of a mesh merging reads: its simple shapes as merged pieces stand for them, or why it cannot be merged. */
enum class EDreamCityMergeable : uint8
{
	/** Its simple shapes, each a sphere, a box or a capsule. */
	Yes,
	/** It collides as its triangles do, with no simple shapes: a piece of it keeps a body of its own (DCK8006). */
	Triangles,
	/** A convex shape of it fills too little of its box to stand as one: a piece of it keeps a body of its own (DCK8007). */
	Hollow,
	/** It has no simple shapes and does not collide as its triangles do: nothing to merge, nothing to collide with. */
	Nothing,
};

struct FDreamCityMeshShapes
{
	EDreamCityMergeable Mergeable = EDreamCityMergeable::Nothing;
	/** Spheres, boxes and capsules alone, in the mesh's space; a convex shape as its box. */
	FKAggregateGeom Shapes;
	/** What its simple shapes are made of: its body's; null, as the piece's material says or the engine's default. */
	UPhysicalMaterial* Material = nullptr;
};

namespace DreamCity::Collision
{
	/** A convex shape stands as its box where it fills this much of it, or more. */
	inline constexpr double LeastConvexFill = 0.7;

	/** DCK8006 and DCK8007: a piece to be merged that cannot be (Kits.md, How a piece collides). */
	inline const TCHAR* const MergedTrianglesCode = TEXT("DCK8006");
	inline const TCHAR* const MergedHollowCode = TEXT("DCK8007");

	/**
	 * How a group's pieces collide, the first of these that holds (Kits.md, How a piece collides): a decal's, none; a piece
	 * that moves (bMoves: it reacts, is carried or is a door), its own; what its slots say; what the street profiles place
	 * (bStreet), its own; a piece drawn by day or by night alone, its own; any other piece of a lot, merged. Never Unsaid.
	 */
	DREAMCITYELEMENTS_API EDreamCityCollision ModeOf(const FDreamCityInstanceGroup& Group, bool bStreet, bool bMoves);

	/** Mode as it can be for a mesh of Mergeable: a piece to be merged whose mesh cannot be keeps a body of its own, or, with
	 *  nothing to collide with, collides with nothing. */
	DREAMCITYELEMENTS_API EDreamCityCollision AsMergeable(EDreamCityCollision Mode, EDreamCityMergeable Mergeable);

	/** What of Mesh merging reads (FDreamCityMeshShapes), from its body: its spheres, boxes and capsules, and its convex shapes
	 *  as their boxes where they fill enough of them. */
	DREAMCITYELEMENTS_API FDreamCityMeshShapes ShapesOf(const UStaticMesh& Mesh);

	/** As ShapesOf reads a body's shapes, from them alone, and whether it collides as its triangles do. */
	DREAMCITYELEMENTS_API FDreamCityMeshShapes ShapesOf(const FKAggregateGeom& Geometry, bool bTriangles, UPhysicalMaterial* Material);
}
