// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLayout;

// Walkways over a street's sidewalks: a second street for people on foot a floor up, along both sides of a street drawn on
// the ground, against its street lines; stairs down from them onto the sidewalks, and bridges across the street between
// them. The city draws them as raised ways for people on foot of the classes it names, so their decks, parapets, piers and
// steps are what a raised road's are (Roads.md, A raised road's structure), and the buildings along them are told how high
// they run (lot.walkway).

struct FDreamCityWalkwaySpec
{
	/** How high the walkways' floors stand over the sidewalks, cm. */
	double Height = 600.0;

	/** How far apart the stairs down stand along each side, the two sides' half that apart from each other; and the bridges
	 *  across, 0 for none, cm. */
	double Entrances = 8000.0;
	double Crossings = 12000.0;

	/** How far from where the street on the ground leaves the city, or ends, the walkways stop short, cm. */
	double Inset = 1500.0;

	/** The street on the ground: half its width, its sidewalks' width and how high they stand over it (FDreamCityStreets::Kerb),
	 *  cm. */
	double HalfWidth = 900.0;
	double Sidewalk = 400.0;
	double Kerb = 0.0;

	/** How wide a walkway and a stair are, and how far a stair runs for each centimetre it goes down: two, as steps do. */
	double WalkwayWidth = 250.0;
	double StairWidth = 150.0;
	double StairRun = 2.0;

	/** Where the city stands: the walkways stay inside it; empty for no limit. */
	TArray<FVector2D> Boundary;

	/** Other streets on the ground, their middles and how far their street lines are from them, cm: no stair comes within
	 *  3 m of one. */
	TArray<TArray<FVector>> Others;
	TArray<double> OtherHalfWidths;
};

enum class EDreamCityWalkwayLine : uint8
{
	Walkway,
	Stair,
	Crossing,
};

/** One line of the walkways: a walkway along a side, a stair down from it, or a bridge across; its points' heights kept. */
struct FDreamCityWalkwayLine
{
	FString Label;
	EDreamCityWalkwayLine Kind = EDreamCityWalkwayLine::Walkway;
	TArray<FVector> Points;
};

namespace DreamCity
{
	/** How far a stair keeps from the kerb, cm. */
	inline constexpr double WalkwayStairFromKerb = 25.0;

	/**
	 * The walkways over Street (its middle, cm, heights kept): along each side, against the street line -- their middles half
	 * a walkway in from it -- Height over the sidewalk, along the stretch of the street inside the boundary less Inset at
	 * either end; every Entrances along each, starting half that in on the right and a whole one in on the left, a stair
	 * down from it: a landing across from the walkway's middle to the stair's, by the kerb, along the street the stair's
	 * width, then down along it, StairRun for each centimetre, onto the sidewalk; and every Crossings along the street,
	 * starting half that in, a bridge straight across from one walkway's middle to the other's, moved on past a stair it would
	 * cross -- ways on one level that cross meet as a junction, whatever their heights. A stair that would leave the
	 * boundary or come within 3 m of another street's line is left out. False, with OutError said, where a walkway and a
	 * stair do not fit side by side on the sidewalk, or nothing of the street lies inside the boundary less its insets.
	 */
	DREAMCITYELEMENTS_API bool MakeWalkways(TConstArrayView<FVector> Street, const FDreamCityWalkwaySpec& Spec, TArray<FDreamCityWalkwayLine>& OutLines, FString& OutError);

	/** How far out in front of a lot's front a raised way for people on foot runs along it at most, in plan, cm: across a
	 *  setback and a sidewalk, short of the far side of a street. */
	inline constexpr double WalkwayReach = 1000.0;

	/**
	 * Tells each lot a raised way for people on foot runs along -- out in front of one of the lot's fronts, within
	 * WalkwayReach of its middle, passing in front of it within 20 degrees of its way -- how high the nearest such way in
	 * front of each front runs there over the lot's base (lot.walkway), the highest of its fronts'; leaves the others be.
	 */
	DREAMCITYELEMENTS_API void MarkWalkways(FDreamCityLayout& Layout);
}
