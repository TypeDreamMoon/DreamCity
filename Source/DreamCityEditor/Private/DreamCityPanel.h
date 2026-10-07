// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// The Dream City tab: every city of the level, whether it is up to date, and what its last compile found, each
// diagnostic a link to its line in the source.
namespace DreamCityEditor
{
	void RegisterPanel();
	void UnregisterPanel();

	/** Brings up the Dream City tab. */
	void OpenPanel();
}
