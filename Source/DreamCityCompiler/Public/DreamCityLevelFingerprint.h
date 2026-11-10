// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;
class UWorld;

namespace DreamCity::Project
{
	/**
	 * What of World a city read, as one number: the actors at the paths it read and in the folders among them -- its Dream
	 * City splines, its paint, the actors of its ground -- and the zones and plots that are for For (null: every one), each
	 * by its path, class and properties and its components', an object it names by the object's path. Moving, reshaping or
	 * editing any of them changes it; changing anything else of the level does not. A landscape's heights are no property,
	 * and sculpting it is not seen. 0 when the city read nothing of the level.
	 */
	DREAMCITYCOMPILER_API uint64 LevelFingerprint(const UWorld& World, const ADreamCityActor* For, TConstArrayView<FString> LevelPaths);
}
