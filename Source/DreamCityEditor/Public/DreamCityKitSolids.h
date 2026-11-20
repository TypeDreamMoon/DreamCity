// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FMeshDescription;
class UBodySetup;
class UStaticMesh;

// What a body meets of a kit's piece: boxes storey by storey up from its foot, each round what the piece has there. The
// library's kits are made with them (the KitMeshes commandlet), and any static mesh may be given them -- a project's own
// kit imported from its modelling tool, say -- so a car, a person or a player stands against what is there and nothing
// wider (DreamCity.Editor.KitMeshes.NoPieceCollidesBelowTwoMetresWiderThanItStands).

namespace DreamCity::KitMeshes
{
	/** How tall each storey of what a body meets of a piece is, cm: a car stands within the first, a bus within two. */
	inline constexpr double SolidStorey = 200.0;

	/** Two storeys' boxes this near alike across are one, cm. */
	inline constexpr double SolidAlike = 0.01;

	/**
	 * What a body meets of a piece: for each storey of SolidStorey up from its foot, a box round what it has there -- its
	 * faces cut at the storey's floor and ceiling -- and storeys alike across one box. A lamp's post is a box up to its arm,
	 * and its arm one over it; a wall one box from its foot to its top; nothing where a storey has nothing.
	 */
	DREAMCITYEDITOR_API TArray<FBox> SolidsOf(const FMeshDescription& Description);

	/** Solids into a body: a box each, every query of it answered by them as simple as complex. */
	DREAMCITYEDITOR_API void AddSolids(UBodySetup& Body, TConstArrayView<FBox> Solids);

	/**
	 * A static mesh made to collide as a kit's piece does: its simple collision, whatever it was, made again of SolidsOf its
	 * source (AddSolids). False, and the mesh as it was, where it has no source to read or nothing in it.
	 */
	DREAMCITYEDITOR_API bool CollideAsSolids(UStaticMesh& Mesh);
}
