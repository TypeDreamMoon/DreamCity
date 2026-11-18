// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityStreetProfiles.h"

class FDreamCityFittedGround;
struct FDreamCityDefinition;
struct FDreamCityLayout;
struct FDreamCityLot;

// Ground dressed by a grammar of its own: the city's plazas, squares and parks (City.md, Dressing open ground), and whatever
// else is dressed as a lot of its own that is no building -- a yard. Each is a piece of the city's dressing
// (FDreamCityDressedStreet), gathered with what the street profiles place before the city's dressing is settled and baked.

namespace DreamCity
{
	/**
	 * A piece of ground dressed as a lot of its own: Lot expanded with Grammar and Kit, at its BaseZ. Where it follows the
	 * ground (bFollow), each polygon, point and piece it places stands on the ground where it lies -- OpenGroundHeight in Block
	 * there, against the lot's BaseZ -- a polygon by a point surely inside it, the point of it farthest from its edges seen from
	 * above (its pole, to a centimetre; one with no area seen from above, the mean of its points), and a piece by where its
	 * mesh stands; what it places off Ground -- in none of its rings, or in one of its holes -- is left out, judged at the
	 * same places. Where Options carry the city's fields the lot has them as a building's lot does
	 * (IDreamCityFields::SampleLot), each its grammar reads; else it keeps its own. Its Source is Source, its Lot the lot's
	 * identity, its Profile the grammar's name; the grammar's diagnostics are kept in its Output. A pure function of its
	 * inputs.
	 */
	DREAMCITYELEMENTS_API FDreamCityDressedStreet DressGround(const FDreamCityLayout& Layout, const FDreamCityFittedGround& Fitted, const FDreamCityLot& Lot,
		FDreamCityDressingGround Ground, int32 Block, bool bFollow, EDreamCityDressingSource Source, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * The city's open ground dressed with its grammars (FDreamCityDefinition::PlazaGrammar, ParkGrammar): each plaza and square
	 * with the first, each park -- each terrace of one cut into terraces (DreamCity::Parks) -- with the second, each as a lot of
	 * its own, in no block's lots: what of it lies inside its block's street lines (FDreamCityLayout::BlockLand), never a
	 * sidewalk, a carriageway or a junction, each piece of that a lot, the largest first; its Use Plaza or Park, its edges all
	 * sides, lot.inner 1, its identity H(Lot, "open ground", "plaza" or "park", block, index) -- a terrace's its own -- a piece
	 * after the first H(Lot, that, "piece", k), and its seed H(Seed, identity, city seed). A plaza or a park stands at the open
	 * ground's height at the middle of all of it and follows the ground where the city stands on ground of its own; a terrace
	 * stands level at its height. Plazas, then parks, then terraces; a grammar GrammarOf does not hold, or
	 * that is a profile, dresses nothing. OutCount is how many pieces of open ground there are, dressed or not.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> DressOpenGround(const FDreamCityLayout& Layout, const FDreamCityDefinition& City,
		TFunctionRef<const FDreamCityGrammarIR*(FName Grammar)> GrammarOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions(), int32* OutCount = nullptr);
}
