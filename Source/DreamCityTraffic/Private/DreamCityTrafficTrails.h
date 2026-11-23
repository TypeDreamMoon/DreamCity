// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityTrafficComponent;
class UWorld;

// A city's vehicles' wheels treading on the trodden ground round the player (DreamCity::Trails; Environment.md, Trodden
// ground): the simulation's places, speeds and kinds' sizes read as they are -- nothing of how it drives them.
namespace DreamCity::TrafficTrails
{
	/** Adds Traffic's vehicles within the map to its world's trodden ground, by Name, four wheels each: at most MaxVehicles,
	 *  nearest the player first, while DreamCity.Trails.Writers.Vehicles says. */
	void Add(UDreamCityTrafficComponent& Traffic, FName Name);
	void Remove(const UWorld* World, FName Name);
}
