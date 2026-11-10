// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// An underground street under a street on the ground: a way for people on foot alone, a level below the ground, under the
// street's middle at a depth that roofs it over as a tunnel; and stairs down to it from the sidewalks, each going down along
// the street just behind its street line, open to the sky, then on under the sidewalk and the street to the way below. The
// city draws them as roads of the classes it names, sunken, so its cuttings, tunnels and steps are what they are built as
// (Roads.md, A sunken road's structure).

struct FDreamCityUndergroundSpec
{
	/** How far below the street's middle the way's floor lies, cm: deep enough to be roofed over (Roads.md). */
	double Depth = 700.0;

	/** How far apart the stairs down stand along it, cm, each on the other side from the last. */
	double Entrances = 8000.0;

	/** How far from where the street on the ground leaves the city, or ends, the way stops short, cm. */
	double Inset = 1500.0;

	/** The stretch of the street the way keeps to, from and to how far along it from its first point, cm: all of it unless
	 *  it says. */
	double AlongFrom = 0.0;
	double AlongTo = TNumericLimits<double>::Max();

	/** The street on the ground: how far its street lines are from its middle (half its width and a sidewalk), and how high
	 *  its sidewalks stand over it (FDreamCityStreets::Kerb), cm: a stair starts down from the sidewalk's height. */
	double StreetHalfWidth = 1300.0;
	double Kerb = 0.0;

	/** How wide a stair is, and how far it runs for each centimetre it goes down: two, as steps do. */
	double StairWidth = 300.0;
	double StairRun = 2.0;

	/** Where the city stands: the way and its stairs stay inside it; empty for no limit. */
	TArray<FVector2D> Boundary;

	/** Other streets on the ground, their middles and how far their street lines are from them, cm: no stair comes within
	 *  3 m of one. */
	TArray<TArray<FVector>> Others;
	TArray<double> OtherHalfWidths;
};

/** One line of an underground street: the way, or a stair down to it, its points' heights kept. */
struct FDreamCityUndergroundLine
{
	FString Label;
	TArray<FVector> Points;
	bool bStair = false;
};

namespace DreamCity
{
	/**
	 * The lines of an underground street under Street (its middle, cm, heights kept): the way, Depth under the street's
	 * middle, along the stretch of it inside the boundary less Inset at either end and between AlongFrom and AlongTo; and
	 * every Entrances along it, starting
	 * half that in, a stair, each on the other side from the last, right first as the street runs. A stair starts from a landing level with the
	 * sidewalk, from half a metre behind the street line -- so its end lies by the sidewalk -- back to where it goes down
	 * along the street, its width behind the line, StairRun for each centimetre of the depth; then it turns and runs under
	 * the sidewalk and the street to the way's middle, at the way's depth. One that would leave the boundary or come within 3 m of another street's line is left out. False,
	 * with OutError said, where nothing of the street lies inside the boundary less its insets.
	 */
	DREAMCITYELEMENTS_API bool MakeUnderground(TConstArrayView<FVector> Street, const FDreamCityUndergroundSpec& Spec, TArray<FDreamCityUndergroundLine>& OutLines, FString& OutError);
}
