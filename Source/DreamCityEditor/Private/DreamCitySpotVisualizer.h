// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

namespace DreamCityEditor
{
	/** A point component's points drawn in the level as the kit editor draws a slot's, while it is selected; and the kit's
	 *  slot it names read from its .dck as the name changes (UDreamCitySpotComponent::ReadKitInEditor). */
	void RegisterSpotVisualizer();
	void UnregisterSpotVisualizer();
}
