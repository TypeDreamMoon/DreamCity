// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityCrowdComponent;
class UWorld;

// A city's people treading on the trodden ground round the player (DreamCity::Trails; Environment.md, Trodden ground): its
// actors' and its far ones' alike, the simulation's places and speeds read as they are -- nothing of how it walks them.
namespace DreamCity::CrowdTrails
{
	/** Adds Crowd's people walking within the map to its world's trodden ground, by Name: at most MaxPeople, nearest the player
	 *  first, while DreamCity.Trails.Writers.Crowd says. */
	void Add(UDreamCityCrowdComponent& Crowd, FName Name);
	void Remove(const UWorld* World, FName Name);
}
