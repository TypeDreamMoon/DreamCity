// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// What hands do with a road's identity: a copy is told it is a new road; a road that shares its identity with another
// is given one of its own; a road drawn again to replace an old one takes the old one's -- from the actors' context
// menu, the first in the details of a Dream City spline too.
namespace DreamCityEditor
{
	void RegisterIdentityTools();
	void UnregisterIdentityTools();
}
