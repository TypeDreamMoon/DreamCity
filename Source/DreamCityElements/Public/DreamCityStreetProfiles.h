// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityTraffic.h"

struct FDreamCityLayout;
struct FDreamCityLineDefinition;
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

	/** A piece that narrows -- a gore -- as wide as each point says, and the section as wide as Wide: what it places is laid
	 *  across it in proportion, X from its right side, 0, to its left, Wide, wherever along it, its middle on the
	 *  centreline. Empty for a piece as wide all along, laid from Right. */
	TArray<double> Widths;
	double Wide = 0;

	/** The piece straightened, as the profile sees it; with the road it is bent onto, for pieces laid with Fit = Deform. */
	FDreamCityRoadSection Section;

	/** Where its centreline runs on past either end, if not as its end stretch carries on: Before back from its first point,
	 *  After on from its last, each starting there, heights as the ground lies. A corner's runs on along the kerb of the road
	 *  it meets at that end (FDreamCityCornerPiece), where its kerb's curve has turned from it. Empty, the end stretch. */
	TArray<FVector> Before;
	TArray<FVector> After;

	/**
	 * Where something placed in the section stands on the road: its Y is its distance along the centreline, its X across
	 * from the right street line, its Z up. It is turned with the road there and kept upright; past either end along Before
	 * or After, else the end's stretch carried on.
	 */
	FTransform Bend(const FTransform& Straight) const;
};

/**
 * One corner of a junction as a corner profile dresses it: the sidewalk round it, between two roads that meet there. It runs
 * along the kerb from where the first road's kerb meets the junction to where the last road's does, the junction on its left
 * and the sidewalk on its right -- a street piece whose centreline is the kerb and whose right street line is the corner's,
 * so its section's X runs from the street line, 0, to the kerb, the sidewalk's width, and its Y along the kerb. Before its
 * start it runs back along the first road's kerb, past its end on along the last road's, as far as each road goes: what a
 * profile stands back along a road from the corner -- a direction sign 12 m before the junction -- stands by that road's kerb,
 * not off the end of the corner's curve.
 */
struct DREAMCITYELEMENTS_API FDreamCityCornerPiece
{
	/** The junction, by its index in the network's nodes, and the corner, by its index in the junction's kerbs. */
	int32 Node = INDEX_NONE;
	int32 Corner = INDEX_NONE;

	/** The roads it runs from and to, by their indices in the network's sub-edges; the same road round a dead end. */
	int32 First = INDEX_NONE;
	int32 Last = INDEX_NONE;

	/** The kerb straightened, with the corner's values (DreamCity::CornerValues); its sub-edge the first road's. */
	FDreamCityStreetPiece Piece;
};

/**
 * One gore as a gore profile dresses it (FDreamCityGore): a street piece whose centreline is its middle, from where its sides
 * part out to its nose -- less the parapet across the nose of one on a deck -- and which narrows to nothing at its start: the
 * section as wide as its nose, X from its right side, 0, to its left, as one looks out along it, laid across it in proportion
 * where it is narrower; Y along its middle.
 */
struct DREAMCITYELEMENTS_API FDreamCityGorePiece
{
	/** The gore's node, by its index in the network's nodes; its two roads, by their sub-edges, the one whose class's profile
	 *  dresses it first -- the higher-ranked, of two as high the class whose name sorts first -- where either names one. */
	int32 Node = INDEX_NONE;
	int32 First = INDEX_NONE;
	int32 Last = INDEX_NONE;

	/** Its middle straightened, with the gore's values (DreamCity::GoreValues); its sub-edge First's. */
	FDreamCityStreetPiece Piece;
};

/** An overhead wire hung between two points of a line: where it hangs from and to, and the line it is of. */
struct FDreamCityWire
{
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;

	/** The tags of its points but "wire", joined. */
	FName Line;

	/** How far below the straight line between its ends it hangs at its middle, cm. */
	double Sag = 0.0;

	/** Where it hangs at T of the way along: a parabola through its ends, Sag down at its middle. */
	FVector At(const double T) const
	{
		return FMath::Lerp(From, To, T) - FVector(0.0, 0.0, 4.0 * Sag * T * (1.0 - T));
	}
};

/** What a piece of the city's dressing (FDreamCityDressedStreet) dresses: a road, a junction's corner, a gore, a bridge
 *  between buildings or a stop by its profile; a plaza, a park or a yard by a grammar of its own. What is strewn over any of
 *  them -- litter, a decal -- is the piece's own, told apart by its stage (FDreamCityGrammarSettle::Stage). */
enum class EDreamCityDressingSource : uint8
{
	Street,
	Corner,
	Gore,
	Bridge,
	Stop,
	Plaza,
	Park,
	Yard,
	/** What a rule of play laid along a road: cover (City.md, Rules of play). */
	Rule,
};

/** The ground what a piece of dressing places may stand on, in plan: inside any of Rings and in none of Holes. */
struct DREAMCITYELEMENTS_API FDreamCityDressingGround
{
	/** Rings either way round, taken together. */
	TArray<TArray<FVector2D>> Rings;
	TArray<TArray<FVector2D>> Holes;

	bool IsEmpty() const
	{
		return Rings.IsEmpty();
	}

	/** Whether a point lies on the ground: within a ring, in no hole (even-odd, each ring alone). */
	bool Holds(const FVector2D& Point) const;
};

/**
 * One piece of the city's dressing: a road dressed by its class's profile, a corner of a junction by its corner profile, a
 * gore, a bridge's floor or a stop by theirs; or a piece of ground -- a plaza, a park, a yard -- by a grammar of its own. Every
 * piece of it is gathered in one list before the city's asset is written, the city's dressing settled across all of it
 * (DreamCity::Settle) -- what does not fit left out, what may move moved -- and baked from it.
 */
struct FDreamCityDressedStreet
{
	/** What it dresses. */
	EDreamCityDressingSource Source = EDreamCityDressingSource::Street;

	/** Ground's: the lot it is dressed as, its identity, and the ground what it places may stand on; none for a road's. */
	FDreamCityId Lot;
	FDreamCityDressingGround Ground;

	/** A road's, a corner's, a gore's, a bridge's or a stop's: the piece of street it was laid along straightened, to move
	 *  what it placed along it and bend it on again. Empty for ground's. */
	FDreamCityStreetPiece Piece;

	/** The sub-edge, by its index in the layout's network: the road, or a corner's first road. */
	int32 SubEdge = INDEX_NONE;

	/** A corner's: its junction, by its index in the network's nodes, and the road it ends by; INDEX_NONE for a road. */
	int32 Node = INDEX_NONE;
	int32 LastSubEdge = INDEX_NONE;

	/** A gore's: the node its roads part at, its SubEdge the road whose class's profile dresses it and LastSubEdge the other;
	 *  INDEX_NONE for anything else. */
	int32 GoreNode = INDEX_NONE;

	/** A bridge's between buildings: by its index in the layout's skybridges, its SubEdge none; INDEX_NONE for a road or a
	 *  corner. */
	int32 Bridge = INDEX_NONE;

	FName Profile;

	/** What the profile placed, bent onto the road or round the corner. */
	FDreamCityGrammarOutput Output;

	/** A corner's: for each point it marked, the sub-edge of the road whose end it stands nearer, by the kerb. */
	TArray<int32> PointRoads;

	/** For each point it marked, how far along the piece it stands and how far across, cm: its Y and X in the section,
	 *  before it was bent on. */
	TArray<double> PointAlong;
	TArray<double> PointAcross;

	/** For each piece it placed the same: how far along the piece its origin stands and how far across, cm, before it was
	 *  bent on. Empty for ground's. */
	TArray<double> InstanceAlong;
	TArray<double> InstanceAcross;

	bool IsGround() const
	{
		return Source == EDreamCityDressingSource::Plaza || Source == EDreamCityDressingSource::Park || Source == EDreamCityDressingSource::Yard;
	}

	bool IsCorner() const
	{
		return Node != INDEX_NONE;
	}

	bool IsBridge() const
	{
		return Bridge != INDEX_NONE;
	}

	bool IsGore() const
	{
		return GoreNode != INDEX_NONE;
	}

	/** A bus or tram stop's: its line and the stop, by their indices in the traffic's lines and the line's stops; INDEX_NONE
	 *  for anything else. Its SubEdge is the road it stands by. */
	int32 Line = INDEX_NONE;
	int32 Stop = INDEX_NONE;

	bool IsStop() const
	{
		return Stop != INDEX_NONE;
	}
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

	/**
	 * Every corner of the layout's junctions: the kerb between each two neighbouring roads, at the heights its sidewalk is
	 * drawn at, with what a corner profile reads of it. Its identity is H(Node, junction, "corner", first road, last road), its
	 * seed H(seed, city seed root, identity). Where ramps meet a freeway there are none: the freeway runs on through; nor by a
	 * road with no sidewalk, which leaves the corner none to stand on. Rules are JunctionRules of the layout's traffic. By
	 * junction, then by kerb.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityCornerPiece> CornerPieces(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes,
		const FDreamCityJunctionRules& Rules);

	/** The same where only the lights are known: Signalled is SignalledJunctions of the layout's traffic, every other road on its
	 *  way. */
	DREAMCITYELEMENTS_API TArray<FDreamCityCornerPiece> CornerPieces(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes,
		const TMap<int32, TArray<int32>>& Signalled);

	/** How the layout's junctions are run, as its roads' classes and the junctions it was told of say (DreamCity::JunctionRules). */
	DREAMCITYELEMENTS_API FDreamCityJunctionRules JunctionRulesOf(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes);

	/**
	 * Every corner of the layout's junctions whose roads' classes name a corner profile ProfileOf knows, dressed with it as
	 * DressStreet dresses a road: each corner by the profile of the higher-ranked of its two roads' classes that names one (of
	 * two as high, the class whose name sorts first), the corners in parallel. By junction, then by kerb; corners with nothing
	 * to dress left out.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> DressCorners(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * Every gore of the layout (DreamCity::Gores) as a gore profile dresses it, with what the profile reads of it: its identity
	 * H(Node, node, "gore", first road, last road), its seed H(seed, city seed root, identity). In the order of the gores.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityGorePiece> GorePieces(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes);

	/**
	 * Every gore whose roads' classes name a gore profile ProfileOf knows (FDreamCityRoadClass::Gores), dressed with it as
	 * DressStreet dresses a road: each by the profile of the higher-ranked of its two roads' classes that names one (of two as
	 * high, the class whose name sorts first), the gores in parallel. In the order of the gores; those with nothing to dress
	 * left out.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> DressGores(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityRoadClass> Classes,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * The overhead wires the dressed streets hang: every point a profile tagged "wire" is where a wire hangs, its other tags
	 * the line it is of. Along each piece the points of a line that stand as far across it, to within a metre -- a line on
	 * each sidewalk -- are hung one to the next, in the order they stand along it;
	 * and where two pieces meet at a junction, an end of a line on one is hung to an end of the same line on the other, the
	 * nearest ends first, each end once. No span is longer than MaxSpan, and none passes through what is over the street, or
	 * within CeilingRoom under it (DreamCityCeilings.h), as measured every CeilingStep along it. Each wire sags by Sag of its
	 * span at its middle.
	 */
	/**
	 * Every bridge between buildings that names a profile ProfileOf knows (FDreamCitySkybridge::Profile), its floor dressed with
	 * it as a road is: straightened, X across from its right side -- walking from its first building to its second -- and Y
	 * along it from its first end, the section as wide as its walk inside the glass and as long as the bridge, all of it a
	 * sidewalk with no kerb, road.width its width and road.sidewalk 0; what the profile places laid back onto the floor. Its
	 * identity is the bridge's, its seed H(seed, city seed root, bridge). In the order of the bridges.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> DressSkybridges(const FDreamCityLayout& Layout, TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf,
		TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	/**
	 * The stretch of sidewalk a bus or tram stop takes (FDreamCityLineStop): by the kerb beside a vehicle standing there, from
	 * DreamCity::Lines::StopLength behind its front to abreast of it. Like a corner's, a street piece whose centreline is the
	 * kerb and whose right street line is the sidewalk's: the road on its left, its section's X from the street line, 0, to
	 * the kerb, the sidewalk's width, and its Y along the kerb -- the way traffic runs where it keeps right, against it where
	 * it keeps left, so road.forward is 1 where its vehicles' fronts stand at its end and 0 where they stand at its start,
	 * and road.backward the other way. road.width and road.sidewalk are the sidewalk's width, road.lanes 1, road.median 0,
	 * road.titled 1; its kerb the road's. Its identity is the stop's, its seed H(seed, city seed root, stop). False where the
	 * road has no sidewalk on the stop's side.
	 */
	DREAMCITYELEMENTS_API bool StopPiece(const FDreamCityLayout& Layout, int32 Line, int32 Stop, bool bKeepRight, FDreamCityStreetPiece& OutPiece);

	/** The ground a stop piece takes in plan: from its kerb across to its street line. */
	DREAMCITYELEMENTS_API TArray<FVector2D> StopGround(const FDreamCityStreetPiece& Piece);

	/**
	 * Every stop of the layout's lines whose line names a profile ProfileOf knows (FDreamCityLineDefinition::Stop) -- a street
	 * profile, not a corner's -- dressed with it as a road is, on its stop piece. Line by line, stop by stop; stops with
	 * nothing to dress left out.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityDressedStreet> DressStops(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityLineDefinition> Routes, bool bKeepRight,
		TFunctionRef<const FDreamCityGrammarIR*(FName Profile)> ProfileOf, TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf,
		const FDreamCityExpandOptions& Options = FDreamCityExpandOptions());

	DREAMCITYELEMENTS_API TArray<FDreamCityWire> HangWires(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityDressedStreet> Streets);

	namespace Wires
	{
		/** The longest span a wire is hung across, cm; how much it sags at its middle, as a share of its span. */
		inline constexpr double MaxSpan = 4000.0;
		inline constexpr double Sag = 0.025;

		/** How far apart along a wire it is measured against what is over the street, cm. */
		inline constexpr double CeilingStep = 100.0;
	}
}
