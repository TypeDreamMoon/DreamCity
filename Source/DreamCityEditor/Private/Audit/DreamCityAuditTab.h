// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** The "Dream City Audit" tab: a nomad tab in the Window menu's Tools section, and DreamCity.Audit in the console. */
namespace DreamCity::AuditPanel
{
	extern const FName TabName;

	void RegisterTab();
	void UnregisterTab();
}
