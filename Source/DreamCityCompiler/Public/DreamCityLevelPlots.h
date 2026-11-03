// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"

class ADreamCityActor;
class UWorld;
struct FDreamCityCompiledCity;

/**
 * The Dream City plots of a world, as a city reads them (ADreamCityPlotActor): each a landmark of the city, named after the
 * plot's identity, so that moving, reshaping or renaming the plot keeps the lot that hangs off it. Read in the editor and in
 * a commandlet that has loaded the map alike; a .dct names none of them.
 *
 * The landmarks come in order of the plots' paths, then their names, whatever order the level holds the actors in.
 */
class DREAMCITYCOMPILER_API FDreamCityLevelPlots final
{
public:
	/** The plots of World that are for City; a null City is every plot (ADreamCityPlotActor::Serves). */
	explicit FDreamCityLevelPlots(const UWorld& World, const ADreamCityActor* City = nullptr);

	const TArray<FDreamCityLandmark>& GetLandmarks() const
	{
		return Landmarks;
	}

	/**
	 * Adds the landmarks to a city compiled from its .dct, after the ones it declares, and the heights of the stand-ins
	 * among its expressions. A plot that names a grammar the city does not import is said (DCT2092) and its lot is left empty.
	 */
	void AddTo(FDreamCityCompiledCity& City) const;

private:
	TArray<FDreamCityLandmark> Landmarks;

	/** The lots claimed by plots, and the plots' Use and Story. */
	TMap<FDreamCityId, TPair<FName, FName>> Claimed;

	/** The ways out marked on the buildings made by hand on the lots plots claimed. */
	TMap<FDreamCityId, TArray<FDreamCityHandDoor>> ClaimedDoors;

	/** Per landmark, the height of its stand-in, cm; 0 for none. */
	TArray<double> Heights;
};
