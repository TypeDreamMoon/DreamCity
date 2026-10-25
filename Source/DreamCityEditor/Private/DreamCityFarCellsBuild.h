// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;

namespace DreamCityEditor
{
	/** The cell size a city actor's far cells are made at: its Dream City Runtime component's, else the size they were
	 *  made at last, else a runtime component's default. */
	double FarCellSizeOf(const ADreamCityActor& Actor);

	/**
	 * What a city actor's BuildFarCells does: makes its baked city's far cells (DreamCity::Project::MakeFarCells) at
	 * FarCellSizeOf, marks the asset to be saved and says what it made in the Dream City message log. Returns how many;
	 * none, with the reason in the log, for a city not compiled.
	 */
	int32 BuildFarCells(ADreamCityActor& Actor);
}
