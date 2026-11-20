// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"

struct FDreamCityFillFrame;
struct FDreamCityFillRoad;
struct FDreamCityNetwork;
struct FDreamCityRoad;

// Roads a hand moved, kept in a city's .dct as how they differ from what the city lays (edits { ... }; Docs/Overrides.md,
// Roads moved in the text). The city lays its roads as ever, and each edit is applied where what it moves is made: a road a
// fill laid is taken out as the fill lays it in its block, before its ends are joined, or bent once they are, so every
// block, patch and Infill after it is laid out along the road as bent; a junction is moved once the network is fused,
// before the pipeline runs -- or, one the layout merges from several, once it is merged -- the roads at it following; in the
// first network it is in, and where that is one a later fill's blocks are found in, the roads that moved with it are
// written back as they then run, so that fill lays its roads against them. Edits move
// geometry and never an identity: a road keeps its fill's identity and a junction its own, and the blocks and lots that hang
// off them keep theirs. A road an edit bends, and every road at a junction one moves, is held: the pipeline leaves it as it
// leaves a road drawn by hand.
//
// An edit whose road or junction the city no longer makes follows the one that stands where it stood -- of its fill, within
// FollowNear of where it was and, a road, running within FollowTurn of the way it ran -- and says so (DCT5211); one that
// finds none is said (DCT5210) and kept, to apply again when the city makes its road again. An edit that would make a road
// cross another, leave its block, or run less than a metre between its junctions is not applied, and said (DCT5212).

/** A junction moved by hand: the node the network fused, moved in plan. */
struct FDreamCityJunctionEdit
{
	FDreamCityId Node;

	/** Where the junction stood when the edit was written, cm: an edit whose junction is gone follows one near there. */
	FVector2D Near = FVector2D::ZeroVector;

	/** How far it moved, cm. Where a road drawn by hand runs through it, it slides along that road, as near as that road comes
	 *  to where By puts it. */
	FVector2D By = FVector2D::ZeroVector;

	FDreamCitySourcePosition Position;
};

/** A point a road runs through: Along cm from its first point, as its fill laid it, and Left cm to its left of where it ran
 *  there -- a point of its own moved, where one stands there, else a point added. It moves the road only between the roads it
 *  meets either side of it, which stay where they meet it. */
struct FDreamCityRoadBend
{
	double Along = 0;
	double Left = 0;
};

/** A road a fill laid, bent through points or taken out. */
struct FDreamCityRoadEdit
{
	FDreamCityId Road;

	/** Which fill laid it: 0 a block's own, 1 a patch's of a patchwork, 2 a district's Infill (FDreamCityKeptStreet::Pass). */
	int32 Pass = 0;

	/** Where the road's middle stood when the edit was written, cm, and the way it ran there, radians from X: an edit whose road
	 *  is gone follows a road of its fill that runs so near there. */
	FVector2D Near = FVector2D::ZeroVector;
	double Heading = 0;

	/** In order along the road; none for a road taken out. */
	TArray<FDreamCityRoadBend> Bends;

	/** Taken out: the fill lays the road no more. */
	bool bRemove = false;

	FDreamCitySourcePosition Position;
};

/** A city's road edits: edits { ... } in its .dct. */
struct FDreamCityRoadEdits
{
	/** Each by its own identity, sorted by it: the compile says, and keeps only the first of, two of one identity (DCT5213). */
	TArray<FDreamCityJunctionEdit> Junctions;
	TArray<FDreamCityRoadEdit> Roads;

	/** How near where its road or junction stood one must stand for an edit to follow it, cm, and how nearly a road must run the
	 *  way its road ran, radians (edits { Near = 8m; Turn = 20deg; }). */
	double FollowNear = 800.0;
	double FollowTurn = FMath::DegreesToRadians(20.0);

	bool IsEmpty() const
	{
		return Junctions.IsEmpty() && Roads.IsEmpty();
	}
};

/** What applying a city's road edits to its fills found, pass after pass. */
struct FDreamCityRoadEditsReport
{
	enum class EState : uint8
	{
		/** No road of the edit's yet. */
		Unmet,
		Applied,
		/** Applied to the road that stands where its own stood. */
		Followed,
		/** Its road was found, and the edit would have made it cross a road, leave its block or turn back on itself. */
		Refused,
	};

	/** By the edit's index in FDreamCityRoadEdits::Roads. */
	TArray<EState> Roads;

	TArray<FDreamCityDiagnostic> Diagnostics;
};

namespace DreamCity::RoadEdits
{
	/** A bend no nearer either end of its road than this, cm: an end is a junction's to move. */
	constexpr double LeastFromEnd = 100.0;

	/** A road bent or a junction moved runs at least this far between its junctions, cm. */
	constexpr double LeastRun = 100.0;

	/**
	 * Applies the edits of Pass to the roads a fill laid in Frame's block: each edit to the road of its identity, else -- the
	 * road's middle having stood in this block -- to the road of the fill that runs within FollowNear of where it stood and
	 * within FollowTurn of the way it ran, the nearest, that no edit names (DCT5211). Report keeps, across the passes, which
	 * edits were met.
	 *
	 * TakeOutRoads, before the fill's ends are joined, so the others are joined as if it had not been laid: a road taken out
	 * goes. BendRoads, once they are joined and the roads kept as the fill laid them (FDreamCityKeptStreet), Along measured along
	 * them: a road bent runs through its bends -- each moving it only between the roads of the block it meets either side of
	 * the bend -- and is held (FDreamCityFillRoad::bHeld), unless that would take it out of the block or into a hole of it, make
	 * it cross a road it did not cross or no longer cross one it did, or cross itself: then it is left as laid, and said
	 * (DCT5212).
	 */
	DREAMCITYELEMENTS_API void TakeOutRoads(const FDreamCityRoadEdits& Edits, int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityFillRoad>& Roads,
		FDreamCityRoadEditsReport& Report);
	DREAMCITYELEMENTS_API void BendRoads(const FDreamCityRoadEdits& Edits, int32 Pass, const FDreamCityFillFrame& Frame, TArray<FDreamCityFillRoad>& Roads,
		FDreamCityRoadEditsReport& Report);

	/** Once every pass has been laid: says each road edit that met no road (DCT5210). */
	DREAMCITYELEMENTS_API void SayUnmet(const FDreamCityRoadEdits& Edits, FDreamCityRoadEditsReport& Report);

	/**
	 * Moves the junctions the edits move in the network a layout is laid out from: each node by By, the roads at it following
	 * -- each point of a road between it and its other junction by as much of the move as it lies near it, along the road as
	 * fused -- and the roads a fill laid at it held (FDreamCityParentEdge::bHeld). Where a road drawn by hand runs through it,
	 * the node slides along that road to where it comes nearest the point By puts it at, at least LeastRun short of its other
	 * junctions; where roads drawn by hand meet or end there, it is not moved. A move that would make a road cross another, or
	 * run less than LeastRun between its junctions, is not made, and said (DCT5212). Returns how many junctions moved.
	 *
	 * The layout moves them twice, Done holding across both what it has moved or may not move: once the roads are fused,
	 * before the pipeline runs, the junctions the network holds then; and once its near junctions are merged, the rest --
	 * those it merged among them -- bLast: there an edit whose node the network does not hold follows the node within
	 * FollowNear of where its own stood, the nearest, that a road a fill laid reaches and no edit names (DCT5211), or is said
	 * (DCT5210). Said may be null, to say nothing.
	 */
	DREAMCITYELEMENTS_API int32 MoveJunctions(FDreamCityNetwork& Network, const FDreamCityRoadEdits& Edits, TSet<FDreamCityId>& Done, bool bLast,
		TArray<FDreamCityDiagnostic>* Said);

	/**
	 * In a network fused only to find the blocks a later fill fills: moves the junctions of Edits it holds, as MoveJunctions
	 * does, and writes each road a fill laid that moved with them back into Roads as it now runs, held -- so the fills after lay
	 * their roads against it as moved, and every network after is fused from it -- and takes those edits, and those it may not
	 * move (said in Said, DCT5212), out of Edits: done. An edit whose node the network does not hold yet stays, for a network
	 * fused later, and is not followed. Returns how many junctions moved.
	 */
	DREAMCITYELEMENTS_API int32 MoveJunctionsAndRoads(FDreamCityNetwork& Network, FDreamCityRoadEdits& Edits, TArray<FDreamCityRoad>& Roads, TArray<FDreamCityDiagnostic>& Said);

	/** The points a road runs through, bent through Bends: each a point of its own moved Left to its left where one stands
	 *  within a centimetre of Along, else a point added there. False, with why, for a bend nearer an end than LeastFromEnd or
	 *  past it, or two bends at one place. */
	DREAMCITYELEMENTS_API bool Bend(TConstArrayView<FVector2D> Points, bool bClosed, TConstArrayView<FDreamCityRoadBend> Bends, TArray<FVector2D>& OutPoints, FString& OutWhy);
}
