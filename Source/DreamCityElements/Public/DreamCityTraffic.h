// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityTraffic.generated.h"

struct FDreamCityDeck;

struct FDreamCityJunctionControl;
struct FDreamCityNetwork;
struct FDreamCityStreets;

// What moves along the streets is to move on: the lanes of the roads and the movements through their junctions from one lane to
// another, and the walkways people take -- the sidewalks, round the corners and over the crossings. Made from the shaped streets,
// so a lane lies where the markings say it is; baked with the city.

/** Which way a movement turns, as the driver sees it. */
UENUM(BlueprintType)
enum class EDreamCityTurn : uint8
{
	Straight,
	Left,
	Right,

	/** Back the way it came, at a dead end. */
	UTurn,
};

/** One lane of a road, the way traffic runs on it. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLane
{
	GENERATED_BODY()

	/** H(Lane, sub-edge, the way it runs, ordinal). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityId SubEdge;

	/** It runs the way its road is drawn, towards the road's end node. */
	UPROPERTY()
	bool bForward = true;

	/** Counted from the middle of the road outwards (FDreamCityRoadLane::Ordinal). */
	UPROPERTY()
	int32 Ordinal = 0;

	/** cm. */
	UPROPERTY()
	float Width = 0;

	UPROPERTY()
	int32 Layer = 0;

	/** Its middle, the way traffic runs, from the cut of the junction it leaves to the cut of the one it reaches. */
	UPROPERTY()
	TArray<FVector> Points;

	/** How far before its end traffic stops, cm; -1 where it does not. */
	UPROPERTY()
	float StopBack = -1;

	/** The nodes it leaves and reaches: indices into the network's nodes. */
	UPROPERTY()
	int32 FromNode = INDEX_NONE;

	UPROPERTY()
	int32 ToNode = INDEX_NONE;

	/** Where it goes on: Movements[FirstMovement] onwards, NumMovements of them, all at ToNode. */
	UPROPERTY()
	int32 FirstMovement = 0;

	UPROPERTY()
	int32 NumMovements = 0;

	/** The lanes beside it running the same way, on its left and on its right as traffic runs; INDEX_NONE where none. */
	UPROPERTY()
	int32 Left = INDEX_NONE;

	UPROPERTY()
	int32 Right = INDEX_NONE;

	/** It comes into the city across the boundary, or leaves it there. */
	UPROPERTY()
	bool bFromBoundary = false;

	UPROPERTY()
	bool bToBoundary = false;

	/** For buses alone: its road's class keeps the lane by the kerb for them. No other traffic's movement leads onto it. */
	UPROPERTY()
	bool bBus = false;
};

/** A way through a junction, from the end of one lane to the start of another. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityMovement
{
	GENERATED_BODY()

	/** H(Movement, node, the lane it comes from, the lane it goes on to). */
	UPROPERTY()
	FDreamCityId Id;

	/** Index into the network's nodes. */
	UPROPERTY()
	int32 Node = INDEX_NONE;

	/** Indices into the lanes. */
	UPROPERTY()
	int32 From = INDEX_NONE;

	UPROPERTY()
	int32 To = INDEX_NONE;

	UPROPERTY()
	EDreamCityTurn Turn = EDreamCityTurn::Straight;
};

UENUM(BlueprintType)
enum class EDreamCityWalkwayKind : uint8
{
	/** Along one side of a road, between its junctions. */
	Sidewalk,

	/** Round a corner of a junction, from the sidewalk of one road to the next road's, or round the end of a dead end. */
	Corner,

	/** Over a road at a junction, on its crossing. */
	Crossing,

	/** Across a street between two buildings, on the bridge that joins them a floor up or more (DreamCitySkybridges.h). */
	Bridge,

	/** Over a road away from its crossings, from the middle of one of its sidewalks to the other's: never a walkway of the
	 *  traffic's, only the walk graph's (FDreamCityWalkGraph::GetJaywalks), stepped onto from the sidewalk along the way. */
	Jaywalk,

	/** Across open ground -- a park, a plaza, a square -- from a corner of the sidewalks round it to its middle: never a
	 *  walkway of the traffic's, only the walk graph's (FDreamCityWalkGraph). */
	Open,

	/** Up an escalator, a way on foot that moves (FDreamCityWalkway::Moving): ridden one way, standing. */
	Escalator,

	/** In a lift (FDreamCityLift), from the street up or down to a way on foot over or under it: ridden either way, standing. */
	Lift,
};

/** A way people walk, between two walk nodes. Walkways have no direction. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityWalkway
{
	GENERATED_BODY()

	/** H(Lane, sub-edge, "sidewalk", side), H(Lane, node, "corner", the two roads), H(Lane, sub-edge, "crossing", end). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	EDreamCityWalkwayKind Kind = EDreamCityWalkwayKind::Sidewalk;

	/** The road it runs along or crosses; a corner's is its node's first road. */
	UPROPERTY()
	FDreamCityId SubEdge;

	/** Indices into the walk nodes. */
	UPROPERTY()
	int32 Start = INDEX_NONE;

	UPROPERTY()
	int32 End = INDEX_NONE;

	/** cm. */
	UPROPERTY()
	float Width = 0;

	/** From Start to End. */
	UPROPERTY()
	TArray<FVector> Points;

	/** An escalator's: how fast it carries people from Start to End, cm/s, up it; negative where it carries them the other
	 *  way, from End to Start; 0 for a way walked either way. */
	UPROPERTY()
	float Moving = 0;

	/** A crossing over its road away from its junctions: no junction's lights for it, people go over it into a gap in the
	 *  traffic, which stops for them on it. */
	UPROPERTY()
	bool bMidblock = false;
};

/** A lift between the street and a way on foot above it or below it: a shaft on the sidewalk, ridden up and down. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLift
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	/** The middle of its shaft in plan, and how wide the shaft stands, cm. */
	UPROPERTY()
	FVector2D Shaft = FVector2D::ZeroVector;

	UPROPERTY()
	float Size = 0;

	/** The way its doors face, out of the shaft, in plan: the street's and the way's, on the one side. */
	UPROPERTY()
	FVector2D Facing = FVector2D::ZeroVector;

	/** Where it is stepped into from the street, by its door at the sidewalk's height; and from the way it serves, at the
	 *  end of that way. */
	UPROPERTY()
	FVector Street = FVector::ZeroVector;

	UPROPERTY()
	FVector Way = FVector::ZeroVector;

	/** It goes down from the street, its shaft in the ground below a kiosk; else up from it, a tower to the way. */
	UPROPERTY()
	bool bDown = false;
};

/** Where a car may stand parked by a kerb. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityParkingSpot
{
	GENERATED_BODY()

	/** H(Lane, sub-edge, "parking", side, ordinal). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FDreamCityId SubEdge;

	/** Its middle, on the road. */
	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	/** The way a car parked there faces: the way the lanes beside it run. */
	UPROPERTY()
	FVector Direction = FVector::ForwardVector;

	/** cm. */
	UPROPERTY()
	float Length = 0;

	UPROPERTY()
	float Width = 0;
};

/** Where a line's vehicles stop, by the kerb. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLineStop
{
	GENERATED_BODY()

	/** H(Station, city, "stop", line, name). */
	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FName Name;

	/** What the timetables of its line's stops call it: the .dct's title for it, else its name. */
	UPROPERTY()
	FString Title;

	/** The lane by the kerb it is on, and how far along it a vehicle's front stands there, cm. */
	UPROPERTY()
	int32 Lane = INDEX_NONE;

	UPROPERTY()
	float Distance = 0;

	/** Where people wait for it: on the sidewalk, a little in from the kerb beside where a vehicle's doors open; and the way
	 *  the lane runs there. */
	UPROPERTY()
	FVector Waiting = FVector::ZeroVector;

	UPROPERTY()
	FVector Direction = FVector::ForwardVector;

	/** Where the kerb is there, under the sidewalk's edge. */
	UPROPERTY()
	FVector Kerb = FVector::ZeroVector;
};

/** The way a line's vehicles go from one of its stops to the next. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLineLeg
{
	GENERATED_BODY()

	/** The tracks taken, as the lane graph numbers them -- the lane L is L, the movement M the count of lanes and M -- from the
	 *  lane of the one stop to that of the next, both in. A lane beside the one before it is moved over to. */
	UPROPERTY()
	TArray<int32> Tracks;

	/** How far it is, cm. */
	UPROPERTY()
	float Length = 0;
};

/** A line buses or trams run, from stop to stop and on from the last to the first (DreamCity::Lines::PlanLines). */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityLine
{
	GENERATED_BODY()

	UPROPERTY()
	FName Name;

	/** What its stops and vehicles show; its name where the .dct gives no title. */
	UPROPERTY()
	FString Title;

	UPROPERTY()
	bool bTram = false;

	/** How many vehicles run it. */
	UPROPERTY()
	int32 Vehicles = 0;

	/** How long the box painted on the lane at each of its stops is, back from just ahead of where a vehicle's front stands,
	 *  cm; 0 for none (DreamCity::Hatching::StopBoxes). */
	UPROPERTY()
	float StopBox = 0;

	UPROPERTY()
	TArray<FDreamCityLineStop> Stops;

	/** Legs[S]: from Stops[S] to the next, the last's to the first. */
	UPROPERTY()
	TArray<FDreamCityLineLeg> Legs;
};

/** What moves along a city's streets is to move on. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityTraffic
{
	GENERATED_BODY()

	/** By road, as the network has its sub-edges; each road's backward lanes first, each way from the middle outwards. */
	UPROPERTY()
	TArray<FDreamCityLane> Lanes;

	/** By the lane they leave, as the lanes are. */
	UPROPERTY()
	TArray<FDreamCityMovement> Movements;

	/** Where walkways meet: the end of a sidewalk at a junction's cut. */
	UPROPERTY()
	TArray<FVector> WalkNodes;

	UPROPERTY()
	TArray<FDreamCityWalkway> Walkways;

	/** Where cars may park: by road, as the network has its sub-edges, each road's left side first, from its start. */
	UPROPERTY()
	TArray<FDreamCityParkingSpot> Parking;

	/** The bus and tram lines, as the .dct gives them. */
	UPROPERTY()
	TArray<FDreamCityLine> Lines;

	/** The lane with this identity, or INDEX_NONE. */
	int32 FindLane(const FDreamCityId& Id) const;

	/** The way a movement takes through its junction: from its lane's end to the next lane's start, leaving and joining them
	 *  along their own directions -- a turn on along the one, round the widest arc meeting both and on along the other, so it
	 *  bends no tighter than the junction makes it; anything else a cubic between them. */
	TArray<FVector> PathOf(const FDreamCityMovement& Movement, int32 Points = 9) const;
};

struct FDreamCityTrafficResult
{
	FDreamCityTraffic Traffic;

	/** DCT5501, DCT5502. */
	TArray<FDreamCityDiagnostic> Diagnostics;
};

/** A movement through a junction, as the rule for where traffic lights stand reads it. */
struct FDreamCitySignalMovement
{
	/** The junction it goes through, and the one the lane it comes from leaves: indices into the network's nodes. */
	int32 Node = INDEX_NONE;
	int32 FromNode = INDEX_NONE;

	/** It leaves a freeway's lane or joins one. */
	bool bFreeway = false;

	/** How the road it comes in by is run, and its rank: its class's. */
	EDreamCityControl Control = EDreamCityControl::Auto;
	int32 Rank = 1;

	/** It comes in along a roundabout's ring (FDreamCityRoad::bRoundabout). */
	bool bRing = false;
};

/** How a road comes into a junction no lights run: on its way, giving way, or stopping first and then giving way. */
enum class EDreamCityApproach : uint8
{
	Free,
	Yield,
	Stop,
};

/** How each junction is run (DreamCity::JunctionRules). */
struct FDreamCityJunctionRules
{
	/** The junctions traffic lights stand at, by node, ascending, each with the roads coming into it told apart by the junction
	 *  each comes from, ascending. */
	TMap<int32, TArray<int32>> Signalled;

	/** Every other junction three roads or more come into and no freeway runs through, and every junction of a roundabout's
	 *  ring, by node: how each road comes in, by the junction it comes from. */
	TMap<int32, TMap<int32, EDreamCityApproach>> Approaches;

	/** How a road coming from FromNode comes into Node where no lights stand: Free where nothing says otherwise. */
	EDreamCityApproach ApproachOf(const int32 Node, const int32 FromNode) const
	{
		const TMap<int32, EDreamCityApproach>* Roads = Approaches.Find(Node);
		const EDreamCityApproach* Approach = Roads ? Roads->Find(FromNode) : nullptr;
		return Approach ? *Approach : EDreamCityApproach::Free;
	}
};

/** What a lane's road says of how it is run, for JunctionRules: whether it is a freeway's, how it comes into a junction, and
 *  its rank. */
struct FDreamCityLaneRule
{
	bool bFreeway = false;
	EDreamCityControl Control = EDreamCityControl::Auto;
	int32 Rank = 1;

	/** Its road is a roundabout's ring. */
	bool bRing = false;
};

namespace DreamCity
{
	/**
	 * The lanes, movements and walkways of shaped streets. A lane is where its road's markings put it; at a junction each lane
	 * goes on straight to the lanes facing it, the outermost turning to the kerb's side and the innermost across, and at a dead
	 * end every lane turns back -- a bus lane left out: the lane beside it is the outermost, and turns across it. A bus lane
	 * goes on straight and turns to the kerb's side, onto the bus lane of the road it goes on to or that road's outermost
	 * lane, and turns back at a dead end so. Traffic keeps to the right where bKeepRight. Each deck is walked round inside its edge, and a
	 * way on foot ending on it steps onto that way. A pure function of its inputs.
	 */
	DREAMCITYELEMENTS_API FDreamCityTrafficResult BuildTraffic(const FDreamCityNetwork& Network, const FDreamCityStreets& Streets, bool bKeepRight,
		TConstArrayView<FName> Controlled = TConstArrayView<FName>(), TConstArrayView<FDreamCityDeck> Decks = TConstArrayView<FDreamCityDeck>(),
		TConstArrayView<FDreamCityLift> Lifts = TConstArrayView<FDreamCityLift>());

	/**
	 * The junctions traffic lights stand at, by node, ascending, each with the roads coming into it told apart by the junction
	 * each comes from, ascending: every junction three roads or more come into, but those a freeway runs through -- where a
	 * movement leaves a freeway's lane or joins one, traffic merges and nothing stops it.
	 */
	DREAMCITYELEMENTS_API TMap<int32, TArray<int32>> SignalledJunctions(TConstArrayView<FDreamCitySignalMovement> Movements);

	/** The same for a city's traffic, Controlled saying lane by lane which are a freeway's (none where it is empty). */
	DREAMCITYELEMENTS_API TMap<int32, TArray<int32>> SignalledJunctions(const FDreamCityTraffic& Traffic, TConstArrayView<bool> Controlled);

	/**
	 * How each junction three roads or more come into is run. One a freeway runs through has no lights and no rule: traffic
	 * merges. Of the others, one NodeControls names is run as it says -- Signals by lights, Stop with every road stopping,
	 * Yield with every road giving way, None with every road on its way -- unless Auto; and otherwise as its roads' classes
	 * say: lights where any road says Signals or every road says Auto; else each road comes in as its class says -- Stop,
	 * Yield, or None on its way -- and one that says Auto is on its way where its rank is the highest of the junction's roads,
	 * and gives way where it is not. A junction a roundabout's ring comes into, however few roads come in, has no lights: the
	 * ring is on its way, and every other road gives way -- stopping first where it, or the junction, says Stop.
	 */
	DREAMCITYELEMENTS_API FDreamCityJunctionRules JunctionRules(TConstArrayView<FDreamCitySignalMovement> Movements,
		const TMap<int32, EDreamCityControl>& NodeControls = TMap<int32, EDreamCityControl>());

	/** The same for a city's traffic, Lanes saying lane by lane what its road says (Auto, rank 1, where it is empty). */
	DREAMCITYELEMENTS_API FDreamCityJunctionRules JunctionRules(const FDreamCityTraffic& Traffic, TConstArrayView<FDreamCityLaneRule> Lanes,
		const TMap<int32, EDreamCityControl>& NodeControls = TMap<int32, EDreamCityControl>());

	/** How near At a junction drawn by hand must be, cm. */
	inline constexpr double JunctionReach = 3000.0;

	/**
	 * The junctions the .dct runs as it says, by node: for each, the node of the network nearest At within JunctionReach that
	 * three roads or more on the ground meet at; one with none is said, DCT5503, and left out.
	 */
	DREAMCITYELEMENTS_API TMap<int32, EDreamCityControl> ResolveJunctionControls(const FDreamCityNetwork& Network,
		TConstArrayView<FDreamCityJunctionControl> Controls, TArray<FDreamCityDiagnostic>& OutDiagnostics);
}
