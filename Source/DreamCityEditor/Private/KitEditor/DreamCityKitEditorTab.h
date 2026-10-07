// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The "Dream City Kits" tab: a nomad tab in the Window menu's Tools section, and DreamCity.Kits in the console. */
namespace DreamCity::KitEditor
{
	extern const FName TabName;

	void RegisterTab();
	void UnregisterTab();
}
