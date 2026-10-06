// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"

namespace DreamCityTests
{
	/** The twin towns' districts, by their index in the definition. */
	enum ETwinDistrict
	{
		OldDistrict,
		QuarterDistrict,
		DenseDistrict,
		SparseDistrict,
		NewDistrict,
	};

	/**
	 * A city of four districts on two levels, 400 m by 300 m inside a boundary, quartered by two arterials. The old
	 * town is wherever the named old-town area is: organic lanes, low Kyoto houses and one market block. The south-east
	 * quarter is a patchwork whose patches are dense or sparse by the noise field, each with a grid of its own.
	 * Everything else is the new town: a grid, heights that drift with noise from NewLow to NewHigh (cm), a share of
	 * park.
	 */
	FDreamCityDefinition TwinTowns(double NewLow = 1200.0, double NewHigh = 4000.0);

	/** The twin towns written as a .dct. It compiles to TwinTowns() except for the boundary's source GUID: the text
	 *  draws the boundary, and so names it Boundary where TwinTowns() calls it Edge. */
	const TCHAR* TwinTownsSource();
}
