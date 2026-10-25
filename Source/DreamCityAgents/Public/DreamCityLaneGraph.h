// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityPolylineIndex.h"
#include "DreamCityTraffic.h"

/**
 * A stretch traffic runs along, the way it runs: a lane of a road, from the cut of one junction to the cut of the next, or
 * a movement through a junction, from the end of one lane to the start of the next. A vehicle goes from track to track.
 */
struct DREAMCITYAGENTS_API FDreamCityTrack
{
	/** Index into the traffic's lanes; INDEX_NONE for a movement. */
	int32 Lane = INDEX_NONE;

	/** Index into the traffic's movements; INDEX_NONE for a lane. */
	int32 Movement = INDEX_NONE;

	/** Its middle, the way traffic runs, and how far along it each point is, cm. */
	TArray<FVector> Points;
	TArray<double> Distances;

	/** cm. */
	double Length = 0;
	float Width = 0;
	int32 Layer = 0;

	/** How far along it traffic stops for the junction it reaches; -1 where it does not. */
	double StopAt = -1;

	/** The junction it reaches, a lane, or goes through, a movement: an index into the network's nodes. */
	int32 Node = INDEX_NONE;

	/** The junction a lane leaves: what tells the roads coming into a junction apart. INDEX_NONE for a movement. */
	int32 FromNode = INDEX_NONE;

	/** Which way a movement turns. */
	EDreamCityTurn Turn = EDreamCityTurn::Straight;

	/** The tracks beside a lane going the same way, on its left and right as traffic runs; INDEX_NONE where none. */
	int32 Left = INDEX_NONE;
	int32 Right = INDEX_NONE;

	/** A lane that comes into the city across its boundary; one that leaves it there, and goes on nowhere. */
	bool bEnters = false;
	bool bLeaves = false;

	/** A lane for buses alone (FDreamCityLane::bBus). */
	bool bBus = false;

	bool IsLane() const
	{
		return Lane != INDEX_NONE;
	}
};

/** A point on a track. */
struct FDreamCityTrackPoint
{
	int32 Track = INDEX_NONE;

	/** How far along it, cm. */
	double Distance = 0;

	FVector Location = FVector::ZeroVector;

	/** How far from the point it was found for, cm. */
	double Gap = 0;

	bool IsValid() const
	{
		return Track != INDEX_NONE;
	}
};

/**
 * A city's lanes and the movements through its junctions as one graph of tracks: the lanes first, as the traffic has them,
 * so the lane L is the track L, then the movements. A lane goes on to its movements; a movement to the lane it joins.
 * Built once for a baked city and only read after: share it.
 */
class DREAMCITYAGENTS_API FDreamCityLaneGraph
{
public:
	explicit FDreamCityLaneGraph(const FDreamCityTraffic& Traffic);

	FDreamCityLaneGraph(const FDreamCityLaneGraph&) = delete;
	FDreamCityLaneGraph& operator=(const FDreamCityLaneGraph&) = delete;

	int32 NumLanes() const
	{
		return LaneCount;
	}

	int32 TrackOfMovement(const int32 Movement) const
	{
		return LaneCount + Movement;
	}

	const TArray<FDreamCityTrack>& GetTracks() const
	{
		return Tracks;
	}

	const FDreamCityTrack& GetTrack(const int32 Track) const
	{
		return Tracks[Track];
	}

	/** Where traffic on a track goes on to, ascending. */
	TConstArrayView<int32> NextOf(int32 Track) const;

	/** Where traffic on a track came from, ascending. */
	TConstArrayView<int32> PreviousOf(int32 Track) const;

	/** The point Distance along a track, held to its ends, and the way the track runs there. */
	FVector PointAt(int32 Track, double Distance, FVector* OutDirection = nullptr) const;

	/** The nearest point of a lane to Point, no further than MaxGap; of any track, movements too, when bLanesOnly is false; of
	 *  none for buses alone when bForCars. */
	FDreamCityTrackPoint FindNearest(const FVector& Point, double MaxGap, bool bLanesOnly = true, bool bForCars = false) const;

	/** The tracks within Radius of Center on the ground, ascending. */
	TArray<int32> TracksNear(const FVector& Center, double Radius) const;

	/**
	 * The shortest way, by length, from the start of track From to the end of track To: the tracks taken, From and To
	 * included. Empty when To cannot be reached. The same way every time: of two as short, the one through the smaller track.
	 */
	TArray<int32> FindRoute(int32 From, int32 To) const;

private:
	TArray<FDreamCityTrack> Tracks;
	int32 LaneCount = 0;

	/** NextOf(T) is Next[FirstNext[T] .. FirstNext[T + 1]); likewise for PreviousOf. */
	TArray<int32> Next;
	TArray<int32> FirstNext;
	TArray<int32> Previous;
	TArray<int32> FirstPrevious;

	FDreamCityPolylineIndex Index;
};

/** One way people walk, from a walk node to another; walked either way. */
struct DREAMCITYAGENTS_API FDreamCityWalkEdge
{
	/** Index into the traffic's walkways. */
	int32 Walkway = INDEX_NONE;

	EDreamCityWalkwayKind Kind = EDreamCityWalkwayKind::Sidewalk;

	/** The walk nodes it joins, its points running from Start to End, and how far along each is, cm. */
	int32 Start = INDEX_NONE;
	int32 End = INDEX_NONE;
	TArray<FVector> Points;
	TArray<double> Distances;

	double Length = 0;
	float Width = 0;
};

/** A point on a walk edge. */
struct FDreamCityWalkPoint
{
	int32 Edge = INDEX_NONE;

	/** How far along it from its Start, cm. */
	double Distance = 0;

	FVector Location = FVector::ZeroVector;
	double Gap = 0;

	bool IsValid() const
	{
		return Edge != INDEX_NONE;
	}
};

/**
 * A city's walkways as a graph: the walk nodes, and an edge for each walkway, the edge W being the walkway W. Built once
 * for a baked city and only read after: share it.
 */
class DREAMCITYAGENTS_API FDreamCityWalkGraph
{
public:
	explicit FDreamCityWalkGraph(const FDreamCityTraffic& Traffic);

	FDreamCityWalkGraph(const FDreamCityWalkGraph&) = delete;
	FDreamCityWalkGraph& operator=(const FDreamCityWalkGraph&) = delete;

	const TArray<FVector>& GetNodes() const
	{
		return Nodes;
	}

	const TArray<FDreamCityWalkEdge>& GetEdges() const
	{
		return Edges;
	}

	/** The edges that meet at a walk node, ascending. */
	TConstArrayView<int32> EdgesAt(int32 Node) const;

	/** The other end of an edge from Node. */
	int32 OtherEnd(int32 Edge, int32 Node) const;

	/** Which piece of the graph a node is in: nodes joined by walkways share one; pieces numbered from 0 by their smallest node. */
	int32 PieceOf(int32 Node) const
	{
		return Pieces[Node];
	}

	int32 NumPieces() const
	{
		return PieceCount;
	}

	/** The point Distance along an edge from its Start, held to its ends, and the way it runs there towards its End. */
	FVector PointAt(int32 Edge, double Distance, FVector* OutDirection = nullptr) const;

	/** The nearest point of a walkway to Point, no further than MaxGap. */
	FDreamCityWalkPoint FindNearest(const FVector& Point, double MaxGap) const;

	/** The edges within Radius of Center on the ground, ascending. */
	TArray<int32> EdgesNear(const FVector& Center, double Radius) const;

	/** The shortest way, by length, from one walk node to another: the edges walked, in order. Empty when there is none, or From is To. */
	TArray<int32> FindRoute(int32 From, int32 To) const;

private:
	TArray<FVector> Nodes;
	TArray<FDreamCityWalkEdge> Edges;

	/** EdgesAt(N) is Around[FirstAround[N] .. FirstAround[N + 1]). */
	TArray<int32> Around;
	TArray<int32> FirstAround;

	TArray<int32> Pieces;
	int32 PieceCount = 0;

	FDreamCityPolylineIndex Index;
};
