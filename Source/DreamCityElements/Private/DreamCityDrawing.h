// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "DynamicMesh/DynamicMesh3.h"

class UMaterialInterface;

// How a city's surfaces are drawn by what draws them in the level without baking them into assets: the city actor's
// preview and the cities grown at run time.

namespace DreamCityDrawing
{
	/** Kit pieces drawn as boxes: not a surface kind, but drawn in a colour of its own. */
	constexpr uint8 BoxKind = 0xFF;

	/** The surfaces as one mesh, a material slot per surface in order; texture coordinates in metres. */
	UE::Geometry::FDynamicMesh3 MeshOf(TConstArrayView<FDreamCitySurfaceMesh> Surfaces);

	/** The material a surface of a kind asks for (empty for boxes), or, where that does not load, the engine's basic
	 *  shape material in a muted colour of its kind, made for Outer. */
	UMaterialInterface* MaterialFor(UObject* Outer, uint8 Kind, const FString& Material);
}
