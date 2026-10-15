// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DynamicMesh/DynamicMesh3.h"

class UDynamicMeshComponent;
class UMaterialInterface;

// How a city's surfaces are drawn by what draws them in the level without baking them into assets: the city actor's
// preview and the cities grown at run time.

namespace DreamCityDrawing
{
	/** Kit pieces drawn as boxes: not a surface kind, but drawn in a colour of its own. */
	constexpr uint8 BoxKind = 0xFF;

	/** The surfaces as one mesh, a material slot per surface in order; texture coordinates in metres. A surface that keeps
	 *  what a mesh authored -- normals, tangents, colours, texture coordinates past the first -- is drawn with it; the
	 *  normals and tangents of the others are computed. */
	UE::Geometry::FDynamicMesh3 MeshOf(TConstArrayView<FDreamCitySurfaceMesh> Surfaces);

	/** Gives a component a mesh MeshOf made. Tangents that surfaces kept are used as they are, and colours are taken as a
	 *  static mesh takes them; otherwise the tangents are computed along the texture, so that a material's normals -- a
	 *  roof's tiles drawn flat -- lie the way it runs. */
	void SetMesh(UDynamicMeshComponent& Component, UE::Geometry::FDynamicMesh3&& Mesh);

	/** Makes a component of surfaces the ground that is walked on, built against and dropped on: it blocks as the mesh it
	 *  is, its collision cooked off the game thread. Before it is registered. */
	void Collide(UDynamicMeshComponent& Component);

	/** The material a surface of a kind asks for (empty for boxes), or, where that does not load, the engine's basic
	 *  shape material in a muted colour of its kind, made for Outer. */
	UMaterialInterface* MaterialFor(UObject* Outer, uint8 Kind, const FString& Material);
}
