// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityData.h"
#include "DreamCityFurnishing.h"
#include "DreamCityLotCollision.h"
#include "DreamCityRoomDrawing.generated.h"

class UDynamicMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/**
 * A shop's room drawn as it is furnished (DreamCity::Rooms::Grow, City.md, Rooms): its pieces in instanced meshes of its own,
 * one a mesh and its materials, as a bake gathers a building's -- laid a few at a time, as AddPending is asked to -- and its
 * floor and its ceiling, a game's surfaces, a mesh of their own, drawn at once. What draws the rooms near the player keeps one
 * a room, and lets it go with the room.
 */
UCLASS(ClassGroup = "Dream City")
class DREAMCITYELEMENTS_API UDreamCityRoomDrawing : public USceneComponent
{
	GENERATED_BODY()

public:
	/** Begins drawing Furnished, a room of a shop on Lot: its surfaces now, its pieces as AddPending lays them, and what each
	 *  piece takes up in the world, as its mesh is placed. Once. */
	void Draw(const FDreamCityFurnishing& Furnished, const FDreamCityId& Lot);

	/** Lays up to Budget more of its pieces; how many it laid. */
	int32 AddPending(int32 Budget);

	/** How many of its pieces are still to lay, and how many it has laid. */
	int32 PendingCount() const
	{
		return Pending;
	}

	int32 LaidCount() const
	{
		return Laid;
	}

	bool IsDrawn() const
	{
		return Pending == 0;
	}

	/** Each of its pieces' boxes in the world, as its mesh's bounds are placed, in the order the room was furnished; the
	 *  pieces of no mesh it could load, none. */
	const TArray<FBox>& PieceBoxes() const
	{
		return Boxes;
	}

	/** The same pieces as their meshes' own bounds and where each is placed: what a piece turned takes up, as it stands. */
	const TArray<TPair<FBox, FTransform>>& PiecePlacements() const
	{
		return Placements;
	}

	/** What it draws: an instanced mesh a mesh and its materials, and its surfaces. */
	const TArray<TObjectPtr<UInstancedStaticMeshComponent>>& PieceComponents() const
	{
		return Pieces;
	}

	const TArray<TObjectPtr<UDynamicMeshComponent>>& SurfaceComponents() const
	{
		return Surfaces;
	}

	virtual void OnUnregister() override;

private:
	UStaticMesh* MeshFor(const FString& Mesh);

	struct FPendingGroup
	{
		TWeakObjectPtr<UInstancedStaticMeshComponent> Component;
		FDreamCityInstanceGroup Group;
		int32 Next = 0;
	};
	TArray<FPendingGroup> Queue;
	int32 Pending = 0;
	int32 Laid = 0;
	TArray<FBox> Boxes;
	TArray<TPair<FBox, FTransform>> Placements;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pieces;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UDynamicMeshComponent>> Surfaces;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UStaticMesh>> Meshes;

	DreamCity::Collision::FMeshShapesCache CollisionShapes;
};
