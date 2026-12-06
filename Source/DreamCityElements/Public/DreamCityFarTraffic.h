// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityData;

// A baked city's far traffic (Far.md, Its traffic): its lanes, out past the vehicles about the players, as bands of moving
// lamps at night -- headlights toward the view, tail lamps away, brighter and closer before a stop line -- as many as the
// tide of the city's routines has out, worked out from what its bake kept.

namespace DreamCity::Far
{
	/** The master the far view draws its traffic with (made by the kit meshes commandlet). */
	inline constexpr const TCHAR* TrafficMasterPath = TEXT("/DreamCity/Materials/M_DreamCityFarTraffic.M_DreamCityFarTraffic");

	/** How long a band is at most, cm, and how high over its lane it is drawn: a car's lamps'. */
	inline constexpr double BandStep = 1000.0;
	inline constexpr double BandLift = 70.0;

	/** A lane's slots, cm: each holds a car or none, a car as long as CarLength at its start. */
	inline constexpr double SlotLength = 2500.0;
	inline constexpr double CarLength = 450.0;

	/** How fast the far cars go, cm a second; how much slower before a stop line, where they queue. */
	inline constexpr double CarSpeed = 1100.0;
	inline constexpr double QueueSpeed = 0.3;

	/** How far before a stop line cars queue, cm: closer, and their tail lamps lit as they brake. */
	inline constexpr double QueueReach = 3000.0;

	/** How bright a car's lamps are, as the vehicles' (DreamCity::Traffic::FLampIntensities' defaults): a headlight, a tail
	 *  lamp, a tail lamp braking. */
	inline constexpr float HeadlightBright = 60.0f;
	inline constexpr float TailBright = 6.0f;
	inline constexpr float BrakeBright = 30.0f;

	/** How near the players the vehicles are about, cm, where the far view's bands fade in from and are whole from, where the
	 *  city's traffic says nothing (UDreamCityTrafficComponent's SpawnRadius and DespawnRadius); and how many vehicles a
	 *  kilometre of lane (its Density). */
	inline constexpr float NearFrom = 30000.0f;
	inline constexpr float NearTo = 36000.0f;
	inline constexpr float LaneDensity = 12.0f;

	/** A band of a lane: where it starts and ends, how far along its lane it starts, cm, its lane's random, and how far from
	 *  its start its lane's stop line is, cm -- -1 where it has none ahead within reach. */
	struct FFarBand
	{
		FVector Start = FVector::ZeroVector;
		FVector End = FVector::ZeroVector;
		float Along = 0.0f;
		float Random = 0.0f;
		float ToStop = -1.0f;
	};

	/** What each band tells the far traffic's master of itself, by index. */
	namespace BandData
	{
		enum : int32
		{
			Along,
			Length,
			Random,
			ToStop,
			Count
		};
	}

	/** A city's lanes (UDreamCityData::Traffic) as bands no longer than BandStep, in their lanes' order, each along its lane
	 *  as its traffic runs. Reads City and nothing else, on any thread. */
	DREAMCITYELEMENTS_API TArray<FFarBand> BandsOf(const UDreamCityData& City);

	/** The tide of a city's traffic over a day, a quarter of an hour apart from midnight, 96 of them (DreamCity::Life::TideAt,
	 *  the city's as its vehicles take it). */
	DREAMCITYELEMENTS_API TArray<float> TideTableOf(const UDreamCityData& City);

	/** How likely a slot holds a car at a tide: of Density cars a kilometre; closer before a stop line. */
	DREAMCITYELEMENTS_API float OccupancyOf(float Density, float Tide, bool bQueue);

	/** Whether a car stands at a place of a band -- At cm along it -- Seconds into the game, the tide and density so: the
	 *  slot it is in moving on at CarSpeed (QueueSpeed of it queueing), holding a car by its lane's random and its number. */
	DREAMCITYELEMENTS_API bool CarAt(const FFarBand& Band, double At, double Seconds, float Density, float Tide);

	/**
	 * The far traffic's material code, as CarAt and the night light it: inputs Uv (the band's: X 0 to 1 along it, Y -0.5 to
	 * 0.5 across), Along, Length, Random, ToStop, Seconds, Tide, Density, Night, LampGlow, Glow, Toward (1 where the view is
	 * ahead of its cars, seeing their headlights) and Fade (0 near the players, 1 past them); returns its emissive colour.
	 */
	DREAMCITYELEMENTS_API FString TrafficCode();

	/**
	 * The far traffic's vertex code: inputs Local (the band's corner, cm, X along, Y across), LocalW (the same, world, as its
	 * instance places it), Pos (its place, world, before it is moved), Along (its band's way, world), CameraPos, TanHalfFov,
	 * ViewSize, Night and Fade; returns how far to move it -- across its band to face the view, a metre and a half wide or a
	 * pixel and a half -- or onto its start, by day or where the vehicles about the players stand for it.
	 */
	DREAMCITYELEMENTS_API FString TrafficFacingCode();
}
