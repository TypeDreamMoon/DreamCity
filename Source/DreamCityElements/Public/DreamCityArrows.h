// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLane;
struct FDreamCityLayout;
struct FDreamCitySurfaceMesh;

// The arrows painted on the lanes coming into a junction, saying which ways each lane goes on: straight, left, right or a
// mix, as its movements through the junction do. Painted where a road brings two lanes or more into a junction of three
// roads or more, a little before its stop line, and again further back on a long approach; a road of one lane each way
// has none, as most cities paint them.

/** One arrow on a lane. */
struct DREAMCITYELEMENTS_API FDreamCityTurnArrow
{
	/** The lane, by its index in the traffic's lanes. */
	int32 Lane = INDEX_NONE;

	/** Which ways it points. */
	bool bStraight = false;
	bool bLeft = false;
	bool bRight = false;

	/** Where along the lane its tail is, cm from the lane's start; it is Length long. */
	double Tail = 0.0;

	/** How much of its full width it keeps, so it stays inside a narrow lane. */
	double Squeeze = 1.0;
};

namespace DreamCity::Arrows
{
	/** How long an arrow is, tail to tip; and how far before the stop line its tip is, cm. */
	inline constexpr double Length = 500.0;
	inline constexpr double BeforeStop = 300.0;

	/** On an approach this much longer, a second arrow, its tip this far before the stop line, cm. */
	inline constexpr double SecondAt = 3000.0;

	/**
	 * An arrow's shape in its own frame -- X along the lane from its tail, Y to the lane's right, cm -- as rings that
	 * overlap: a shaft, a head ahead for straight on, and for each turn a bar out of the shaft and a head pointing that way.
	 * Squeeze narrows it across.
	 */
	DREAMCITYELEMENTS_API TArray<TArray<FVector2D>> Glyph(bool bStraight, bool bLeft, bool bRight, double Squeeze = 1.0);

	/** Every arrow on the layout's lanes, lane by lane, nearest the stop line first. */
	DREAMCITYELEMENTS_API TArray<FDreamCityTurnArrow> TurnArrows(const FDreamCityLayout& Layout);

	/** Where a point of an arrow's frame lies on its lane: Along from the lane's start, Across to its right, at the height
	 *  of the lane's middle there. */
	DREAMCITYELEMENTS_API FVector OnLane(const FDreamCityLane& Lane, double Along, double Across);

	/** The same, at the height of its road's carriageway there -- across a road laid on a slope as well as along it -- or of
	 *  the lane's middle where the carriageway has no surface. What is painted on a lane lies on it so. */
	DREAMCITYELEMENTS_API FVector OnCarriageway(const FDreamCityLayout& Layout, const FDreamCityLane& Lane, double Along, double Across);

	/** A stop word's letters: how high they stand -- the font's em -- before they are drawn out along the lane, and how far
	 *  out; how far before the stop line it ends, past the arrows where the lane has them; and how far it keeps inside the
	 *  lane's edges, cm. */
	inline constexpr double WordHeight = 100.0;
	inline constexpr double WordStretch = 2.5;
	inline constexpr double WordBeforeStop = 200.0;
	inline constexpr double WordMargin = 30.0;

	/**
	 * Word painted on each of Lanes before its stop line, as a lane where its road stops before a junction has it: in Font,
	 * read by a driver coming up to it -- its letters' tops away from the driver -- drawn out along the lane WordStretch times,
	 * as wide as the lane less WordMargin either side at most, ending WordBeforeStop before the stop line, or that far before
	 * the arrow furthest back there. A lane with no stop line has none.
	 */
	DREAMCITYELEMENTS_API void AddStopWords(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout, TConstArrayView<int32> Lanes, const FString& Word, const FString& Font);

	/** Where a bus lane's words go: the first this far from the lane's start, past the crossing there, then every
	 *  BusWordSpacing, the last ending this far short of its arrows -- or its stop line, where it has no arrows -- cm. */
	inline constexpr double BusWordFromStart = 1500.0;
	inline constexpr double BusWordSpacing = 6000.0;
	inline constexpr double BusWordBeforeEnd = 1000.0;

	/** Word painted along each bus lane, as AddStopWords paints its word: read by a driver coming up to it, as wide as the lane
	 *  less WordMargin either side at most, as often as the lane has room for between BusWordFromStart and BusWordBeforeEnd. */
	DREAMCITYELEMENTS_API void AddBusWords(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout, const FString& Word, const FString& Font);
}
