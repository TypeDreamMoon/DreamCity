// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityData;
struct FDreamCityNightLight;

// What of a city the bridge tells DreamDynamicWorld of, where the project has it (Environment.md, With DreamDynamicWorld): the
// roofs over its roads -- under a raised road, through a tunnel -- its shops' rooms with their doors and windows, and how its
// lights glow on the night sky. Worked out from the city's data alone, the same with DreamDynamicWorld or without.

namespace DreamCity::DynamicWorldPlaces
{
	/** A box: its middle and the way it faces (+X), half its size, cm; and how far it is from the view, level. */
	struct FPlaceBox
	{
		FTransform Transform;
		FVector Extent = FVector::ZeroVector;
		double Distance = 0.0;
		/** Closed round, a tunnel's: the wind kept out as well as the rain. */
		bool bClosed = false;
	};

	/** A door or window in a room's wall: its middle, facing out of the room (+X); how wide and how high, cm; a door's. */
	struct FPlaceOpening
	{
		FTransform Transform;
		float Width = 0.0f;
		float Height = 0.0f;
		bool bDoor = false;
	};

	/** A room: the box round it, its longest wall along X, and its doors and windows. */
	struct FPlaceRoom
	{
		FPlaceBox Box;
		TArray<FPlaceOpening> Openings;
	};

	/** How deep the shelter under a raised road reaches, from its deck down, and how high one through a tunnel, from the road
	 *  up, cm; how long one box of either is at most, cm, and how far off the road's line it may bend in one. */
	inline constexpr double UnderDeck = 800.0;
	inline constexpr double DeckThickness = 100.0;
	inline constexpr double TunnelHeight = 600.0;
	inline constexpr double LongestStretch = 6000.0;
	inline constexpr double StretchBend = 100.0;

	/** Adds to Out a box under each stretch of City's raised roads, from below its deck UnderDeck down (bTunnel false), or
	 *  over each stretch of its tunnels' roads, from the road TunnelHeight up (bTunnel true), as wide as the road and its
	 *  walkways: those within Reach of View, level. */
	void AddShelters(const UDreamCityData& City, const FVector& View, double Reach, bool bTunnel, TArray<FPlaceBox>& Out);

	/** Adds to Out each of City's shops' rooms within Reach of View, level, with its doors and windows. */
	void AddRooms(const UDreamCityData& City, const FVector& View, double Reach, TArray<FPlaceRoom>& Out);

	/** Keeps the Most nearest of Boxes, the nearest first. */
	void KeepNearest(TArray<FPlaceBox>& Boxes, int32 Most);
	void KeepNearest(TArray<FPlaceRoom>& Rooms, int32 Most);

	/** How a city's lights glow on the night sky, 0 to 1: as dark as it is (0 by day to 1 at night) by how lit its shops,
	 *  windows and street lamps are, each 1 as the city lights them, all of them at most 1. */
	float SkyGlow(float Night, const FDreamCityNightLight& Light);
}
