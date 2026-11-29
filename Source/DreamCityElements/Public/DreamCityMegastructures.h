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

	/** Whether each street was laid by a fill, not drawn: a stair keeps clear of one only where it runs near the ground, under
	 *  MegastructureLowStair, passing over it higher up -- as a way on foot keeps off a street a fill lays -- and by its own
	 *  half width more. None given: every street drawn. */
	TArray<bool> Laid;
};

/** What a megastructure is made of: its towers' footprints, counter-clockwise, and its stairs, their points' heights kept. */
struct FDreamCityMegastructurePlan
{
	TArray<TArray<FVector2D>> Towers;
	TArray<TArray<FVector>> Stairs;
};

/** A megastructure's stairs as the city lays them, once its streets are laid -- those the .dct draws and those its districts'
 *  fills lay, which a megastructure stands along as often (FDreamCityDefinition::MegastructureStairs): what it is, its streets
 *  left for the layout to give; the class of its stairs, their sidewalk, and the level of their own they stand on. */
struct FDreamCityMegastructureStairs
{
	FString Name;
	FDreamCityMegastructureSpec Spec;
	FName Class;
	double Sidewalk = 0.0;
	int32 Layer = 1;
};

namespace DreamCity
{
	/** How far a stair keeps from the building it climbs beside, and how far past the podium's edge it reaches onto its roof,
	 *  cm. */
	inline constexpr double MegastructureStairGap = 25.0;
	inline constexpr double MegastructureLanding = 200.0;

	/** How high over a street a fill laid a stair passes over it, cm: a road's headroom under a deck (UnderpassHeight). */
	inline constexpr double MegastructureLowStair = 570.0;

	/** The identity of a megastructure's k-th stair, a way drawn of its name, Name/stair/k, as the .dct names a road it draws inline. */
	DREAMCITYELEMENTS_API FGuid MegastructureStairSource(FStringView Name, int32 Index);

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

	/**
	 * The stairs alone, as MakeMegastructure lays them along Spec.Streets. Where it lays none though its stairs are asked for
	 * (StairWidth > 0), OutWhyNone says of each edge long enough to climb beside why it holds none: no street on its outside
	 * near it; the nearest street's line too far off the edge, at too great an angle to it, or its sidewalk too narrow; or each
	 * of its stairs within 3 m of another street's line.
	 */
	DREAMCITYELEMENTS_API void MakeMegastructureStairs(const FDreamCityMegastructureSpec& Spec, TArray<TArray<FVector>>& OutStairs, TArray<FString>* OutWhyNone = nullptr);
}
