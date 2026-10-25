// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityProject.h"

class ADreamCityActor;
class UWorld;

namespace DreamCityEditor
{
	/** A city actor whose asset was baked from sources that have changed since, and what changed; or from a level that
	 *  has: what it read of it is not what is there now. */
	struct FDreamCityStaleCity
	{
		TWeakObjectPtr<ADreamCityActor> Actor;
		TArray<FDreamCitySourceChange> Changes;
		bool bLevel = false;

		/** What changed, to be said: each source, "(gone)" after one gone, and the level. */
		TArray<FString> Names() const;
	};

	/** Every city actor in World whose asset is no longer what its sources and its level compile to, in the order World
	 *  holds them. */
	TArray<FDreamCityStaleCity> StaleCities(UWorld& World, const FDreamCityProjectSources& Sources = FDreamCityProjectSources());

	/**
	 * Says so in the editor when a city falls behind its sources: when a map is opened, and when a .dct, .dcg or .dck
	 * under the package roots is written, a notification for each city actor of the editor's world that is out of date,
	 * naming what changed, with a link that compiles it. A city is told of once for each bake it falls behind. On a
	 * write, a city that follows its sources is made again instead, quietly: compiled where it is drawn as a preview, baked
	 * into its cells again where it is baked into them. And when what a city that does not follow its level read of it
	 * changes, it is looked at again, and told of if it fell behind.
	 */
	void RegisterStaleSourceWatch();
	void UnregisterStaleSourceWatch();
}
