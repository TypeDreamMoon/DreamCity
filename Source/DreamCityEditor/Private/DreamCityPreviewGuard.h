// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// A city actor never draws a city that has baked cells in its level too: the city would be drawn twice. The commandlet's
// -Preview refuses such a map (CanPreviewCity); this does the same for the Details panel. Ticking bPreview, or giving
// a previewing actor such a city, turns the preview off again and says why, in the Dream City message log and in a
// notification.
namespace DreamCityEditor
{
	/** Starts guarding, returning true only when this call installed the guard. */
	bool RegisterPreviewGuard();
	void UnregisterPreviewGuard();
}
