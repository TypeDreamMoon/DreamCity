// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * How much of a baked city's far view is drawn (Far.md, Its settings): its quality, from what the game, the project and the
 * engine's scalability say, under what the city's actor allows; and what each quality draws.
 */
namespace DreamCity::Far
{
	/** Its qualities: none of it; its boxes in bands, lit at night by the share of their windows, its ground, its street and
	 *  aviation lights; all of it; and all of it graded far away -- as Full, its grades far away not made yet (Far.md). */
	namespace Quality
	{
		enum : int32
		{
			Off = 0,
			Light = 1,
			Full = 2,
			Graded = 3,
			Most = Graded,
		};
	}

	/** What says to follow what comes after it: DreamCity.Far.Quality's default, and the project's. */
	inline constexpr int32 Auto = -1;

	/** The far view's quality of the engine's view distance quality (sg.ViewDistanceQuality): 0 and 1 light, 2 full, 3 graded. */
	DREAMCITYELEMENTS_API int32 QualityOfViewDistance(int32 ViewDistance);

	/**
	 * The quality a city's far view is drawn at: what the game says (DreamCity.Far.Quality, Auto to follow on), else what the
	 * project does (UDreamCityFarSettings::DefaultQuality, Auto to follow on), else as the engine's view distance quality --
	 * no higher than its city's actor allows (UDreamCityFarComponent::MaxQuality).
	 */
	DREAMCITYELEMENTS_API int32 QualityOf(int32 Game, int32 Project, int32 ViewDistance, int32 Most);

	/** Which kinds of its lights a quality draws, a bit each by EFarLightKind: none, the street and aviation lights, all. */
	DREAMCITYELEMENTS_API uint32 LightKindsAt(int32 Quality);

	/** Whether a quality draws its buildings' facades, and its traffic. */
	inline bool FacadesAt(const int32 Quality) { return Quality >= Quality::Full; }
	inline bool TrafficAt(const int32 Quality) { return Quality >= Quality::Full; }

	/** The light far view's material: the buildings' master, its facades off (Parameters::Facades), made by the kit meshes
	 *  commandlet. */
	inline constexpr const TCHAR* LiteInstancePath = TEXT("/DreamCity/Materials/MI_DreamCityFarLite.MI_DreamCityFarLite");

	/** A light box's bays along each face, cm: its windows a bay wide each, a storey high. */
	inline constexpr double LiteBay = 350.0;

	/**
	 * A light box's window, its Bay-th along Face (0 +X, 1 -X, 2 +Y, 3 -Y) on its Row-th storey, Rise cm over its building's
	 * foot: its light (FDreamCityGrammarInstance::Light) as the near windows are lit by, of what its box says -- what it is for
	 * (a home where it says nothing), its shops' hours and its building's random -- and its own random, which stands for its
	 * household: as many of them lit at an hour as the near windows of that use, not the same ones.
	 */
	DREAMCITYELEMENTS_API FVector3f LiteWindowLight(float Use, float Hours, float Random, int32 Face, int32 Bay, int32 Row, float Rise);

	/**
	 * The light box's windows as material code, for a Custom node: inputs Local (its local position), HalfX, HalfY, Height,
	 * Storey, Random, Use, Hours, RiseBase (its custom data), Hour, Night, ShopGlow, WindowGlow and Glow; returns its emissive,
	 * each window lit as LiteWindowLight and DreamCity::Night::WindowLit have it, coloured as the near ones are.
	 */
	DREAMCITYELEMENTS_API FString LiteWindowsCode();
}
