// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityProject.h"

class ADreamCityActor;
class UWorld;

namespace DreamCityEditor
{
	/** A city actor whose asset was baked from sources that have changed since, and what changed. */
	struct FDreamCityStaleCity
	{
		TWeakObjectPtr<ADreamCityActor> Actor;
		TArray<FDreamCitySourceChange> Changes;
	};

	/** Every city actor in World whose asset is no longer what its sources compile to, in the order World holds them. */
	TArray<FDreamCityStaleCity> StaleCities(UWorld& World, const FDreamCityProjectSources& Sources = FDreamCityProjectSources());

	/**
	 * Says so in the editor when a city falls behind its sources: when a map is opened, and when a .dct, .dcg or .dck
	 * under the package roots is written, a notification for each city actor of the editor's world that is out of date,
	 * naming what changed, with a link that compiles it. A city is told of once for each bake it falls behind. On a
	 * write, a city drawn as a preview that follows its sources is compiled again instead, quietly.
	 */
	void RegisterStaleSourceWatch();
	void UnregisterStaleSourceWatch();
}
