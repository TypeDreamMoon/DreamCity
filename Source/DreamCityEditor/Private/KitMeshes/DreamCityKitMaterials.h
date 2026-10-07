// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "KitMeshes/DreamCityKitPieceBuilder.h"

class UMaterial;
class UMaterialInstanceConstant;
class UMaterialInterface;

namespace DreamCity::KitMeshes
{
	/** How a surface looks: the master material's parameters. */
	struct FSurfaceLook
	{
		/** sRGB. */
		FColor Colour = FColor(128, 128, 128);
		float Roughness = 0.8f;
		float Metallic = 0.0f;
		float Specular = 0.5f;
		/** How much each piece's brightness differs from the next, at random. */
		float InstanceVariation = 0.0f;
		/** How much it drifts over tens of metres of the world. */
		float WorldVariation = 0.0f;
		/** A fine mottle, a few centimetres across. */
		float Grain = 0.0f;
	};

	/** The master every library material instance is made from. */
	constexpr const TCHAR* MasterPath = TEXT("/DreamCity/Materials/M_Surface");

	/** /DreamCity/Kits/Materials/MI_<surface> */
	FString SurfaceMaterialPath(ESurface Surface);

	FSurfaceLook LookOf(ESurface Surface);

	/** The streets' surfaces, one per kind of street surface, by their paths under /DreamCity/Materials/Streets. */
	TArray<TPair<FString, FSurfaceLook>> StreetLooks();

	/**
	 * An opaque master: a base colour, roughness, metallic and specular, its brightness varied per instance, over the
	 * world and in a fine grain, by parameters that default to none.
	 */
	UMaterial* CreateMaster(UObject* Outer, FName Name);

	UMaterialInstanceConstant* CreateInstance(UObject* Outer, FName Name, UMaterialInterface* Master, const FSurfaceLook& Look);
}
