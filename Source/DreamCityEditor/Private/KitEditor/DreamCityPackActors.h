// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.h"

class AStaticMeshActor;
class UWorld;

/**
 * A kit's pack (Kits.md, Packs) and the hand-placed actors it is made of, either way: a group of static mesh actors
 * arranged by hand saved as a pack's pieces, and a pack's pieces spawned as actors to arrange again. A piece is said as
 * the city lays it -- where its slot's pivot stands, turned into the scope's axes -- so the actors stand as the bake
 * draws the pack.
 */
namespace DreamCityEditor::Packs
{
	/** What a pack's actors are tagged with: the kit's package and the pack, so saving them again writes the same pack. */
	FName TagOf(const FString& Kit, const FString& Pack);

	/** The kit and the pack an actor was spawned for, from its tag; false where it carries none. */
	bool PackOf(const AActor& Actor, FString& OutKit, FString& OutPack);

	/** Where a pack of these actors has its origin: in plan where the last of them stands -- the one an editor selects
	 *  last, its pivot -- at the height of the lowest of their feet. */
	FVector OriginOf(TConstArrayView<const AStaticMeshActor*> Actors);

	/**
	 * Each actor as a piece of a pack whose origin is at Origin: by the kit's slot whose mesh it draws, the first, turned
	 * back out of the slot's MeshRotation -- else by its mesh's path -- at its place less Origin. An actor of a slot that
	 * turns nothing keeps its rotation as it was set, to the bit. An actor with no mesh is no piece.
	 */
	TArray<FDreamCityKitPackMember> PiecesOf(TConstArrayView<const AStaticMeshActor*> Actors, const FDreamCityKit& Kit, const FVector& Origin);

	/** Where each piece of Pack is drawn with its origin at Origin, and the mesh it is drawn with: as the bake draws it. */
	bool DrawnAt(const FDreamCityKit& Kit, const FDreamCityKitPackMember& Member, const FVector& Origin, FString& OutMesh, FTransform& OutTransform);

	/**
	 * Spawns Pack's pieces in World as static mesh actors, its origin at Origin, each tagged TagOf(Kit, Pack) and labelled
	 * after the pack, in a folder of its own, in one transaction; an actor of a slot that turns nothing gets its piece's
	 * rotation as written. A piece whose mesh cannot be loaded is not spawned.
	 */
	TArray<AStaticMeshActor*> Spawn(UWorld& World, const FDreamCityKit& Kit, const FString& KitName, const FDreamCityKitSlot& Pack, const FVector& Origin);
}
