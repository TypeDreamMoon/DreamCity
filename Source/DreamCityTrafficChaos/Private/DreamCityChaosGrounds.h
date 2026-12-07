// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityChaosVehicle;

/**
 * What the wheels of the traffic's Chaos vehicles stand on, forgotten as a body leaves the physics scene (Traffic.md, Wheeled
 * vehicles). The engine's suspension keeps the body its wheel last stood on, to push against, and leaves it there when that
 * body is taken away -- only a vehicle that drives on finds what it stands on now. One that stands still asleep, is moved
 * along kinematically or is put away keeps it, and the physics step reads what is no more as it next puts the suspension in
 * its graph: a crash. So, whenever a body leaves a world's physics scene, every suspension of the vehicles in it forgets what
 * it stands on, before the step that takes that body away; one that drives on finds it again in its next step.
 */
namespace DreamCity::Traffic::ChaosGrounds
{
	/** Vehicle, begun play, is watched over while it is in its world. */
	void Add(ADreamCityChaosVehicle& Vehicle);

	/** And no more, ending play. */
	void Remove(ADreamCityChaosVehicle& Vehicle);
}
