// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;
class UDreamCityData;
class UWorld;
struct FDreamCityDiagnostic;

// A compiled city in a level: what the commandlet and a city actor's Compile share.
namespace DreamCityEditor
{
	/** The actor drawing Data in World -- the one already drawing it or compiled from City, else a new one at the
	 *  origin -- set to draw Data, compiled from City. */
	ADreamCityActor& PlaceCity(UWorld& World, UDreamCityData& Data, const FString& City);

	/** A new map's furniture: a movable sun, a sky light, an atmosphere and fog, and the editor looking down over the
	 *  whole city from its south-west. */
	void FurnishNewMap(UWorld& World, const UDreamCityData& Data);

	/** Saves every dirty package: the world's, its actors' and objects' own (deleting those of actors that are gone),
	 *  and the assets a bake wrote. For the commandlet: nothing else is dirty there. */
	bool SaveAll();

	/** Compiles the actor's Source with its level's splines, bakes it into the actor's asset (a new one under
	 *  /Game/DreamCity when it has none) and draws it; what is said goes to the Dream City message log. False when it
	 *  does not compile. */
	bool CompileActor(ADreamCityActor& Actor);

	/** Compiles as CompileActor does, then bakes the city into cell actors in the actor's level. The cell actors stay
	 *  loaded until the next bake, so a partitioned world keeps them for the save. */
	void BakeActor(ADreamCityActor& Actor);

	/** Brings up the Dream City Hand Edits tab. */
	void OpenHandEdits();

	/** Every error, and the first WarningsShown warnings, to the log; the rest counted. */
	void LogDiagnostics(TConstArrayView<FDreamCityDiagnostic> Diagnostics, int32 WarningsShown);
}
