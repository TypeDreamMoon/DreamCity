// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/PrimitiveComponent.h"
#include "DreamCityCollision.h"
#include "DreamCityLotCollision.generated.h"

class UBodySetup;
class UDreamCityData;
class UStaticMesh;
struct FDreamCityCellPieces;
struct FDreamCityInstanceGroup;
struct FHitResult;

/**
 * One body of a lot's merged pieces (Runtime.md, A lot's collision): the simple shapes of the lot's pieces that stand still, in
 * a body setup of its own -- spheres, boxes and capsules alone, nothing to cook -- and which piece each shape is. It draws
 * nothing; it collides as the pieces' instanced meshes did, and is part of the navigation as they were.
 */
UCLASS(NotBlueprintable, ClassGroup = DreamCity, meta = (BlueprintSpawnableComponent = false))
class DREAMCITYELEMENTS_API UDreamCityLotCollisionComponent : public UPrimitiveComponent
{
	GENERATED_BODY()

public:
	UDreamCityLotCollisionComponent();

	/** Its body made Body's shapes, of Body's material, standing for Body's pieces, in its own space. */
	void SetBody(const FDreamCityLotBody& Body);

	/** Whether its body is Body already: the same shapes, material and pieces. */
	bool HasBody(const FDreamCityLotBody& Body) const;

	/** The piece Hit is on it: its shape's (FHitResult::ElementIndex), where it hit. None for a hit on another. */
	FDreamCityId PieceAt(const FHitResult& Hit) const;

	/** Turns off the shapes of Piece's that stand for it alone, or back on as they were made; whether every shape of its
	 *  here was one of those. A piece in a box merged of several is left colliding: false. False where none of its is here. */
	bool SetPieceCollision(const FDreamCityId& Piece, bool bOn);

	/** Whether it has a shape of Piece's. */
	bool HasPiece(const FDreamCityId& Piece) const;

	/** The city it is of (its package's name), for the cities' merged pieces to be found by (DreamCity::Collision::SetPieceCollision). */
	UPROPERTY()
	FName City;

	UPROPERTY()
	TObjectPtr<UBodySetup> Body;

	UPROPERTY()
	FDreamCityLotShapes Table;

	//~ UPrimitiveComponent
	virtual UBodySetup* GetBodySetup() override;
	virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	/** Each piece's shapes, made as they are first asked for. */
	mutable TMultiMap<FDreamCityId, int32> ShapesOfPiece;
	mutable bool bShapesOfPiece = false;

	void FindShapes() const;
	/** FindShapes, in a game's world. */
	void FindShapesInPlay() const;
};

namespace DreamCity::Collision
{
	/** What of each mesh merging reads, read once each: of a group's mesh, as its first material makes its shapes. */
	struct DREAMCITYELEMENTS_API FMeshShapesCache
	{
		FMeshShapesCache() = default;
		FMeshShapesCache(const FMeshShapesCache&) = delete;
		FMeshShapesCache& operator=(const FMeshShapesCache&) = delete;
		FMeshShapesCache(FMeshShapesCache&&) = default;
		FMeshShapesCache& operator=(FMeshShapesCache&&) = default;

		/** Mesh's shapes, made of what Materials' first says, else its own: its body's material, else its first material's. Each
		 *  mesh that cannot be merged is said once, DCK8006 or DCK8007. What it gives stays where it is as more are read, for as
		 *  long as the cache lives. */
		const FDreamCityMeshShapes& Of(const UStaticMesh& Mesh, TConstArrayView<FString> Materials);

	private:
		/** Each apart, where it stays: what Of gives is held to as more are read. */
		TMap<TPair<const UStaticMesh*, FString>, TUniquePtr<FDreamCityMeshShapes>> Read;
		TSet<const UStaticMesh*> Said;
	};

	/** How a group of pieces collides, as ModeOf says and its mesh allows (AsMergeable). */
	DREAMCITYELEMENTS_API EDreamCityCollision FinalModeOf(const FDreamCityInstanceGroup& Group, bool bMoves, const UStaticMesh* Mesh, FMeshShapesCache& Cache);

	/** Draws an instanced mesh of pieces as Mode says they collide: merged or none, with nothing colliding with it; its own, as it
	 *  is. */
	DREAMCITYELEMENTS_API void ApplyMode(UPrimitiveComponent& Component, EDreamCityCollision Mode);

	/** The bodies of a cell's merged pieces: of each group of Groups whose mode in Modes is Merged, in the space of a cell
	 *  standing at CellToWorld. */
	DREAMCITYELEMENTS_API TArray<FDreamCityLotBody> CellBodies(TConstArrayView<const FDreamCityInstanceGroup*> Groups, TConstArrayView<EDreamCityCollision> Modes,
		TConstArrayView<const UStaticMesh*> Meshes, const FTransform& CellToWorld, FMeshShapesCache& Cache);

	/** Owner's lot collision made Bodies: a component a body, attached to Parent -- or, bWorldSpace, under it standing at the
	 *  world's origin, the bodies in world space -- those it had reused in order and the rest destroyed, of City. Whether any
	 *  changed. */
	DREAMCITYELEMENTS_API bool SetLotCollision(AActor& Owner, USceneComponent* Parent, TArray<TObjectPtr<UDreamCityLotCollisionComponent>>& Components,
		TConstArrayView<FDreamCityLotBody> Bodies, FName City, bool bWorldSpace = false);

	/** Whether Components are Bodies already, in order. */
	DREAMCITYELEMENTS_API bool HasLotCollision(TConstArrayView<TObjectPtr<UDreamCityLotCollisionComponent>> Components, TConstArrayView<FDreamCityLotBody> Bodies);

	/** The piece Hit is: on a lot's merged collision, its shape's there; on a cell's instanced mesh of pieces, its instance's.
	 *  None for a hit on anything else. */
	DREAMCITYELEMENTS_API FDreamCityId PieceOf(const FHitResult& Hit);

	/** Piece's merged collision, in whichever of City's lot collision it is, put off or on again
	 *  (UDreamCityLotCollisionComponent::SetPieceCollision): what DreamCity::Drawn::SetPieceCollisionHook is given. */
	DREAMCITYELEMENTS_API bool SetPieceCollision(const UDreamCityData& City, const FDreamCityId& Piece, bool bOn);
}
