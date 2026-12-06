// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UStaticMesh;

namespace DreamCity::Agents
{
	/**
	 * What of a mesh drawn at Where takes the ground under Height over its lowest point: boxes in the world, square to its axes,
	 * as high as that and no higher -- a lamp's post and not its arm over the road; all of it, knocked over and lying; nothing
	 * of a sign or an awning that hangs higher than Height over the lowest of its own mesh. Of the simple shapes the mesh
	 * collides with -- a kit's boxes storey by storey (DreamCity::KitMeshes::SolidsOf), an imported mesh's UCX boxes or convex
	 * hulls -- the box round each that reaches down under it, where it stands; of a mesh with none, one box round its vertices
	 * that lie under it, where they can be read, else round its bounds. What it is made of is read once a mesh and kept; where
	 * it stands is taken each time, so what it takes follows it as it is turned. Into Out, after what is there. Game thread.
	 */
	DREAMCITYAGENTS_API void FootprintBelow(const UStaticMesh& Mesh, const FTransform& Where, double Height, TArray<FBox>& Out);
}
