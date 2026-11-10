// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;
struct FDreamCityLayout;

namespace DreamCityEditor
{
	/** What a city actor's Keep Small Roads does: its fills' roads and blocks as last baked (UDreamCityData::FilledStreets)
	 *  into its overrides, made for it where it has none; said in the Dream City message log. Returns how many roads. */
	int32 KeepSmallRoads(ADreamCityActor& Actor);

	/** What its Replan Small Roads does: the kept roads and blocks in the box of the level's other selected actors, in plan,
	 *  or every one with none selected, let go (DreamCity::Kept::Replan), and the city compiled again. Returns how many went. */
	int32 ReplanSmallRoads(ADreamCityActor& Actor);

	/** What drawing a city's small roads as splines did. */
	struct FDreamCityDrawnSmallRoads
	{
		int32 Streets = 0;
		int32 Blocks = 0;

		/** Where the splines are, "<city>/Streets". */
		FString Folder;

		/** The .dct had no streets() reading the folder, and was given one. */
		bool bStatementAdded = false;

		/** Why nothing was drawn; empty where something was. */
		FText Error;
	};

	/**
	 * The small roads the city's fills laid as last baked (UDreamCityData::FilledStreets), or as AsBuilt laid them where it is
	 * given -- the city built now, which a bake made by an older DreamCity may not be -- in the blocks Box touches, in plan,
	 * drawn as Dream City splines in the folder <city>/Streets of the actor's world: each of its road's class, its points
	 * straight ones, holding its road's identity and the fill that laid it (DreamCity::Kept::DrawnGuid), so the city stays the
	 * same. Their blocks are kept in the actor's overrides, so their fills lay nothing again, and any of their roads kept
	 * there before goes from there: the spline holds it now. A street along a landmark's ground follows the ground: it is
	 * kept there instead, not drawn. A .dct with no streets("<city>/Streets") in its network is given one. Undoable but for
	 * the .dct; compiles nothing.
	 */
	FDreamCityDrawnSmallRoads DrawSmallRoadsIn(ADreamCityActor& Actor, const FBox2D& Box, const FDreamCityLayout* AsBuilt = nullptr);

	/** What a city actor's Draw Small Roads As Splines does: DrawSmallRoadsIn the box of the level's other selected actors,
	 *  in plan, or everywhere with none selected and no more than 500 roads; said in the Dream City message log, and the
	 *  city compiled again. Returns how many roads were drawn. */
	int32 DrawSmallRoads(ADreamCityActor& Actor);
}
