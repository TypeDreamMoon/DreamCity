// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

// What a city reads of its level -- its splines and its ground -- followed: an actor there moved, reshaped, renamed,
// added or deleted marks each city that read it, and the end of the frame compiles each marked city again once.
namespace DreamCityEditor
{
	/** Starts watching, returning true only when this call installed the watch. */
	bool RegisterLevelWatch();
	void UnregisterLevelWatch();

	/** What every change to an actor of an editor world comes to: the cities that read it, where it is now or where it
	 *  was (OldPath, empty when it did not move), marked. Returns how many. */
	int32 LevelActorChanged(const AActor& Actor, const FString& OldPath, bool bInteractive);
}
