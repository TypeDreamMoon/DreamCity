// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityRoadNetwork.h"

struct FPCGContext;
struct FPCGDataCollection;
class UPCGBasePointData;

// A road network as a PCGEx cluster, and back, so PCGEx's cluster nodes can work on the streets and hand them on.
//
// The cluster's vertices are the network's nodes, in their order, then the bends of each sub-edge, sub-edge by
// sub-edge, each where it is; its edges are the straight pieces of the sub-edges, each from its sub-edge's start
// towards its end, one edge set per connected part as PCGEx makes them. The roads the network was planarized from go
// along as paths, one per parent edge, carrying its authored polyline and whether it is closed the way PCGEx's paths
// do.
//
// A node's fields are attributes on its vertex, a sub-edge's on every one of its pieces, a parent edge's on its
// path's data domain. Identities are int64 attributes holding the identity's bits, zero for none, as on lots
// (DreamCityLotData.h); a node's parent edges are their identities as text. The heights a sub-edge has at its two ends
// are its own, not its nodes', so they go on its pieces too, and so do the places it takes among its nodes' links.
// Every node, sub-edge and parent edge carries its index, so reading back gives the same network, field for field and
// in the same order, whatever order PCG keeps the data in.

namespace DreamCity::NetworkAttributes
{
	// A vertex: a node, or the bend of one sub-edge (no node identity, index -1).
	inline const FName NodeId = TEXT("DC/NodeId");
	inline const FName NodeIndex = TEXT("DC/NodeIndex");
	inline const FName NodeKind = TEXT("DC/NodeKind");
	inline const FName Parents = TEXT("DC/Parents");
	/** Exported vertex position; moving a node also moves each road end by the same amount, keeping its own height. */
	inline const FName OriginalPosition = TEXT("DC/OriginalPosition");

	// An edge: one straight piece of a sub-edge, with its sub-edge's fields.
	inline const FName SubEdgeId = TEXT("DC/SubEdgeId");
	inline const FName SubEdgeIndex = TEXT("DC/SubEdgeIndex");
	inline const FName Piece = TEXT("DC/Piece");
	inline const FName StartNode = TEXT("DC/StartNode");
	inline const FName EndNode = TEXT("DC/EndNode");
	inline const FName StartParam = TEXT("DC/StartParam");
	inline const FName EndParam = TEXT("DC/EndParam");
	inline const FName StartPoint = TEXT("DC/StartPoint");
	inline const FName EndPoint = TEXT("DC/EndPoint");
	inline const FName StartLink = TEXT("DC/StartLink");
	inline const FName EndLink = TEXT("DC/EndLink");
	inline const FName StartAngle = TEXT("DC/StartAngle");
	inline const FName EndAngle = TEXT("DC/EndAngle");

	// A road's path, on its data domain.
	inline const FName SourceId = TEXT("DC/SourceId");
	inline const FName Road = TEXT("DC/Road");
	inline const FName RoadKind = TEXT("DC/RoadKind");
	inline const FName Title = TEXT("DC/Title");

	// On edges and paths both.
	inline const FName ParentEdgeId = TEXT("DC/ParentEdgeId");
	inline const FName ParentIndex = TEXT("DC/ParentIndex");
	inline const FName Class = TEXT("DC/Class");
	inline const FName Width = TEXT("DC/Width");
	inline const FName Sidewalk = TEXT("DC/Sidewalk");

	// A road's own lanes and median, negative for its class's: on edges and paths both.
	inline const FName ForwardLanes = TEXT("DC/ForwardLanes");
	inline const FName BackwardLanes = TEXT("DC/BackwardLanes");
	inline const FName Median = TEXT("DC/Median");

	// A roundabout's ring: on edges and paths both.
	inline const FName Roundabout = TEXT("DC/Roundabout");

	// On vertices, edges and paths.
	inline const FName Layer = TEXT("DC/Layer");

	/** The pin the roads go on; the cluster goes on PCGEx's own, Vtx and Edges. */
	inline const FName RoadsPin = TEXT("Roads");
}

/** A road network in PCG: the cluster and the roads it was planarized from. */
struct DREAMCITYELEMENTS_API FDreamCityNetworkData
{
	/** PCGEx cluster vertices, and the edge sets paired with them, one per connected part. */
	UPCGBasePointData* Vtx = nullptr;
	TArray<UPCGBasePointData*> Edges;

	/** One path per parent edge. */
	TArray<UPCGBasePointData*> Roads;

	/** The value of PCGEx's pair tag, PCGEx/Cluster, on the vertices and their edges. */
	int64 Pair = 0;

	/** Adds everything to a collection: the vertices and edges on PCGEx's pins with the tags that pair them, the
	 *  roads on RoadsPin. */
	void AddTo(FPCGDataCollection& Collection) const;
};

namespace DreamCity
{
	/** The network as a new PCGEx cluster and its roads. Context may be null on the game thread. */
	DREAMCITYELEMENTS_API FDreamCityNetworkData NetworkToCluster(const FDreamCityNetwork& Network, FPCGContext* Context = nullptr);

	/** The network a cluster and its roads hold. False, with the reason, when they hold none: a vertex, an edge or a road
	 *  missing or out of place, a piece of a sub-edge not joined to the next. Attributes a network does not know are
	 *  ignored. */
	DREAMCITYELEMENTS_API bool ClusterToNetwork(const UPCGBasePointData& Vtx, TConstArrayView<const UPCGBasePointData*> Edges, TConstArrayView<const UPCGBasePointData*> Roads,
		FDreamCityNetwork& OutNetwork, FString* OutError = nullptr);

	DREAMCITYELEMENTS_API bool ClusterToNetwork(const FDreamCityNetworkData& Data, FDreamCityNetwork& OutNetwork, FString* OutError = nullptr);
}
