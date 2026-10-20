// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// A megastructure: one building across several blocks and the streets between them. A .dct's megastructure Name { ... }
// is made of what the city already builds: its podium a landmark arching over the streets under it, which pass through
// it (DreamCity::CutLandmark), and standing under a deck as high as itself, the podium's roof, open to people on foot; its
// towers landmarks standing on that deck; and stairs from the sidewalks along it up onto the deck. So it is entered from
// the streets under it and along it, and from its roof, a floor up.

struct FDreamCityMegastructureSpec
{
	/** Its footprint, counter-clockwise or not, cm. */
	TArray<FVector2D> Footprint;

	/** How high its podium's roof stands over the ground it stands on, which is BaseZ, cm. */
	double BaseZ = 0.0;
	double Podium = 1800.0;

	/** How many towers stand on the podium, how wide each is, drawn between the two, and how far in from the podium's
	 *  edge they keep, cm. */
	int32 Towers = 0;
	double MinSize = 2400.0;
	double MaxSize = 3200.0;
	double Inset = 800.0;

	/** What the towers' places and sizes draw from. */
	uint64 Seed = 0;

	/** The stairs up onto its roof: how wide, 0 for none; how far apart along each street it fronts, and how far each runs
	 *  for each centimetre it climbs, cm. */
	double StairWidth = 0.0;
	double Entrances = 6000.0;
	double StairRun = 2.0;

	/** How high the sidewalks stand over their streets (FDreamCityStreets::Kerb), cm. */
	double Kerb = 0.0;

	/** The streets on the ground: their middles, heights kept, how far their carriageways reach either side of them, and
	 *  their sidewalks' width, cm. */
	TArray<TArray<FVector>> Streets;
	TArray<double> HalfWidths;
	TArray<double> Sidewalks;
};

/** What a megastructure is made of: its towers' footprints, counter-clockwise, and its stairs, their points' heights kept. */
struct FDreamCityMegastructurePlan
{
	TArray<TArray<FVector2D>> Towers;
	TArray<TArray<FVector>> Stairs;
};

namespace DreamCity
{
	/** How far a stair keeps from the building it climbs beside, and how far past the podium's edge it reaches onto its roof,
	 *  cm. */
	inline constexpr double MegastructureStairGap = 25.0;
	inline constexpr double MegastructureLanding = 200.0;

	/**
	 * The towers and stairs of a megastructure. Each tower, in turn, is a square as wide as it draws, turned to the
	 * footprint's longest edge, its middle drawn over the footprint until every corner and the middle of every side lies in
	 * the footprint Inset in from its edge and it keeps half its width from every tower before it -- left out after 200
	 * draws. Along each edge of the footprint that fronts a street -- one running along it on its outside, within 20 degrees,
	 * the edge within 2 m of its street line -- whose sidewalk holds the stair and MegastructureStairGap: every Entrances,
	 * starting half that in, a stair on the sidewalk beside the edge, MegastructureStairGap off it, along it the way the
	 * footprint winds, from the sidewalk up to the podium's roof, StairRun for each centimetre, and on across the edge onto
	 * the roof MegastructureLanding; one that would run off the edge or within 3 m of another street's line is left out.
	 * False, with OutError said, where the footprint has no area.
	 */
	DREAMCITYELEMENTS_API bool MakeMegastructure(const FDreamCityMegastructureSpec& Spec, FDreamCityMegastructurePlan& OutPlan, FString& OutError);
}
