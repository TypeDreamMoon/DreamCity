// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace DreamCityEditor
{
	/**
	 * Removes the meshes baked of the city whose asset is CityPath that no map uses any more: the cell and lot meshes bakes
	 * once shared between maps (<asset>_Cells, <asset>_Lots), and those of maps it was baked into that are gone or were saved
	 * under another name since (<asset>_Worlds/<map>_<hash>). A mesh goes when it is a package on disk, is not loaded and no
	 * package the asset registry knows of refers to it -- an unsaved map's meshes are loaded, a saved map's are referred to
	 * by its cells. Nothing goes while the editor's registry is still finding assets; in a commandlet it searches them all
	 * first. Returns the packages removed.
	 */
	TArray<FString> RemoveUnusedMeshes(const FString& CityPath);
}
