// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"

struct FDreamCityLayout;
struct FDreamCityRoadClass;

// Street profiles laid along the shaped streets. A profile runs on each road between its junctions, less the crossings
// at its ends, so nothing it places stands in a junction's face or on a crossing. The road is straightened for it -- a
// section with X across the road and Y along its centreline (Grammar.md, Street profiles) -- and what it places is bent
// back on by its distance along the centreline: one U for the whole road, so pieces neither overlap at a bend nor leave
// a gap there, the outside of a bend spreading them and the inside drawing them together. A piece keeps upright and
// turns with the road where its origin stands; it is not itself bent, unless its rule says Fit = Deform: its mesh is
// then bent along the road (FDreamCityGrammarOutput::Deforms), where a bake can.

/** One piece of street a profile dresses: a road's surface between its junctions' crossings, as the layout shaped it. */
struct DREAMCITYELEMENTS_API FDreamCityStreetPiece
{
	/** The sub-edge, by its index in the layout's network. */
	int32 SubEdge = INDEX_NONE;

	/** The centreline from where the piece starts to where it ends, heights as the carriageway lies, and each point's
	 *  distance along it from the first, cm. */
	TArray<FVector> Points;
	TArray<double> Stations;

	/** From the centreline out to the street line on the piece's right, where the section's X starts, cm. */
	double Right = 0;

	/** The piece straightened, as the profile sees it; with the road it is bent onto, for pieces laid with Fit = Deform. */
	FDreamCityRoadSection Section;

	/**
	 * Where something placed in the section stands on the road: its Y is its distance along the centreline, its X across
	 * from the right street line, its Z up. It is turned with the road there and kept upright; past either end the end's
	 * stretch carries on.
	 */
	FTransform Bend(const FTransform& Straight) const;
};

/** One road dressed by its class's profile. */
struct FDreamCityDressedStreet
{
	/** The sub-edge, by its index in the layout's network. */
	int32 SubEdge = INDEX_NONE;

	FName Profile;

	/** What the profile placed, bent onto the road. */
	FDreamCityGrammarOutput Output;
};

namespace DreamCity
{
	/**
	 * The piece of a sub-edge's street a profile dresses: from its start's crossing, or its junction's cut where it has
	 * none, to its end's, from street line to street line. Reversed, it runs from the end node towards the start, and its
	 * right is a driver's left. Its identity is the sub-edge's, its seed H(seed, city seed root, sub-edge). False where
	 * there is none: not a road, no surface, or the junctions and crossings take all of it.
	 */
	DREAMCITYELEMENTS_API bool StreetPiece(const FDreamCityLayout& Layout, int32 SubEdge, const FDreamCityRoadClass& Class, bool bReverse, FDreamCityStreetPiece& OutPiece);

	/** A piece of street dressed by a profile: the profile expanded over the piece's section, everything it placed bent
	 *  onto the road. A pure function of its inputs. */
	DREAMCITYELEMENTS_API FDreamCityGrammarOutput DressStreet(const FDreamCityStreetPiece& Piece, const FDreamCityGrammarIR& Profile, const FDreamCityKit& Kit,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * Every road of the layout whose class names a profile ProfileOf knows, dressed with it and the kit KitOf gives for
	 * its Kit (an empty one where none), the roads in parallel; in the network's order, roads with nothing to dress left
	 * out. ProfileOf answers profiles only.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> DressStreets(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());
}
