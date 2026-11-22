// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"

class ADreamCityActor;
class ADreamCityZoneActor;
class UDreamCityData;
class UDreamCityOverrides;
class UWorld;
struct FDreamCityBuiltCity;
struct FDreamCityDiagnostic;

/** What the last compile of a city in the editor found. */
struct FDreamCityCompileRecord
{
	FString Source;
	FString File;
	bool bBuilt = false;
	double Seconds = 0;
	FDateTime When;
	TArray<FDreamCityDiagnostic> Diagnostics;

	/** The districts the .dct declares, in the order it declares them: what a zone can name. */
	TArray<FName> Districts;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnDreamCityCompiled, ADreamCityActor&);

// A compiled city in a level: what the commandlet and a city actor's Compile share.
namespace DreamCityEditor
{
	/** The actor drawing Data in World -- the one already drawing it or compiled from City, else a new one at the
	 *  origin -- set to draw Data, compiled from City. */
	ADreamCityActor& PlaceCity(UWorld& World, UDreamCityData& Data, const FString& City);

	/** A new map's furniture: a movable sun, a sky light, an atmosphere and fog, and the editor looking down over the
	 *  whole city from its south-west. */
	void FurnishNewMap(UWorld& World, const UDreamCityData& Data);

	/** Saves every dirty package under Root (every one, without it): the world's, its actors' and objects' own (deleting
	 *  those of actors that are gone), and the assets a bake wrote. For the commandlet: nothing else is dirty there. */
	bool SaveAll(const FString& Root = FString());

	/**
	 * Takes away what a city's bake kept beside its asset for its words and its plates and no longer uses: its own children of
	 * materials ("<city>_Words_...", "<city>_Plates_...") its tables of them (FDreamCityExpansion::WordMaterials,
	 * PlateMaterials) no longer name, its atlases ("<city>_Words", "<city>_Plates") where it keeps none, and its raised words'
	 * meshes ("<city>_Raised_...") none of its raised words (RaisedWords) is made into -- each only where
	 * nothing else refers to it, loaded or on disk; the city's own
	 * asset, whose references are as it is now, does not count. The paths of those taken away, sorted.
	 */
	TArray<FString> DropUnusedWords(UDreamCityData& Data);

	/** Compiles the actor's Source with its level's splines, bakes it into the actor's asset (a new one under
	 *  /Game/DreamCity when it has none) and draws it; what is said goes to the Dream City message log. Quiet, as when
	 *  the city follows a change, it shows no progress and says nothing there: what it found is its LastCompile. False
	 *  when it does not compile. */
	bool CompileActor(ADreamCityActor& Actor, bool bQuiet = false);

	/** Compiles as CompileActor does, then bakes the city into cell actors in the actor's level. The cell actors stay
	 *  loaded until the next bake, so a partitioned world keeps them for the save. */
	void BakeActor(ADreamCityActor& Actor, bool bQuiet = false);

	/** What the last compile of the actor in this session found; null before the first. */
	const FDreamCityCompileRecord* LastCompile(const ADreamCityActor& Actor);

	/** The districts of the cities a zone is for, as their last compile in this session found them, each once, in the order
	 *  they were declared: what the zone's District can be picked from. Empty before any compile of them. */
	TArray<FName> DistrictsFor(const ADreamCityZoneActor& Zone);

	/** Broadcast after every compile of a city in the editor, whether it compiled or not. */
	FOnDreamCityCompiled& OnCityCompiled();

	/** The overrides of a city actor: the asset it has, else a new one made beside its own asset (<asset>_Overrides) and set on
	 *  the actor -- what a hand edit is first kept in. Null for a city with no asset yet. */
	UDreamCityOverrides* OverridesOf(ADreamCityActor& City);

	/** Brings up the Dream City Hand Edits tab. */
	void OpenHandEdits();

	/**
	 * What a compile said, for tools to read: the city, when, the sources it read with the fingerprints of their text,
	 * its counts, and every diagnostic with its file (full path), line and column, as JSON at Path. Built is null when
	 * the city did not compile.
	 */
	bool WriteReport(const FString& Path, const FString& City, const FString& File, const TMap<FString, FString>& Sources,
		TConstArrayView<FDreamCityDiagnostic> Diagnostics, const FDreamCityBuiltCity* Built);

	/** Where a compile in the editor reports a city's source to: Saved/DreamCity/Diagnostics/<source>.json, the source
	 *  -- "@game/cities/Tokyo" -- made a file name, game_cities_Tokyo. */
	FString ReportPathOf(const FString& Source);

	/** Every error, and the first WarningsShown warnings, to the log; the rest counted. */
	void LogDiagnostics(TConstArrayView<FDreamCityDiagnostic> Diagnostics, int32 WarningsShown);

	/** Why a city's asset should be baked again, one line a reason; none when it is what its sources make with this
	 *  build: a source changed or gone since the bake, grammars baked in a form this build no longer reads, or an asset
	 *  saved by an older DreamCity, which lacks what later versions add. */
	TArray<FString> WhyToBakeAgain(const UDreamCityData& Data);
}
