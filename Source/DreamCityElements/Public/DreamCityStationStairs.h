// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDecks.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityTraffic.h"

struct FDreamCityRailClass;
struct FDreamCityRoadClass;
struct FDreamCityStation;
struct FDreamCitySurfaceMesh;
struct FDreamCityTransit;

// The stairs of a raised line's stations: from each platform down to the sidewalk of a street that crosses the line near
// it, beside the line in the ground it keeps open, as a way on foot of the class the line's class names; and the platforms
// they reach, walked along as decks are. The city lays them with its roads, so their decks, parapets, piers and steps are a
// raised way on foot's (Roads.md), and its people walk up them to the trains and down from them (Transit.md, Stations).

/** One stair: the station and the side of its line, +1 the right of the line's way, whose platform it comes down from, and
 *  its way, from the platform down onto the sidewalk -- its layer the city's to set. */
struct FDreamCityStationStair
{
	int32 Station = INDEX_NONE;
	int32 Side = 0;
	FDreamCityRoad Road;

	/** It goes down from the street to an underground line's platform: laid below everything else, not above. */
	bool bUnder = false;

	/** An escalator beside a raised station's stair, of the class the line's class names for it: it leaves the platform
	 *  beside the stair's way off it, EscalatorGap behind it, out past the stair's line to its own beside it, outside it,
	 *  EscalatorGap off, level along it to the top of the stair's flight, and goes down beside it onto the same sidewalk. */
	bool bEscalator = false;

	/** The way to a lift beside the stair -- a raised station's bridge out from its platform, level, to the top of the lift's
	 *  shaft; an underground one's passage from the bottom of the shaft to the foot of its entrance -- and the lift. */
	bool bLift = false;
	FDreamCityLift Lift;
};

namespace DreamCity
{
	/** How far out a stair keeps from its platform's edge; how far a level way may run on from a platform's end to the top of
	 *  its stair; and how far beyond a station's platforms a sidewalk to come down to is looked for, cm. */
	inline constexpr double StationStairGap = 30.0;
	inline constexpr double StationStairLevel = 6000.0;
	inline constexpr double StationStairReach = 12000.0;

	/** How far from a station's middle an underground station's entrances are looked for along the streets, cm. */
	inline constexpr double StationEntranceReach = 12000.0;

	/** How far a stair runs for each centimetre it climbs. */
	inline constexpr double StationStairRun = 2.0;

	/** How far apart a station's stair and the escalator beside it are, edge to edge, cm. */
	inline constexpr double EscalatorGap = 30.0;

	/** How wide a lift's shaft stands, and how far its way keeps from the escalator or stair beside it, cm. */
	inline constexpr double LiftSize = 220.0;
	inline constexpr double LiftGap = 30.0;

	/** How high a lift's glass stands over the floor it opens onto at the top, and how thick its roof and its posts, cm. */
	inline constexpr double LiftHeadroom = 300.0;
	inline constexpr double LiftRoof = 30.0;
	inline constexpr double LiftPost = 20.0;

	/** H(Lot, station, "platform", side): a platform walked along as a deck. */
	DREAMCITYELEMENTS_API FDreamCityId PlatformId(const FDreamCityStation& Station, int32 Side);

	/**
	 * For each side of each station whose class names Stairs -- and does not pass through buildings -- a stair. A raised
	 * line's leaves its platform a little way back from the outer edge, crosses out StationStairGap beyond it, and runs along
	 * the line, level as far as it must -- StationStairLevel from the platform's end at most -- then down StationStairRun for
	 * each centimetre onto the middle of a sidewalk: the first, each way along the line, with room behind for the flight, within
	 * StationStairReach of the platforms, or under them beyond a street crossing under them. Out of the ground the line keeps open it passes only over streets, and lower than a
	 * vehicle stands, never over their carriageways; where it has no room beside the platform it is moved out a metre at a
	 * time, ten at most. A line on the ground's runs on from its platform's end, along the platform's middle, to the sidewalk
	 * of the street crossing it there. An underground line's is an entrance: from a landing half a metre behind the street
	 * line of a street within StationEntranceReach of the station, back to its own line its width behind the street line,
	 * down along the street StationStairRun for each centimetre to the platform's level -- open to the sky between walls where
	 * it is shallow, as a sunken way on foot is, and only where no street lies -- then on under the ground, level, through the
	 * hall's wall onto the platform. A side with nowhere to come down to has none. Roads are the city's roads: those on the
	 * ground, of classes not on foot, are the streets. A raised line whose class names an Escalator has one beside each stair
	 * (bEscalator), the two looked for room for as one flight as wide as both and EscalatorGap.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityStationStair> StationStairs(const FDreamCityTransit& Transit, TConstArrayView<FDreamCityRailClass> RailClasses,
		TConstArrayView<FDreamCityRoadClass> Classes, TConstArrayView<FDreamCityRoad> Roads, double Kerb);

	/** The platform each stair comes down from, as a deck walked along its middle: its outline, its top, and a way round it
	 *  half a metre either side of its middle. */
	DREAMCITYELEMENTS_API TArray<FDreamCityDeck> PlatformDecks(const FDreamCityTransit& Transit, TConstArrayView<FDreamCityStationStair> Stairs);

	/** Each station's ways out (FDreamCityStation::Exits), one for each of its stairs, escalators and lifts: where it leaves
	 *  the platform -- a raised or a ground station's way's first point, an underground one's last -- where it lands on the
	 *  street -- its other end, a lift's door at the street -- and the way off it onto the street. */
	DREAMCITYELEMENTS_API void StationExits(FDreamCityTransit& Transit, TConstArrayView<FDreamCityStationStair> Stairs);

	/** Each lift: one going up, a glass tower on the sidewalk from the street to LiftHeadroom over the way it serves, a post at
	 *  each corner and a roof; one going down, a glass kiosk LiftHeadroom high on the sidewalk over its shaft, walled down
	 *  through the ground to the passage under it. */
	DREAMCITYELEMENTS_API void BakeLifts(TConstArrayView<FDreamCityLift> Lifts, FDreamCitySurfaceMesh& Structure, FDreamCitySurfaceMesh& Glazing,
		FDreamCitySurfaceMesh& Shafts);
}
