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

	/** The tracks a line across the ways crosses -- a blockade's (Navigation.md, Blockades), Width wide through Location, square
	 *  to Across, from MinZ to MaxZ -- ascending. */
	TArray<int32> TracksAcross(const FVector& Location, const FVector& Across, double Width, double MinZ, double MaxZ) const;

	/**
	 * The shortest way, by length, from the start of track From to the end of track To: the tracks taken, From and To
	 * included. Empty when To cannot be reached. The same way every time: of two as short, the one through the smaller track.
	 * Into none Closed sets, where given -- what is closed to traffic (Traffic.md, Roads closed) -- but From itself.
	 */
	TArray<int32> FindRoute(int32 From, int32 To, const TBitArray<>* Closed = nullptr) const;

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

/** One way people walk, from a walk node to another; walked either way, but an escalator, ridden only the way it moves. */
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

	/** An escalator's: how fast it carries people from Start to End, cm/s; negative from End to Start; 0 for a way walked. */
	float Moving = 0;

	/** Whether it may be gone along from Node, one of its ends: either way but an escalator, only from the end it moves from. */
	bool LeavesFrom(const int32 Node) const
	{
		return Moving == 0.0f || (Moving > 0.0f ? Node == Start : Node == End);
	}

	/** Whether people stand on it, carried: an escalator, a lift. */
	bool IsRidden() const
	{
		return Moving != 0.0f || Kind == EDreamCityWalkwayKind::Lift;
	}
};

/** A walk edge shut to people (Crowd.md, Ways shut): none walks onto it, none is routed over it, none comes on it. At, how far
 *  along it from its Start the way is shut -- a blockade's line, which whoever is on it does not pass -- under 0 for all of it. */
struct FDreamCityShutEdge
{
	int32 Edge = INDEX_NONE;
	double At = -1.0;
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

/** A way over a road away from its crossings: the walk edge it is, and the sidewalk edge each of its ends is on -- From at its
 *  Start, To at its End -- and how far along it. */
struct FDreamCityJaywalk
{
	int32 Edge = INDEX_NONE;
	int32 From = INDEX_NONE;
	double FromDistance = 0.0;
	int32 To = INDEX_NONE;
	double ToDistance = 0.0;

	/** How far along a sidewalk edge, one of its two, its end on it is. */
	double DistanceOn(const int32 Sidewalk) const
	{
		return Sidewalk == From ? FromDistance : ToDistance;
	}
};

/** A lot of open public ground people walk across: a park, a plaza, a square -- its outline, counter-clockwise, and how high
 *  its ground is. */
struct FDreamCityOpenLot
{
	TArray<FVector2D> Polygon;
	double Z = 0.0;
};

/**
 * A city's walkways as a graph: the walk nodes, and an edge for each walkway, the edge W being the walkway W; then, after
 * them, the ways across open ground, and the ways over the roads away from their crossings (GetJaywalks). Built once for a
 * baked city and only read after: share it.
 */
class DREAMCITYAGENTS_API FDreamCityWalkGraph
{
public:
	/**
	 * Barriers, where given, are where people do not step past onto a road: a guard rail's middle, say (PointTags::Barrier).
	 * Across each piece of open ground given, a way from each corner of the sidewalks round it -- the walk node nearest a corner
	 * of its outline, within OpenGateReach -- to a walk node of its own in its middle, as far from its edges as it can be: each
	 * an edge of kind Open, walked and found as a walkway is, its middle a node of the graph.
	 */
	explicit FDreamCityWalkGraph(const FDreamCityTraffic& Traffic, TConstArrayView<FVector> Barriers = {}, TConstArrayView<FDreamCityOpenLot> OpenGround = {});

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

	/** The nearest point of a walkway to Point, no further than MaxGap: never in a lift. */
	FDreamCityWalkPoint FindNearest(const FVector& Point, double MaxGap) const;

	/** The edges within Radius of Center on the ground, ascending: no lift's, stepped into only at its door. */
	TArray<int32> EdgesNear(const FVector& Center, double Radius) const;

	/** The shortest way, by length, from one walk node to another: the edges walked, in order. Empty when there is none, or From is To.
	 *  An escalator is ridden only the way it moves, and counts EscalatorCost of its length: up, before the stairs beside it. A
	 *  lift counts as much, and LiftWait more: taken where it saves a long way round, not before the stairs beside it. No edge
	 *  Shut has set is walked, where it is given (IsShut): a way blockaded, a stage kept clear (Crowd.md, Ways shut). */
	TArray<int32> FindRoute(int32 From, int32 To, const TBitArray<>* Shut = nullptr) const;

	/**
	 * The walk edges a line across the ways crosses -- a blockade's (Navigation.md, Blockades), Width wide through Location,
	 * square to Across, from MinZ to MaxZ -- each shut where it first crosses it: the ways over the roads away from their crossings
	 * among them, a lift's never.
	 */
	TArray<FDreamCityShutEdge> EdgesAcross(const FVector& Location, const FVector& Across, double Width, double MinZ, double MaxZ) const;

	/** Whether Shut, where given, has Edge set: an edge past its bits is open. */
	static bool IsShut(const TBitArray<>* Shut, const int32 Edge)
	{
		return Shut && Shut->IsValidIndex(Edge) && (*Shut)[Edge];
	}

	/** What a centimetre of escalator, or of lift, counts for, against one walked, on a way found. */
	static constexpr double EscalatorCost = 0.6;

	/** What waiting for a lift counts for on a way found, cm walked; and how fast it carries people, cm/s. */
	static constexpr double LiftWait = 1500.0;
	static constexpr double LiftSpeed = 150.0;

	/** How far along an edge its nearest point to Point is; and how far that is from Point. */
	double NearestAlong(int32 Edge, const FVector& Point, double* OutGap = nullptr) const;

	/**
	 * The ways over the roads away from their crossings: one every JaywalkSpacing or so along each road with lanes and a sidewalk
	 * either side, from the middle of the one sidewalk straight over to the other's, down off the kerbs and up again, no
	 * nearer either end of them than JaywalkFromEnd, and none within BarrierReach of a barrier. Each is an edge of its own,
	 * Kind Jaywalk, with no walk nodes and no walkway: a way to step onto from the middle of a sidewalk, and off onto the
	 * other, never on any route, nearest nothing.
	 */
	const TArray<FDreamCityJaywalk>& GetJaywalks() const
	{
		return Jaywalks;
	}

	/** The ways over the road from a sidewalk edge, as indices into GetJaywalks, by how far along it they leave it. */
	TConstArrayView<int32> JaywalksFrom(int32 Edge) const;

	/** The way over the road an edge is; null where it is none. */
	const FDreamCityJaywalk* JaywalkOf(int32 Edge) const;

	/** Along a road, between the ways over it, cm; and how far from either end of its sidewalks the first is. */
	static constexpr double JaywalkSpacing = 1000.0;
	static constexpr double JaywalkFromEnd = 1200.0;

	/** How wide a way over the road is, cm. */
	static constexpr double JaywalkWidth = 200.0;

	/** No way over a road passes nearer a barrier than this, cm: a 2 m rail's middle, marked, is no further than a metre from
	 *  wherever along it a way would go through it. */
	static constexpr double BarrierReach = 120.0;

	/** Across open ground: from walk nodes this near a corner of it, cm; as wide as this, cm; its middle at least this far
	 *  from its edges, cm, or none. */
	static constexpr double OpenGateReach = 1000.0;
	static constexpr double OpenWidth = 300.0;
	static constexpr double OpenInset = 200.0;

private:
	/** The ways over the roads away from their crossings, after the walkways. */
	void AddJaywalks(const FDreamCityTraffic& Traffic, TConstArrayView<FVector> Barriers);

	/** The ways across open ground, and their middles, after the walkways: into Lists, the edges at each walk node. */
	void AddOpenGround(TConstArrayView<FDreamCityOpenLot> OpenGround, TArray<TArray<int32>>& Lists);

	TArray<FVector> Nodes;
	TArray<FDreamCityWalkEdge> Edges;

	TArray<FDreamCityJaywalk> Jaywalks;

	/** JaywalksFrom(E) is FromSidewalk[FirstFrom[E] .. FirstFrom[E + 1]), for the walkways' edges. */
	TArray<int32> FromSidewalk;
	TArray<int32> FirstFrom;

	/** EdgesAt(N) is Around[FirstAround[N] .. FirstAround[N + 1]). */
	TArray<int32> Around;
	TArray<int32> FirstAround;

	TArray<int32> Pieces;
	int32 PieceCount = 0;

	/** Whether any edge is ridden: a way found then guesses what is left of it as cheaply as one could be ridden. */
	bool bMoving = false;

	FDreamCityPolylineIndex Index;
};
