// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityPlotActor;
class ADreamCityZoneActor;
class AActor;

// What a city reads of its level -- its splines and its ground -- followed: an actor there moved, reshaped, renamed,
// added or deleted marks each city that read it, and the end of the frame compiles each marked city again once.
namespace DreamCityEditor
{
	/** Starts watching, returning true only when this call installed the watch. */
	bool RegisterLevelWatch();
	void UnregisterLevelWatch();

	/** What every change to an actor of an editor world comes to: the cities that read it, where it is now or where it
	 *  was (OldPath, empty when it did not move), marked. A zone is read by no path: a change to one marks the cities it
	 *  belongs to (ZoneChanged). Returns how many. */
	int32 LevelActorChanged(const AActor& Actor, const FString& OldPath, bool bInteractive);

	/** What a change to a plot comes to (DreamCityPlotWatch.cpp): the plot drawn again, and each city it is for -- or was
	 *  for, when it was just given another -- marked. Returns how many. */
	int32 PlotChanged(const ADreamCityPlotActor& Plot, bool bInteractive);

	/** What a change to a zone comes to: the cities it belongs to marked, or every city of its world when its City is
	 *  what changed, since the city it belonged to is then one it no longer names. Returns how many. */
	int32 ZoneChanged(const ADreamCityZoneActor& Zone, bool bInteractive, bool bCityChanged);
}
