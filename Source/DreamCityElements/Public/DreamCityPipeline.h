// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"

struct FDreamCityNetwork;
struct FDreamCityStreetSettings;
struct FDreamCityStreets;
struct FDreamCitySubEdge;

// The network's pipeline: what a .dct's pipeline { ... } asks of the roads once they are fused and before their
// blocks are found, one operator after another in the order written. Every operator is an aesthetic refinement of the
// roads fills laid. A road drawn by hand -- read from a spline or drawn in the text -- and the city's boundary are never
// removed, moved or reshaped, and a node any of them reaches stays where it is; where an operator could only do its
// work by changing one of them, it says so instead -- unless it is told Hand: then Realign bends a road drawn by hand
// too, and JunctionSpacing and JunctionRoom slide a junction where roads drawn by hand meet along the road that runs
// straight through it, each change said. Nothing drawn by hand is ever removed, and the boundary never moves.
//
// Operators remove sub-edges and move points, and nothing else. A sub-edge that stays keeps its identity, as does every
// node it reaches, wherever they moved to: moved geometry is a value. A removed sub-edge is simply gone, with any node
// left with no road and any parent edge left with no sub-edge. A parent edge keeps the polyline it was laid with, and
// a sub-edge's StartParam and EndParam still say where along that polyline it lies. The same network and pipeline give
// the same result to the bit.

enum class EDreamCityPipelineOp : uint8
{
	/** Fuse's MinAngle: of two roads leaving a node closer together than MinAngle, one a fill laid goes. */
	MinAngle,

	/** Dead ends a fill laid, shorter than MinLength, go; with bRecursive, again until none is left. */
	RemoveLeaves,

	/** Of the roads fills laid, only a minimum spanning tree stays; the classes in Keep are kept whole. */
	Spanning,

	/** A road a fill laid goes when another node lies inside the circle its two ends are a diameter of: the Gabriel
	 *  graph. */
	Thin,

	/** A node where a road runs nearly straight through moves towards the line that would make it straight. */
	Straighten,

	/** Runs of road through nodes where nothing else meets are smoothed, their ends held. */
	Smooth,

	/** Two junctions nearer each other along a road than MinSpacing are parted by leaving out a side street, or by drawing
	 *  in one a fill laid shorter than MinSpacing to a corner of the fill's own. */
	JunctionSpacing,

	/** A road a fill laid that leaves a node less than MinAngle from its neighbour is bent, over its first Reach, to
	 *  leave it at MinAngle: a Y-fork made a junction a junction can be built at. */
	Realign,

	/** A road a fill laid is made to sit well against the roads round it: a road that meets another at less than MinAngle
	 *  is bent to meet it at MinAngle when that takes a turn of MaxTurn at most and it has the room, and left out
	 *  otherwise; a road that runs nearly parallel to a road drawn by hand, nearer than their surfaces and Clearance more,
	 *  is left out; and so is a dead end shorter than MinLength. */
	Conform,

	/** Junctions that need more of the road between them than it has, and may not be merged, are parted by leaving out the
	 *  road a fill laid that asks the most of it. */
	JunctionRoom,
};

struct FDreamCityPipelineStep
{
	EDreamCityPipelineOp Op = EDreamCityPipelineOp::RemoveLeaves;

	/** MinAngle and Realign: the least angle two roads may leave a node at, radians. */
	double MinAngle = 0;

	/** Realign: how much of a road, from the node, is bent, cm; never more than 45% of the road. */
	double Reach = 3000.0;

	/** RemoveLeaves: a dead end at least this long stays, cm; 0 takes every one. Conform: a dead end a fill laid shorter than
	 *  this goes, a stub left past a crossing, cm; 0 leaves them. */
	double MinLength = 0;
	bool bRecursive = false;

	/** Spanning: the classes it keeps whole. */
	TArray<FName> Keep;

	/** Straighten: the most a road may turn at a node and still run straight through it, radians; and how much of the
	 *  way to straight the node is held back, from 0 (all the way) to 1 (not at all). */
	double MaxTurn = FMath::DegreesToRadians(10.0);
	double Damping = 0.5;

	/** Smooth: passes, and how far each point moves towards the middle of its neighbours in a pass, 0 to 1. */
	int32 Iterations = 1;
	double Strength = 0.5;

	/** JunctionSpacing: the least distance between two junctions along a road, cm. */
	double MinSpacing = 0;

	/** Conform: how much more than their two surfaces lies between a road a fill laid and a road drawn by hand it runs nearly
	 *  parallel to, cm; 0 leaves roads running alongside as they are. */
	double Clearance = 800.0;

	/** JunctionRoom: an overlap of junctions smaller than this is left as it is, cm. */
	double Slack = 10.0;

	/** Realign, JunctionSpacing and JunctionRoom: roads drawn by hand are tidied too -- bent off an acute junction, and
	 *  junctions where they meet slid apart along the road through them (DCT5405, DCT5208) -- rather than only said. */
	bool bHand = false;
};

struct FDreamCityPipeline
{
	TArray<FDreamCityPipelineStep> Steps;
};

struct FDreamCityPipelineResult
{
	/** Sub-edges removed. */
	int32 Removed = 0;

	/** Nodes moved, and runs of road reshaped. */
	int32 Moved = 0;

	TArray<FDreamCityDiagnostic> Diagnostics;
};

namespace DreamCity
{
	/**
	 * Runs the pipeline's operators on the network in order; the network stays sorted by identity and its nodes
	 * linked. Road classes rank the roads an operator chooses between: the lower class goes first, and of one rank the
	 * narrower carriageway, then the shorter.
	 */
	DREAMCITYELEMENTS_API FDreamCityPipelineResult RefineNetwork(FDreamCityNetwork& Network, const FDreamCityPipeline& Pipeline, const FDreamCityStreetSettings& Streets);

	/**
	 * The pipeline a city runs: its own steps, with the two that run unless the city names them itself added -- Conform
	 * before the first, JunctionRoom after the last -- so a city that says nothing of them still gets fills that sit well
	 * against its roads. A city that names Conform or JunctionRoom runs it where it stands, with the values it gave.
	 */
	DREAMCITYELEMENTS_API FDreamCityPipeline WithDefaultSteps(const FDreamCityPipeline& Pipeline);

	/** The Conform step a city that names none runs: what `Conform()` says too. */
	DREAMCITYELEMENTS_API FDreamCityPipelineStep DefaultConform();

	/**
	 * Leaves out the sub-edges named, indices into the network's, and every dead end a fill laid that leaves; the nodes and
	 * parent edges left with no sub-edge go with them, and every node keeps the identity it had. Returns how many sub-edges
	 * went.
	 */
	DREAMCITYELEMENTS_API int32 RemoveSubEdges(FDreamCityNetwork& Network, const TArray<int32>& SubEdges);

	/**
	 * Whether two sub-edges cross anywhere but at a node both end at, a polyline's bends and either one's other ends
	 * included. A meeting within a hundredth of a centimetre of both sub-edges' ends at their shared node is that node.
	 */
	DREAMCITYELEMENTS_API bool SubEdgesCross(const FDreamCitySubEdge& A, const FDreamCitySubEdge& B);

	/**
	 * JunctionRoom with Hand, on the overlaps ShapeStreets found (FDreamCityStreets::Overlaps) that leaving out no road a fill
	 * laid clears: for each road whose junctions ask more of it than it has, by more than Slack, one of them -- the lesser,
	 * of the lower classes but the road through it, else the other -- slid along the road that runs straight on through it
	 * from that road, as far as the overlap and Slack, where the road on beyond has the room and no road comes to cross
	 * another; a junction once a round. Each slide is said in OutDiagnostics (DCT5208). Returns how many junctions slid.
	 */
	DREAMCITYELEMENTS_API int32 SlideOverlaps(FDreamCityNetwork& Network, const FDreamCityStreetSettings& Settings, const FDreamCityStreets& Streets, double Slack,
		TArray<FDreamCityDiagnostic>& OutDiagnostics);
}
