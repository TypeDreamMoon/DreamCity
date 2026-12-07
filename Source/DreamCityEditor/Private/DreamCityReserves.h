// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WorldPartition/WorldPartitionHandle.h"

class UDreamCityData;
class UWorld;

/** What standing a city's reserves' level instances in a map did (DreamCityEditor::PlaceReserves). */
struct FDreamCityReservesPlaced
{
	/** Level instances put in the map, and those already there moved to where the bake puts them now. */
	int32 Placed = 0;
	int32 Moved = 0;

	/** Reserves whose level is not there to stand on their lot (DCT6105), and level instances of reserves the city no longer
	 *  has, left where they stand (DCT6106). */
	TArray<FName> Missing;
	TArray<FName> Gone;

	/** The partitioned map's level instances of the city loaded to be found: held till the map is saved. */
	TArray<FWorldPartitionReference> Loaded;
};

namespace DreamCityEditor
{
	/** What a reserve's level instance is tagged with in a map, for the city Data is: found by it again however it was moved. */
	FName ReserveTag(const UDreamCityData& Data, FName Reserve);

	/**
	 * Stands a level instance of each of Data's reserves in World where the bake puts it (City.md, Reserves): one put there
	 * for a reserve that has none, one already there moved, nothing else of it touched -- not its level, not what is in it.
	 * One whose reserve the city no longer has is left where it stands, and said; none is ever deleted.
	 */
	FDreamCityReservesPlaced PlaceReserves(UWorld& World, const UDreamCityData& Data);
}
