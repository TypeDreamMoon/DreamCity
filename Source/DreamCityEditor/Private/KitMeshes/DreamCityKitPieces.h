// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "KitMeshes/DreamCityKitPieceBuilder.h"

namespace DreamCity::KitMeshes
{
	/**
	 * One slot of a library kit and how its mesh is modelled. Size, Pivot, Forward and Up are the slot's, as its .dck
	 * gives them; Build fills the slot's box, in the slot's axes, so the mesh measures exactly what the .dck says.
	 */
	struct FKitPiece
	{
		/** The folder under /DreamCity/Kits its mesh goes in. */
		FString Kit;
		FName Slot;
		FVector Size = FVector::ZeroVector;
		FVector Pivot = FVector::ZeroVector;
		FVector Forward = FVector::XAxisVector;
		FVector Up = FVector::ZAxisVector;
		TFunction<void(FPieceBuilder&)> Build;

		/** A decal on the ground (a slot that says Decal = true): drawn in a decal material, so not Nanite, which draws none,
		 *  and with nothing to collide with. */
		bool bDecal = false;

		/** Light alone, a hologram's: drawn added over what is behind, so not Nanite, which draws nothing translucent, and
		 *  with nothing to collide with. */
		bool bLightOnly = false;

		/** /DreamCity/Kits/<Kit>/SM_<Slot> */
		FString MeshPath() const;
	};

	/** @dreamcity/kits/Tower: a stone tower with a glazed ground floor, window bays, corners, a cornice and a parapet. */
	TArray<FKitPiece> TowerPieces();

	/** @dreamcity/kits/Kyoto_A: a machiya's posts, noren doorway, shoji, koshi lattice and roof tiles. */
	TArray<FKitPiece> KyotoPieces();

	/** @dreamcity/kits/Medieval: a half-timbered town house's ground floor, upper panels and clay tiles; a town wall's
	 *  ashlar, merlons, slits and gate arch; a church's lancets, buttresses and slates; a market cross; a field's hedge,
	 *  grain and trees. */
	TArray<FKitPiece> MedievalPieces();

	/** @dreamcity/kits/Street: what stands along a modern street -- a lamp post leaning over the carriageway, a street tree
	 *  in its grate, a bollard, a bench and a kerb stone. */
	TArray<FKitPiece> StreetPieces();

	/** @dreamcity/kits/Interior: what furnishes a shop's room -- a counter, a register, shelves, a fridge, a window bar and its
	 *  stools, shelving, tables, chairs, racks and displays -- and the room: its panels, its front's lining, its floor, its
	 *  ceiling, its lamps and its staff door. */
	TArray<FKitPiece> InteriorPieces();

	/** @dreamcity/kits/Transit: a station hall's fare gates -- a cabinet and the flap that slides shut between two. */
	TArray<FKitPiece> TransitPieces();
}
