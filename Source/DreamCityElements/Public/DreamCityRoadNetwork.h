// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityRoadNetwork.generated.h"

class FDreamCityPCGRunner;

/** A whole authored road, before planarization: H(Edge, source). */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityParentEdge
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityId Source;

	/** Index of the road in the input it came from. */
	UPROPERTY()
	int32 Road = INDEX_NONE;

	UPROPERTY()
	EDreamCityRoadKind Kind = EDreamCityRoadKind::Road;

	UPROPERTY()
	FName Class;

	UPROPERTY()
	double Width = 0;

	UPROPERTY()
	double Sidewalk = 0;

	/** Lanes each way and the median its road gives itself; negative takes the class's. */
	UPROPERTY()
	int32 ForwardLanes = -1;

	UPROPERTY()
	int32 BackwardLanes = -1;

	UPROPERTY()
	double Median = -1;

	UPROPERTY()
	int32 Layer = 0;

	UPROPERTY()
	bool bClosed = false;

	/** What the road is called on its name plates; empty for none (FDreamCityRoad::Title). */
	UPROPERTY()
	FString Title;

	/** Title is its street's name, written on once the streets were named (DreamCity::StreetNames::TitleParents), not drawn so:
	 *  naming the streets again names it as if it had none. Only while a city is built; not kept. */
	bool bTitleNamed = false;

	/** It is a roundabout's ring (FDreamCityRoad::bRoundabout). */
	UPROPERTY()
	bool bRoundabout = false;

	/** A road a fill laid that a hand bent, or whose junction a hand moved (DreamCityRoadEdits.h): the pipeline holds it as it
	 *  holds a road drawn by hand -- never leaves it out, nor moves it but where told Hand. */
	UPROPERTY()
	bool bHeld = false;

	/** A small road drawn new by hand that a fill laid (FDreamCityRoad::bDrawnNew): it wins a stretch it shares with a road a
	 *  fill laid, and the pipeline never leaves it out, as a road drawn by hand. */
	UPROPERTY()
	bool bDrawnNew = false;

	/** The authored polyline, heights kept. Positions along a parent edge are given as a parameter: the index
	 *  of the authored segment plus the fraction along it, so 0 is the road's start and the point count less
	 *  one (the segment count, for a closed road) is its end. */
	UPROPERTY()
	TArray<FVector> Points;
};

UENUM()
enum class EDreamCityNodeKind : uint8
{
	/** The start or end of a road that meets nothing there: H(Node, edge, "start" | "end"). A closed road that
	 *  meets nothing at all gets one at its first point. */
	End = 0,

	/** Two parent edges meet: H(Node, smaller, larger, k). */
	Crossing,

	/** Three or more parent edges meet: H(Node, {every parent edge}). */
	Junction,

	/** A road crossing itself: H(Node, edge, edge, k). */
	SelfCrossing,
};

/** One sub-edge leaving a node. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNodeLink
{
	GENERATED_BODY()

	UPROPERTY()
	int32 SubEdge = INDEX_NONE;

	/** The sub-edge starts at this node (its points run away from it); otherwise it ends here. A sub-edge that
	 *  starts and ends at the same node is linked twice, once each way. */
	UPROPERTY()
	bool bLeaves = true;

	/** Direction it leaves the node in, radians counter-clockwise from +X. */
	UPROPERTY()
	double Angle = 0;
};

/** A junction, a crossing, or a road end. Degree-two vertices along one road are geometry, not nodes. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNode
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	EDreamCityNodeKind Kind = EDreamCityNodeKind::End;

	/** World position; Z is the height of the incident road with the smallest identity on the node's own layer. */
	UPROPERTY()
	FVector Position = FVector::ZeroVector;

	/** The layer of the roads that fused here. Where a road of another layer joins the ground, the node is the ground's,
	 *  and that road's sub-edge ends at it. */
	UPROPERTY()
	int32 Layer = 0;

	/** The parent edges that meet here, sorted. */
	UPROPERTY()
	TArray<FDreamCityId> Parents;

	/** Every sub-edge touching the node, counter-clockwise by the direction it leaves in (ties by identity). */
	UPROPERTY()
	TArray<FDreamCityNodeLink> Links;
};

/** A piece of a parent edge between two nodes: H(Edge, parent edge, smaller node, larger node). */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCitySubEdge
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityId Parent;

	/** Index into FDreamCityNetwork::ParentEdges. */
	UPROPERTY()
	int32 ParentIndex = INDEX_NONE;

	/** Indices into FDreamCityNetwork::Nodes. Start is where the points begin. */
	UPROPERTY()
	int32 StartNode = INDEX_NONE;

	UPROPERTY()
	int32 EndNode = INDEX_NONE;

	/** From the start node to the end node, in the parent edge's direction, the nodes included. Heights are
	 *  this road's own, so at a junction of two roads at different heights the ends of their sub-edges keep
	 *  the heights each road has there. */
	UPROPERTY()
	TArray<FVector> Points;

	/** Where the sub-edge starts and ends along its parent edge (see FDreamCityParentEdge::Points). */
	UPROPERTY()
	double StartParam = 0;

	UPROPERTY()
	double EndParam = 0;

	UPROPERTY()
	int32 Layer = 0;

	UPROPERTY()
	FName Class;

	UPROPERTY()
	double Width = 0;

	UPROPERTY()
	double Sidewalk = 0;

	/** Its parent edge's: negative takes the class's. */
	UPROPERTY()
	int32 ForwardLanes = -1;

	UPROPERTY()
	int32 BackwardLanes = -1;

	UPROPERTY()
	double Median = -1;

	/** Its parent edge's: a piece of a roundabout's ring. */
	UPROPERTY()
	bool bRoundabout = false;
};

/** The planarized road network: every array sorted by identity. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityNetwork
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityParentEdge> ParentEdges;

	UPROPERTY()
	TArray<FDreamCityNode> Nodes;

	UPROPERTY()
	TArray<FDreamCitySubEdge> SubEdges;

	int32 FindNode(const FDreamCityId& Id) const;
	int32 FindSubEdge(const FDreamCityId& Id) const;
	int32 FindParentEdge(const FDreamCityId& Id) const;
};

struct DREAMCITYELEMENTS_API FDreamCityNetworkSettings
{
	/** Road ends closer than this fuse, and a road end this close to another road joins it, cm. */
	double FuseTolerance = 50.0;

	/** A road on another level than the ground joins the ground at its end only where it has come down to within this
	 *  of the height of the road it meets there, cm. */
	double JoinHeight = 100.0;

	/** Record readable recipes for the identity sidecar. */
	bool bRecordRecipes = false;
};

/**
 * What fusing each level of a network made -- PCGEx's planar graph of the level's lines -- under the bytes it was made
 * from: the level's lines as they were given to PCGEx, in order, and the tolerance. A network built again with a road
 * moved takes every level the road is not on as it was, to the bit, and fuses only its own again. Nothing is kept under a
 * hash alone. An entry a build since BeginBuild did not use is forgotten by EndBuild -- unless the build fused no level at
 * all, its networks all taken whole.
 */
struct DREAMCITYELEMENTS_API FDreamCityLevelCache
{
	void BeginBuild();
	void EndBuild();

	/** Of the levels the build since BeginBuild fused, how many it took as they were and how many it fused again. */
	int32 LevelsKept = 0;
	int32 LevelsMade = 0;

	int32 Num() const
	{
		return Levels.Num();
	}

	/** What was kept under these bytes, or null; taken, it is the build's. */
	const TArray<uint8>* Find(const TArray<uint8>& Key);
	void Keep(TArray<uint8>&& Key, TArray<uint8>&& Value);

private:
	struct FEntry
	{
		TArray<uint8> Key;
		TArray<uint8> Value;
		uint32 Build = 0;
	};

	/** By a hash of the bytes. */
	TMap<uint64, FEntry> Levels;
	uint32 Build = 0;
};

struct DREAMCITYELEMENTS_API FDreamCityNetworkResult
{
	bool bCompleted = false;
	FDreamCityNetwork Network;
	TArray<FDreamCityDiagnostic> Diagnostics;
	TArray<FDreamCityIdentityRecord> Identities;
};

namespace DreamCity
{
	/** H(Source, guid). */
	DREAMCITYELEMENTS_API FDreamCityId SourceId(const FGuid& Guid);

	/** H(Edge, source): a parent edge. */
	DREAMCITYELEMENTS_API FDreamCityId ParentEdgeId(const FDreamCityId& Source);

	/** Every node's links made again from the sub-edges: counter-clockwise by the direction each sub-edge leaves the
	 *  node in, ties by identity. For code that rewrites a network's sub-edges. */
	DREAMCITYELEMENTS_API void LinkNodes(FDreamCityNetwork& Network);

	/**
	 * Planarizes the roads, layer by layer, with PCGEx's Path : To Clusters -- roads on different layers never
	 * fuse, cross or form a junction, whether one passes over the other or runs along it -- and reads the result
	 * back as nodes and sub-edges with the identities the stable identity rules define. A road on another layer than
	 * the ground meets the ground only at its ends, and only where one has come down to the height of a ground road
	 * (within FDreamCityNetworkSettings::JoinHeight) and lies on it: there the ground road has a node, on the ground
	 * layer, and the other road's end is that node. Each fused edge's parent edge is found geometrically: the
	 * authored segment both its ends lie on. Where roads overlap, the smaller parent edge takes the shared stretch
	 * and the overlap is reported.
	 *
	 * Runs on the game thread; Runner is created for the call when none is given. Given Levels, a level whose lines are
	 * as they were in a build before is taken from it as PCGEx fused it then, not fused again.
	 */
	DREAMCITYELEMENTS_API FDreamCityNetworkResult BuildRoadNetwork(TConstArrayView<FDreamCityRoad> Roads, const FDreamCityNetworkSettings& Settings,
		FDreamCityPCGRunner* Runner = nullptr, FDreamCityLevelCache* Levels = nullptr);
}
