// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"
#include "PhysicsEngine/AggregateGeom.h"
#include "DreamCityCollision.generated.h"

class UPhysicalMaterial;
class UStaticMesh;
struct FDreamCityInstanceGroup;

/**
 * A lot's merged collision (Runtime.md, A lot's collision): which piece each of a body's shapes stands for. Shape i of the
 * body is its BodySetup's element i (FKAggregateGeom::GetElement: its spheres, then its boxes, then its capsules), and
 * stands for the pieces First[i] to First[i + 1] - 1 of Pieces, each as much of the shape as Where says, in the shape's own
 * frame -- one piece for a shape of one, a row of wall panels for a box merged of them.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLotShapes
{
	GENERATED_BODY()

	/** The lot the shapes' pieces were grown on. */
	UPROPERTY()
	FDreamCityId Lot;

	/** Per shape, where its pieces start in Pieces; one more, Pieces.Num(), closing the last. */
	UPROPERTY()
	TArray<int32> First;

	UPROPERTY()
	TArray<FDreamCityId> Pieces;

	/** Per piece, what of its shape it is, in the shape's frame, cm. */
	UPROPERTY()
	TArray<FBox3f> Where;

	int32 Num() const
	{
		return FMath::Max(First.Num() - 1, 0);
	}
};

/** One body of a lot's merged pieces as DreamCity::Collision::MergeLots makes it: its shapes, in the space it was asked for,
 *  the physical material they are of, and which piece each shape is. */
struct FDreamCityLotBody
{
	FKAggregateGeom Shapes;
	UPhysicalMaterial* Material = nullptr;
	FDreamCityLotShapes Table;
};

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

/** A group of pieces to merge into their lots' bodies: their mesh's shapes, and each piece where it stands, which piece it
 *  is and the lot it was grown on, beside each other. */
struct FDreamCityMergeGroup
{
	const FDreamCityMeshShapes* Mesh = nullptr;
	TConstArrayView<FTransform> Transforms;
	TConstArrayView<FDreamCityId> Pieces;
	TConstArrayView<FDreamCityId> Lots;
	/** Its pieces' shapes kept apart (EDreamCityCollision::Apart): never made one with another's, nor left out within one. */
	bool bApart = false;
};

namespace DreamCity::Collision
{
	/** A body takes no more shapes than a hit can tell apart: FHitResult::ElementIndex is a byte, and the engine's own check
	 *  takes none at 255 or past it. */
	inline constexpr int32 MaxShapesPerBody = 255;

	/** A convex shape stands as its box where it fills this much of it, or more: a bush's or a post's does, a ramp's (a half)
	 *  or a wall's with a door through it does not. */
	inline constexpr double LeastConvexFill = 0.6;

	/** How far apart two shapes may be and still be the same plane, the same size or touching, cm. */
	inline constexpr double Tolerance = 0.5;

	/** More bodies than this of one lot in one cell are said (DCF1001). */
	inline constexpr int32 MostBodiesPerLot = 8;

	/** DCK8006 and DCK8007: a piece to be merged that cannot be (Kits.md, How a piece collides). */
	inline const TCHAR* const MergedTrianglesCode = TEXT("DCK8006");
	inline const TCHAR* const MergedHollowCode = TEXT("DCK8007");

	/**
	 * How a group's pieces collide, the first of these that holds (Kits.md, How a piece collides): a decal's, none; a piece
	 * that moves (bMoves: it reacts, is carried or is a door), its own; what its slots say; a piece drawn by day or by night
	 * alone, its own; any other, merged -- a lot's into its lot's bodies, what the street profiles place into its stretch of
	 * road's, the sub-edge it keeps as its lot. Never Unsaid.
	 */
	DREAMCITYELEMENTS_API EDreamCityCollision ModeOf(const FDreamCityInstanceGroup& Group, bool bMoves);

	/** Whether pieces of Mode go into their lot's bodies: merged, or merged apart. */
	inline bool IsMerged(const EDreamCityCollision Mode)
	{
		return Mode == EDreamCityCollision::Merged || Mode == EDreamCityCollision::Apart;
	}

	/** Mode as it can be for a mesh of Mergeable: a piece to be merged whose mesh cannot be keeps a body of its own, or, with
	 *  nothing to collide with, collides with nothing. */
	DREAMCITYELEMENTS_API EDreamCityCollision AsMergeable(EDreamCityCollision Mode, EDreamCityMergeable Mergeable);

	/** What of Mesh merging reads (FDreamCityMeshShapes), from its body: its spheres, boxes and capsules, and its convex shapes
	 *  as their boxes where they fill enough of them. */
	DREAMCITYELEMENTS_API FDreamCityMeshShapes ShapesOf(const UStaticMesh& Mesh);

	/** As ShapesOf reads a body's shapes, from them alone, and whether it collides as its triangles do. */
	DREAMCITYELEMENTS_API FDreamCityMeshShapes ShapesOf(const FKAggregateGeom& Geometry, bool bTriangles, UPhysicalMaterial* Material);

	/**
	 * Groups' pieces merged into their lots' bodies, in the space ToLocal takes the pieces' transforms into: each shape of
	 * each piece's mesh where the piece stands; boxes of the same plane, size and turn that meet edge to edge made one; a box
	 * wholly in another of its lot's left out; and each lot's shapes, of one physical material, in bodies of no more than
	 * MaxShapesPerBody, from the ground up. In the order of their lots' first pieces, then their materials'.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityLotBody> MergeLots(TConstArrayView<FDreamCityMergeGroup> Groups, const FTransform& ToLocal);

	/** Which of Table's pieces Shape stands for at Where, in the body's space: its one piece, or, of a box merged of several, the
	 *  one whose part holds Where, else the nearest. None where there is no such shape. */
	DREAMCITYELEMENTS_API FDreamCityId PieceAt(const FKAggregateGeom& Shapes, const FDreamCityLotShapes& Table, int32 Shape, const FVector& Where);
}
