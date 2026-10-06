// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityPCGRunner.h"

class UPCGSettings;

namespace DreamCityTests
{
	/** What one element run produced; see FDreamCityPCGRun. */
	using FPCGElementRun = FDreamCityPCGRun;

	/**
	 * Runs one PCG element to completion on the given inputs, without a graph, through the runner the layout
	 * uses (DreamCityElements' FDreamCityPCGRunner): its execution source is a transient PCG component in the
	 * editor's world, as PCG's own element tests have it.
	 */
	FPCGElementRun RunPCGElement(UPCGSettings* Settings, const FPCGDataCollection& Inputs, double TimeoutSeconds = 120.0);

	/** Adds one data to a collection on the given pin. */
	void AddInput(FPCGDataCollection& Collection, FName Pin, const UPCGData* Data);
}
