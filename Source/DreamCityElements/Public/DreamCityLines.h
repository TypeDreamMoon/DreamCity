// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"
#include "DreamCityTraffic.h"

struct FDreamCityLayout;
struct FDreamCityLineDefinition;
struct FDreamCityNetwork;
struct FDreamCityStreets;
struct FDreamCitySurfaceMesh;

// The bus and tram lines along a city's roads: each stop by the kerb of the road nearest where the .dct puts it, on the side
// its vehicles come by, and the way from each stop to the next along the lanes. Made from the traffic as it lies, after it.

struct FDreamCityLinesResult
{
	TArray<FDreamCityLine> Lines;

	/** DCT5510, DCT5511. */
	TArray<FDreamCityDiagnostic> Diagnostics;
};

namespace DreamCity::Lines
{
	/** A stop drawn on no road is by the kerb lane of a road no further than this from where the .dct puts it, cm. */
	inline constexpr double StopReach = 3000.0;

	/** A vehicle at a stop stands with its front no nearer the start of the lane than this, nor nearer its end -- its stop
	 *  line, where it has one -- than StopBeforeEnd; on a lane too short for both, with its back StopBackClear past the
	 *  lane's start -- StopLength and that from it -- as far as its stop line lets it, and halfway along the lane at least, cm. */
	inline constexpr double StopFromStart = 2500.0;
	inline constexpr double StopBeforeEnd = 2000.0;
	inline constexpr double StopBackClear = 300.0;

	/** How long a stretch of sidewalk a stop takes, behind where a vehicle's front stands there: a bus's length, cm. */
	inline constexpr double StopLength = 1200.0;

	/** A stop whose vehicle's front stands further along its lane than this from where it is drawn -- half its stretch, so that
	 *  its shelter and sign are no longer about where they were put -- is said, DCT5706, with why, cm. */
	inline constexpr double StopMovedSaid = StopLength * 0.5;

	/** The places a stop drawn on no road may stand at: by the lane by the kerb of the roads near where it is drawn, each way,
	 *  the nearest so many; and, of any stop's places, how much further each centimetre its vehicle's front stands from where
	 *  it is drawn counts the round. */
	inline constexpr int32 StopPlaces = 6;
	inline constexpr double OffCost = 3.0;

	/** People wait this far in from the kerb, or halfway across the sidewalk where it is narrower, cm. */
	inline constexpr double WaitIn = 120.0;

	/** A bus moves over to the lane beside its own only on a lane this long, cm; and moving over counts as this much further
	 *  in choosing its way, cm. A tram never moves over. */
	inline constexpr double MoveOverLength = 4000.0;
	inline constexpr double MoveOverCost = 1500.0;

	/** A tram's rails in the road: how far apart their middles are, how wide each one's head, and how far over the carriageway
	 *  it lies, cm. */
	inline constexpr double TramGauge = 143.5;
	inline constexpr double RailHead = 7.0;
	inline constexpr double RailLift = 2.5;

	/** The identity of a line's stop. */
	DREAMCITYELEMENTS_API FDreamCityId StopId(const FDreamCityId& City, FName Line, FName Stop);

	/**
	 * Each line's stops and the way between them. A stop stands by the lane by the kerb -- a bus lane, where its road has one
	 * -- of the road the .dct draws it on, its carriageway or a sidewalk beside a lane of it, by the kerb of the side it is
	 * drawn on wherever a round runs so, else by the other; drawn on no road, of one of the roads near it, within StopReach,
	 * on the ground where one is near: of the nearest StopPlaces of them, each road each way, the one that makes the whole
	 * round shortest, each centimetre its vehicle's front stands from where it is drawn counting OffCost. A vehicle stands
	 * there with its front where the stop is along the lane, held off the lane's ends. The way from each stop to the next is
	 * the shortest along the lanes and through the junctions, a bus moving over from one lane to the one beside it where it
	 * must. A stop near no such lane is said, DCT5510, and left out; a line with no way from one of its stops to the next, or
	 * fewer than two stops, DCT5511, and the line left out; a stop by the other kerb than it is drawn by, its vehicle's front
	 * more than StopMovedSaid along its road from where it is drawn, or drawn on no road and standing beyond its road's
	 * sidewalk, DCT5706, with how far, by which kerb, why and where to draw it -- the road it stands by named afterwards, its
	 * sub-edge the diagnostic's first identity. A pure function of its inputs.
	 */
	DREAMCITYELEMENTS_API FDreamCityLinesResult PlanLines(const FDreamCityTraffic& Traffic, const FDreamCityNetwork& Network, const FDreamCityStreets& Streets,
		TConstArrayView<FDreamCityLineDefinition> Lines, const FDreamCityId& City, bool bKeepRight);

	/**
	 * The rails of the layout's tram lines, into Mesh: along every lane and every movement through a junction a tram line's
	 * way takes, once however many lines take it, a rail TramGauge apart either side of its middle, each a strip RailHead wide
	 * RailLift over the carriageway -- across a road laid on a slope as well as along it (DreamCity::Arrows::OnCarriageway).
	 */
	DREAMCITYELEMENTS_API void AddTramRails(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout);
}
