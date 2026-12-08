// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentPool.h"
#include "DreamCityAgents.h"
#include "DreamCityPlaces.h"
#include "DreamCityRandom.h"
#include "DreamCityTraffic.h"
#include "DreamCityTrafficPolicy.h"

class FDreamCityLaneGraph;
struct FDreamCityTrackSpan;

// The city's traffic as numbers: each vehicle a place on a track and a speed, moved a fixed step at a time. Nothing here
// draws, collides or loads anything, so it runs the same in a test as in a game, the same every time for the same seed and
// the same viewers: what a vehicle is to the player -- drawn far off, an actor near, a body in the physics scene when it is
// hit or driven -- is the traffic component's.

/** What a kind of vehicle is to traffic: its size, and how often it comes among the others. */
struct FDreamCityVehicleKind
{
	/** cm, bumper to bumper and side to side. */
	double Length = 450.0;
	double Width = 180.0;

	double Weight = 1.0;

	/** A bus: it may drive the lanes for buses alone. The traffic makes none of its own: they are added, and run lines. */
	bool bBus = false;
};

/** How traffic drives, how its junctions are run and how many vehicles there are, round which viewers. */
struct FDreamCityTrafficSettings
{
	// Car following: the intelligent driver model, its parameters in cm and seconds.

	/** How fast a vehicle speeds up when nothing is in its way, cm/s². */
	double Acceleration = 200.0;

	/** How hard it brakes when it means to, cm/s²; and how hard it may brake at most, when it must. */
	double ComfortableBraking = 300.0;
	double MaxBraking = 900.0;

	/** The gap it keeps standing behind the vehicle ahead, cm; and the time it keeps behind it moving, s. */
	double MinGap = 200.0;
	double Headway = 1.4;

	/** How much faster or slower than the limit drivers like to go, as a share of it either way. */
	double SpeedSpread = 0.1;

	/** How fast a vehicle takes a turn through a junction, and turns back at a dead end, cm/s. */
	double TurnSpeed = 700.0;
	double UTurnSpeed = 300.0;

	/** How hard a turn through a junction pushes a vehicle sideways at most, cm/s²: it takes the turn no faster than its
	 *  tightest bend allows, the square root of this and the bend's radius. */
	double TurnLateral = 300.0;

	// Lane changes, as MOBIL has them: a vehicle moves over to a lane beside its own going the same way where it would speed
	// up more there, by ChangeGain, counting at Politeness what it costs the vehicle it pulls in ahead of, which need brake no
	// harder than SafeBraking; leaning by KerbBias to the lane by the kerb. Never within NoChangeBeforeEnd of a lane's end.

	/** Whether vehicles change lanes at all. */
	bool bChangeLanes = true;

	/** How long moving over takes, s; and how long after one it is before the next. */
	double LaneChangeTime = 3.0;
	double ChangeCooldown = 5.0;

	/** How long a vehicle signals before it moves over of its own choosing, s: it moves then only where there is still room,
	 *  and else gives up. Where its way moves over, it signals as soon as the way says and moves as soon as there is room. */
	double SignalLead = 1.0;

	/** cm/s². */
	double ChangeGain = 20.0;
	double Politeness = 0.3;
	double SafeBraking = 400.0;
	double KerbBias = 30.0;

	/** cm. */
	double NoChangeBeforeEnd = 3000.0;

	/** Which side the kerb is on, as traffic runs. */
	bool bKeepRight = true;

	// Junctions where three roads or more come in are run by lights, one road in at a time, each in turn.

	double Green = 15.0;
	double Yellow = 3.0;

	/** Between one road's yellow and the next one's green, every road waits, for the junction to clear. */
	double AllRed = 2.0;

	/** Merging onto a freeway, a vehicle gives way to whoever on it would reach where it joins before it, or within this
	 *  many seconds after; and so where no lights stand, to whoever has the way over it (DreamCity::JunctionRules). */
	double YieldTime = 3.0;

	/** Where no lights stand, one that has waited at its line this long, s, is let go: whoever with the way over it comes and
	 *  can still stop comfortably stops for it, and one with the way standing at its line it waits for no more. A stream of
	 *  traffic so never keeps one turning across it, or one on a side street, waiting for ever. */
	double YieldPatience = 12.0;

	/** At a stop sign, how long a vehicle stands at the line before it goes on when the way is clear, s. */
	double StopTime = 1.0;

	// The vehicles there are: as many as Density asks of the lanes within SpawnRadius of the viewers, MaxVehicles at most.

	/** Vehicles to a kilometre of lane. */
	double Density = 12.0;

	int32 MaxVehicles = 250;

	/** New vehicles come between MinSpawnDistance and SpawnRadius of a viewer, where no viewer sees them, cm. */
	double SpawnRadius = 30000.0;
	double MinSpawnDistance = 6000.0;

	/** Vehicles go beyond DespawnRadius of every viewer, where none sees them, cm. */
	double DespawnRadius = 36000.0;

	/** How far a viewer sees a vehicle, cm. */
	double ViewDistance = 40000.0;

	/** New vehicles a step at most. */
	int32 SpawnsPerStep = 2;

	/** A vehicle stood still this long where no viewer sees it is taken away, s: what is stuck does not stay stuck. */
	double StuckTime = 60.0;
};

/** Where a vehicle is told to pull over and stand (Traffic.md, Pulling over): its front at Distance along Track, Side over
 *  towards the kerb -- as far as its lane has room -- for Dwell seconds, its hazard lights on as it stands with bHazards.
 *  Track INDEX_NONE for none. */
struct FDreamCityPullOver
{
	int32 Track = INDEX_NONE;
	double Distance = 0.0;
	double Side = 1000.0;
	double Dwell = 0.0;
	bool bHazards = false;

	bool operator==(const FDreamCityPullOver& Other) const = default;
};

/** Where a vehicle is in pulling over: driving on, pulling in to its place, standing there, or back into its lane. */
enum class EDreamCityPullStage : uint8
{
	None,
	Pulling,
	Standing,
	Merging,
};

/** How a vehicle makes way for one with the way (Traffic.md, Emergency): none; moving over out of its lane to the one by the
 *  kerb; slower, beside its way; pulled aside in a lane with none to move over to; or that, and stopped, as it comes near. */
enum class EDreamCityYield : uint8
{
	None,
	MoveOver,
	Slow,
	Aside,
	Stop,
};

/** What a vehicle is told of how it drives, over what the traffic's settings say: by its behaviour, say. Telling it again
 *  leaves what the traffic told it itself (FDreamCityTrafficOrders) as it is. */
struct FDreamCityVehicleOrders
{
	/** How fast it likes to go, and the time it keeps behind the vehicle ahead, as shares of what it would. */
	double SpeedFactor = 1.0;
	double HeadwayFactor = 1.0;

	/** How much it counts what moving over costs the vehicle it pulls in ahead of; below 0, as the traffic does. */
	double Politeness = -1.0;

	/** Whether it moves over to other lanes: as the traffic does (0), whether the traffic does or not (1), never (-1). */
	int8 ChangeLanes = 0;

	/** It stops where it is, and stays stopped. */
	bool bHold = false;

	/** It goes the first step no viewer sees it. */
	bool bLeave = false;

	/** How far over towards the kerb it keeps in its lane, cm, as far as the lane has room: a street sweeper, one making way.
	 *  Another passes one so far over that there is room beside it, slowly; else it follows it, or moves over. */
	double Side = 0.0;

	/** Pull over and stand, then back into its lane once there is room behind it: one done is not done again until it is told
	 *  another. */
	FDreamCityPullOver PullOver;

	/** It has the way -- an emergency vehicle with its siren on (Traffic.md, Emergency): the others on its way ahead make way,
	 *  those coming up to a junction it comes to stop for it, and it goes through a red light slowly once nothing is coming. */
	bool bPriority = false;

	/** Its hazard lights on: both turn signals, whatever it signals for (Traffic.md, Duties). */
	bool bHazards = false;

	/** Its extra lamps on -- a light bar, a beacon: the colour its mesh gives them. */
	bool bBeacon = false;

	/** It moves over to the lane by the kerb as soon as there is room, and keeps to it: a street sweeper. */
	bool bKerbLane = false;

	/** How fast it goes at most, cm/s, whatever the road allows; 0 for no more than that. */
	double MaxSpeed = 0.0;

	bool operator==(const FDreamCityVehicleOrders& Other) const = default;
};

/** What the traffic tells a vehicle itself, for what it runs it for -- a line's bus or tram, one done with its trip -- over
 *  its orders: a behaviour telling it how to drive leaves these as they are. */
struct FDreamCityTrafficOrders
{
	/** It stays however far it is from every viewer and however long it stands: a line's bus or tram, whose traffic takes it
	 *  away itself. */
	bool bStay = false;

	/** It stops with its front at its goal, as at a stop line, and stands there once it comes to it: a bus at its stop. */
	bool bStopAtGoal = false;

	/** It stops where it is, and stays stopped, whatever its orders say: a bus while its riders get on and off. */
	bool bHold = false;

	/** It goes the first step no viewer sees it, whatever its orders say. */
	bool bLeave = false;

	/** It never moves over to another lane of its own choosing, whatever its orders say; only where its way does. */
	bool bKeepLane = false;

	bool operator==(const FDreamCityTrafficOrders& Other) const = default;
};

/** Where a vehicle's front is on the tracks: the track, how far along it, and the track it came off, where its back may still be. */
struct FDreamCityVehiclePlace
{
	int32 Track = INDEX_NONE;
	double Distance = 0.0;
	int32 Behind = INDEX_NONE;
};

/** One vehicle of the traffic. */
struct FDreamCityVehicle
{
	int32 Kind = 0;

	/** Where its front is now, and was a step ago, for drawing between the two. */
	FDreamCityVehiclePlace Place;
	FDreamCityVehiclePlace Previous;

	/** cm/s; and how fast it means to go, as a share of the limit. */
	double Speed = 0.0;
	double Keenness = 1.0;

	/** How fast its speed changed over the last step, cm/s², below 0 slowing; of one whose place is told from outside, how
	 *  hard its driver is told to speed up or brake. */
	double Acceleration = 0.0;

	/** The movement it takes at the end of the lane it is on, chosen as it came onto the lane; INDEX_NONE on a movement, or
	 *  on a lane that leaves the city or leads nowhere. */
	int32 NextMovement = INDEX_NONE;

	/** Seconds it has stood still. */
	double Standing = 0.0;

	/** Which vehicle this is, counted from the first the traffic made. */
	uint32 Number = 0;

	/** How many steps it drives once in, where it is (FDreamCityActiveArea): 1 in an active area or with none set. */
	int32 Every = 1;

	/** Its place is told from outside, where its body is in the physics scene: the traffic moves it no further itself, but
	 *  works out the speed it should go, as for any other, and others keep their distance from it. */
	bool bExternal = false;

	/** The speed it should be going a second from now, cm/s: what the driver of its body aims for. */
	double Command = 0.0;

	/** Its place told from outside: how far to the right of its lane's middle its body's middle is, cm, once told (bBodyAcross).
	 *  Never saved: forgotten whenever its place is made the traffic's, or told from outside, anew. */
	double BodyAcross = 0.0;
	bool bBodyAcross = false;

	/** Moving over from another lane: how far to the right of its lane it is drawn, cm, now and a step ago, easing to
	 *  nothing; how far over it started; and seconds left. */
	double Offset = 0.0;
	double PreviousOffset = 0.0;
	double ChangeWidth = 0.0;
	double ChangeLeft = 0.0;

	/** The lane it moved over from, and how far further along that lane it was than along this one, cm; and seconds since. */
	int32 ChangedFrom = INDEX_NONE;
	double ChangeDelta = 0.0;
	double SinceChange = TNumericLimits<double>::Max();

	/** What it is told, over the traffic's settings: by its behaviour, and by the traffic itself. */
	FDreamCityVehicleOrders Orders;
	FDreamCityTrafficOrders TrafficOrders;

	/** Whether it holds where it is, goes the first step no viewer sees it, and moves over to other lanes (as
	 *  FDreamCityVehicleOrders::ChangeLanes), its orders and the traffic's together. */
	bool Holds() const
	{
		return Orders.bHold || TrafficOrders.bHold;
	}
	bool Leaves() const
	{
		return Orders.bLeave || TrafficOrders.bLeave;
	}
	int8 ChangesLanes() const
	{
		return TrafficOrders.bKeepLane ? int8(-1) : Orders.ChangeLanes;
	}

	/** Whether it has the way now: told so (Orders.bPriority), and not standing pulled over, nor waiting to go back into its
	 *  lane -- its siren off there. */
	bool HasWay() const
	{
		return Orders.bPriority && PullStage != EDreamCityPullStage::Standing && PullStage != EDreamCityPullStage::Merging;
	}

	/** Where it is going -- a lane, and how far along it -- and the tracks it goes on by from the one it is on, that one first;
	 *  GoalTrack INDEX_NONE for nowhere in particular. */
	int32 GoalTrack = INDEX_NONE;
	double GoalDistance = 0.0;
	TArray<int32> Route;

	/** It came to its goal: it drives on as it chooses, until told otherwise. */
	bool bArrived = false;

	/** It has stood at the stop line of a road that stops before the junction ahead: it may go on when the way is clear. */
	bool bStoppedAtLine = false;

	/** When it came to wait at the line of a junction no lights run, the sim's time; below 0, it has not. Kept, however it
	 *  creeps on, until it leaves the lane: of those with no more way than each other, whoever came first goes first. */
	double WaitingSince = -1.0;

	/** Which of its lamps the traffic has on, as DreamCity::Traffic::VehicleFlags' bits (DreamCityVehicleLook.h): its brake
	 *  lights, its turn signals. Worked out at the end of every step. */
	uint16 Lamps = 0;

	/** Since when its brake lights have been on, the sim's time. */
	double BrakeSince = 0.0;

	/** The lane change it signals for: over to its left (-1) or its right (1), or none (0); since when, the sim's time; and on
	 *  which track it began to. Kept while it moves over. */
	int8 Signal = 0;
	double SignalSince = 0.0;
	int32 SignalTrack = INDEX_NONE;

	/** How far over towards the kerb it is in its lane, cm, now and a step ago: easing to what it is told (Orders.Side), and
	 *  to the kerb as it pulls over. */
	double Side = 0.0;
	double PreviousSide = 0.0;

	/** Pulling over: where it is at, seconds left standing, whether there is room behind it to go back into its lane, and
	 *  whether the pull over it was told is done. */
	EDreamCityPullStage PullStage = EDreamCityPullStage::None;
	double DwellLeft = 0.0;
	bool bMayMerge = false;
	bool bPullDone = false;

	/** Pulling over, gone into the lane beside to go by what held it up: its way goes back over into the lane it left, once
	 *  nothing stands between it and its place there. Not saved: one loaded goes back over as soon as there is room. */
	bool bPassing = false;

	/** Making way for one with the way, as this step has it: how, and into which lane moving over. And of one with the way,
	 *  whether those ahead of it pulled aside in their lane leave it to go by on the far side. */
	EDreamCityYield Yield = EDreamCityYield::None;
	int32 YieldOnto = INDEX_NONE;
	bool bByCentre = false;

	/** Of one with the way going by on the far side, how much further over the centre than a vehicle's gutter it goes, cm: the
	 *  room a body pulled aside before it cannot take by its kerb (MaxSide). As this step has it. */
	double ByCentreFar = 0.0;
};

namespace DreamCity::Traffic
{
	/** The turn signals a vehicle shows for a turn, as DreamCity::Traffic::VehicleFlags' bits: left or right; turning back,
	 *  the side away from the kerb -- left where traffic keeps right; none going on straight. */
	DREAMCITYTRAFFIC_API uint16 TurnSignalOf(EDreamCityTurn Turn, bool bKeepRight);
}

/** Something in a lane that is no vehicle of the traffic's: a player, a car a player drives or left, one that crashed. Traffic
 *  stops behind it as behind a vehicle. */
struct FDreamCityObstacle
{
	int32 Track = INDEX_NONE;

	/** How far along the track its front is, and how long it is along it, cm. */
	double Distance = 0.0;
	double Length = 0.0;

	/** How fast it goes the way the track runs, cm/s. */
	double Speed = 0.0;
};

/** What a movement's light shows. Movements through a junction with no lights show None and are always open. */
enum class EDreamCitySignal : uint8
{
	None,
	Green,
	Yellow,
	Red,
};

/**
 * A city's traffic, moved a fixed step at a time. Each step: the lights change; every vehicle finds the speed it should
 * take from where everything was at the step's start -- the vehicle ahead, a light it should stop at, a junction whose way
 * out is full -- and moves; vehicles that left the city, went too far from every viewer or stood stuck where none sees them
 * go; and new ones come round the viewers where they are not seen. The same seed and viewers make the same traffic.
 */
class DREAMCITYTRAFFIC_API FDreamCityVehicleSim
{
public:
	/**
	 * Traffic on Graph. SpeedLimits are each track's, cm/s, by track; Kinds the vehicles it makes, by weight; one made at
	 * 4.5 by 1.8 m when there are none. Controlled says, lane by lane, which are a freeway's: no junction one runs through
	 * has lights, and a movement onto one from a lane that is not gives way.
	 */
	FDreamCityVehicleSim(TSharedRef<const FDreamCityLaneGraph> InGraph, TArray<double> InSpeedLimits, TArray<FDreamCityVehicleKind> InKinds,
		const FDreamCityTrafficSettings& InSettings, uint64 Seed, TArray<bool> InControlled = TArray<bool>(),
		TArray<FDreamCityLaneRule> InLaneRules = TArray<FDreamCityLaneRule>(), TMap<int32, EDreamCityControl> InNodeControls = TMap<int32, EDreamCityControl>());

	/** One step of DeltaSeconds, round Viewers. */
	void Step(double DeltaSeconds, TConstArrayView<FDreamCityViewer> Viewers);

	/** Fills the lanes round the viewers at once, out to the spawn radius, seen or not: traffic already there as the city appears. */
	void Populate(TConstArrayView<FDreamCityViewer> Viewers);

	/**
	 * Deals the lanes again, as after a jump of the time: every vehicle no viewer sees taken away -- not one whose place is told
	 * from outside, nor a line's that stays -- and the lanes round the viewers filled again where none sees, many a step until
	 * they are full (IsRedealing). With bEvenSeen every other vehicle too, and the lanes filled again at once, seen or not.
	 */
	void Redeal(TConstArrayView<FDreamCityViewer> Viewers, bool bEvenSeen);

	/** Whether the lanes are still being filled again after Redeal, and for how many steps they have been. */
	bool IsRedealing() const
	{
		return RedealSteps >= 0;
	}

	int32 GetRedealSteps() const
	{
		return RedealSteps;
	}

	/** A vehicle of Kind with its front Distance along Track, at Speed. An invalid handle when the track is not one. */
	FDreamCityAgentHandle Add(int32 Track, double Distance, double Speed, int32 Kind = 0);

	bool Remove(const FDreamCityAgentHandle& Vehicle);

	/** Makes a vehicle's place told from outside, or the traffic's again. */
	bool SetExternal(const FDreamCityAgentHandle& Vehicle, bool bExternal);

	/** Tells a vehicle how to drive, from the next step on, until told again: what its behaviour says. What the traffic told
	 *  it itself (SetTrafficOrders) stays. */
	bool SetOrders(const FDreamCityAgentHandle& Vehicle, const FDreamCityVehicleOrders& Orders);

	/** Tells a vehicle what the traffic runs it for, from the next step on, until told again: its orders stay. */
	bool SetTrafficOrders(const FDreamCityAgentHandle& Vehicle, const FDreamCityTrafficOrders& Orders);

	/** Sends a vehicle Distance along the lane Track by the shortest way, turning at each junction as it goes; it drives on
	 *  as it chooses once it comes there (bArrived). False, and nowhere in particular, where there is no way there. */
	bool SetGoal(const FDreamCityAgentHandle& Vehicle, int32 Track, double Distance);

	/** Sends a vehicle nowhere in particular. */
	bool ClearGoal(const FDreamCityAgentHandle& Vehicle);

	/**
	 * Sends a vehicle along Tracks, the track it is on among them, to Distance along the last, a lane: through the junctions
	 * as they go, and over to the lane beside its own where the next of them is that lane, as soon as there is room -- told
	 * never to move over itself (FDreamCityVehicleOrders::ChangeLanes), or not. Where it does not come onto a track of its way
	 * it is sent there by the shortest way, as SetGoal sends it. False where it is on none of Tracks or the last is no lane.
	 */
	bool SetWay(const FDreamCityAgentHandle& Vehicle, TConstArrayView<int32> Tracks, double Distance);

	/** How many come where, and of what kinds: per lane, a factor of the density and the kinds' weights there
	 *  (FDreamCityPlaces::Density); empty, everywhere as the settings say. Vehicles already about stay. */
	void SetDensity(FDreamCityDensity InDensity);

	/**
	 * How far along a vehicle's way the point of it nearest Location is, from its front's place -- back as far as Back, on as
	 * far as Reach -- and how far off its way Location is, cm. False when the vehicle is gone.
	 */
	bool Measure(const FDreamCityAgentHandle& Vehicle, const FVector& Location, double Back, double Reach, double& OutAlong, double& OutOff) const;

	/** Moves a vehicle Distance on along its way, onto the tracks after it, going at Speed. False when that took it off the end
	 *  of the city: it is gone. */
	bool Advance(const FDreamCityAgentHandle& Vehicle, double Distance, double Speed);

	/** Tells a vehicle whose place is told from outside where its body's middle is: how far across its lane that is, by which
	 *  it stands where it pulls over only once its body is there too (or it has stood a while). False when it is gone. */
	bool TellBody(const FDreamCityAgentHandle& Vehicle, const FVector& BodyMiddle);

	/** How far, and which way, a vehicle is drawn off its lane's middle at its front, as TransformOf draws it: moving over from
	 *  another lane, and over towards the kerb. Zero when it is gone. */
	FVector AcrossAt(const FDreamCityAgentHandle& Vehicle) const;

	/** Points along a vehicle's way from its front, every Spacing cm for Reach cm, over the junction it will cross: what a
	 *  driver steers by. Each lies as far across its lane as the vehicle is drawn now (TransformOf) -- over towards the kerb,
	 *  or moving over from another lane -- so that a body driven along them goes where the traffic has it. */
	void WayAhead(const FDreamCityAgentHandle& Vehicle, double Reach, double Spacing, TArray<FVector>& OutPoints) const;

	/** What is in the lanes besides the traffic's vehicles, until told again; and what of it is on a track, front first. */
	void SetObstacles(TArray<FDreamCityObstacle> InObstacles);
	TConstArrayView<FDreamCityObstacle> GetObstaclesOn(const int32 Track) const
	{
		return ObstaclesOn(Track);
	}

	/**
	 * The places no vehicle stops on, until told again: the crossings' (FDreamCityCrossings::KeepClear), for their people. One
	 * whose way ahead stands too near past such a place for it to get over it waits short of it rather than stand on it; and
	 * goes into a junction only with room for it past the one where its way out begins.
	 */
	void SetKeepClear(TConstArrayView<FDreamCityTrackSpan> Spans);

	/** The stretches of lane nobody stops on besides (Traffic.md, Pulling over): a stop's box, the lines' buses and trams'. */
	void SetNoStopping(TConstArrayView<FDreamCityTrackSpan> Spans);

	/** The stretches of lane by a kerb with an unbroken yellow line along it (FDreamCityBakedRoadClass::NoParking): nobody pulls
	 *  over there, but one that has to stand there (FindStoppingPlace, bWhereItMust) -- sent to it, an ambulance. */
	void SetNoStoppingLines(TConstArrayView<FDreamCityTrackSpan> Spans);

	/** How far over towards its kerb there is room on a lane beside a row of parking, cm from its middle to the row's near edge,
	 *  until told again: one pulling over there keeps clear of the cars parked in the row. */
	void SetKerbRooms(TMap<int32, double> Rooms)
	{
		KerbRooms = MoveTemp(Rooms);
	}

	/**
	 * Where on Track a vehicle Length long may pull over and stand nearest Near, its front's distance along the lane: not in a
	 * junction, not within 3 m of a place kept clear -- a crossing -- nor in the last NoStopBeforeLine of its lane before its
	 * stop line, nor on what SetNoStopping says. bWhereItMust, for one that has to stand there (sent to it): only off the
	 * crossings, short of the stop line and off what SetNoStopping says, without the room the others leave before them, its back
	 * as far clear of them as it may stand short of its place. Told to pull over at one, it stops there by the same distances.
	 * False where there is no such place within Reach of Near.
	 */
	bool FindStoppingPlace(int32 Track, double Near, double Length, double Reach, double& OutDistance, bool bWhereItMust = false) const;

	/** The lane by the kerb beside Track, going its way: Track where it is that lane; INDEX_NONE for a movement. */
	int32 KerbLaneOf(int32 Track) const;

	/** Where vehicles go no faster than Speed, cm/s, until told again -- the lanes about a scare (Life.md, Reactions) -- braking
	 *  for it as they come up to it as they do for a turn; none, none. And whether one is so now. */
	void SetSlowSpans(TConstArrayView<FDreamCityTrackSpan> Spans, double Speed);
	bool IsSlowAt(int32 Track, double Distance) const;

	/**
	 * The tracks a closed blockade crosses (Traffic.md, Where vehicles come): new vehicles come only on the lanes the viewers'
	 * own reach -- the tracks joined to the nearest open to them, none of these between -- and one out of sight on any other is
	 * taken away; those the lanes reach that nothing shut parts from the viewers', as ever. None given, none shut.
	 */
	void SetShut(TBitArray<> InShut);

	/** Whether a vehicle comes on Track, and stays on it where none sees it, as the viewers stood when last gathered. */
	bool MayBeOn(int32 Track) const;

	/**
	 * The tracks closed to traffic (Traffic.md, Roads closed): no vehicle's way goes into one, nor one choosing its own way
	 * turns onto one where it has another; a track whose every way on is closed is closed with them. As they change, each
	 * whose way left goes into one finds another, and one that has none goes nowhere in particular; one on a closed track
	 * already drives off it as ever. None given, none closed.
	 */
	void SetClosed(TBitArray<> InClosed);

	/** Whether Track is closed (SetClosed), as worked out: those given, and those that lead into nothing but them. */
	bool IsClosed(int32 Track) const
	{
		return Closed.IsValidIndex(Track) && Closed[Track];
	}

	/** The tracks closed as worked out (SetClosed); null while none is, for FDreamCityLaneGraph::FindRoute. */
	const TBitArray<>* GetClosed() const
	{
		return Closed.IsEmpty() ? nullptr : &Closed;
	}

	/** Where vehicles drive every step (Agents.md, Active areas): out of all of them, each driving once every OutsideEvery
	 *  steps, by turns by its number, as far as those steps take it and never into what is ahead, changing lanes no more; one
	 *  whose body is told from outside, every step. None, all every step. Not written with the traffic. */
	void SetActiveAreas(TArray<FDreamCityActiveArea> InAreas);

	/** How many steps the traffic has taken. */
	uint32 GetSteps() const
	{
		return Steps;
	}

	/** None spawned whose middle Where says so of -- where a game fades the city from sight (Life.md, Profiles); unset, anywhere. */
	void SetNoneSpawnAt(TFunction<bool(const FVector&)> Where)
	{
		NoneSpawnAt = MoveTemp(Where);
	}

	const TDreamCityAgentPool<FDreamCityVehicle>& GetVehicles() const
	{
		return Vehicles;
	}

	const FDreamCityLaneGraph& GetGraph() const
	{
		return *Graph;
	}

	TConstArrayView<FDreamCityVehicleKind> GetKinds() const
	{
		return Kinds;
	}

	const FDreamCityTrafficSettings& GetSettings() const
	{
		return Settings;
	}

	/** Sets the traffic's time, s: the lights turn by it. For traffic just made, so that it runs on the city's clock. */
	void SetTime(const double InTime)
	{
		Time = InTime;
	}

	/** Who answers for the vehicles where they decide (DreamCityTrafficPolicy.h); none puts back the traffic's own. */
	void SetPolicy(TSharedPtr<IDreamCityTrafficPolicy> InPolicy);

	IDreamCityTrafficPolicy& GetPolicy() const
	{
		return *Policy;
	}

	/** Takes these settings from the next step on: how vehicles drive and change lanes, and how many come and go where. The
	 *  lights' times, the speeds through junctions and the side traffic keeps to stay as the traffic was made with. */
	void SetSettings(const FDreamCityTrafficSettings& InSettings);

	/** Where a vehicle stands Alpha of the way from where it was a step ago to where it is: its middle on the road and the way
	 *  it faces, from its back to its front. */
	FTransform TransformOf(int32 Slot, double Alpha) const;

	/** What the light shows for a movement's track now. */
	EDreamCitySignal SignalOf(int32 MovementTrack) const;

	/**
	 * What the light shows now for the road into junction Node from the junction Road -- the lanes coming in from it -- and
	 * for how many seconds more: on red, until it is green again. False where the junction has no lights, or no road from
	 * Road comes into it.
	 */
	bool LightOf(int32 Node, int32 Road, EDreamCitySignal& OutSignal, double& OutFor) const;

	/** Seconds simulated. */
	double GetTime() const
	{
		return Time;
	}

	/** How many vehicles the lanes round the viewers ask for, as last worked out. */
	int32 GetTarget() const
	{
		return Target;
	}

	/** A digest of every vehicle's state, for telling two runs apart. */
	uint32 Digest() const;

	/**
	 * Writes all the traffic is now to Ar -- every vehicle in its slot, the count it numbers them by, its time, where its stream
	 * is, the lanes it last found round the viewers -- or, loading, takes that back, to go on from there as it would have: the
	 * same steps after as there would have been. Loading takes only what was written for the same lanes and kinds, and none of
	 * it where any is amiss: false, and the traffic as it was. What it is told from outside -- its policy, its obstacles, its
	 * density -- it is told again.
	 */
	bool Serialize(FArchive& Ar);

	/**
	 * Whether a vehicle with the way comes to the span From to To along Track within Within seconds, or is on it: on its way
	 * as the step began, as fast as it goes then, or 3 m/s at least (Traffic.md, Emergency). People keep off a crossing so.
	 */
	bool PriorityComing(int32 Track, double From, double To, double Within) const;

	/** The movements through the same junction whose ways cross Movement's. */
	TConstArrayView<int32> ConflictsOf(const int32 Movement) const
	{
		return Crossings.IsValidIndex(Movement) ? TConstArrayView<int32>(Crossings[Movement]) : TConstArrayView<int32>();
	}

	/** The junctions run by lights and the roads into each, in the order they get green: track lanes' FromNode. */
	const TMap<int32, TArray<int32>>& GetSignalled() const
	{
		return Legs;
	}

private:
	struct FAhead
	{
		/** cm from the vehicle's front to what it must not run into, and how fast that moves, cm/s. */
		double Gap = TNumericLimits<double>::Max();
		double Speed = 0.0;
	};

	/** The light for a movement's track at time At. */
	EDreamCitySignal SignalAt(int32 MovementTrack, double At) const;

	/** The light for the Leg-th road into a junction with lights at time At, and for how long it shows it, s. */
	EDreamCitySignal LegLightAt(int32 Node, int32 Leg, double At, double* OutFor) const;

	/** What a vehicle has ahead of it, from where everything was at the step's start. */
	FAhead Ahead(int32 Slot) const;

	/** How far over towards the kerb a vehicle can be in the lane it is on, cm: as the lane's width and its own leave room -- a
	 *  body short of the lane's edge, a kerb there and not a gutter, whether it pulls in to its place or aside for one with the
	 *  way. */
	double MaxSide(const FDreamCityVehicle& Vehicle) const;

	/** How far over towards the centre a vehicle can be in the lane it is on, cm: as far as towards a gutter, and one with the way
	 *  going by a body pulled aside as far again as the body is kept from its gutter (ByCentreFar). */
	double MaxCentreSide(const FDreamCityVehicle& Vehicle) const;

	/** Whether something comes the other way, beside the centre of the lane the one with the way in Slot is on and ahead of it,
	 *  near enough that going over the centre further than its gutter would bring the two side by side too close. As this step
	 *  has them. */
	bool IsOncomingBeside(int32 Slot) const;

	/** Whether Passing has room to go by Ahead, in the same lane, beside it. Of the two, one whose body has told where it is goes
	 *  by where its body is (SideNow): room enough to begin going by, PassRoom; already beside it, any at all. */
	bool CanPass(const FDreamCityVehicle& Passing, const FDreamCityVehicle& Ahead) const;

	/** How far over towards the kerb a vehicle is now, cm: where its body is, for one whose body has told where it is; else its
	 *  side in the lane. */
	double SideNow(const FDreamCityVehicle& Vehicle) const;

	/** Whether one told to make way has its body over at the side it goes for, within Within, cm, so it may stand: one with no
	 *  body told, or none at all, is over as it is drawn; one whose body stands still, as over as it will go. */
	bool IsBodyAside(int32 Slot, double Within) const;

	/** How far on along its way a vehicle's front is from Distance along Track, cm: false where Track is not on it, near. */
	bool DistanceOnWay(const FDreamCityVehicle& Vehicle, int32 Track, double Distance, double& OutDistance) const;

	/** Whether a vehicle goes over to the side it was told to pull over at: near its place, standing there, or waiting there for
	 *  room to go back. */
	bool IsBoundForItsPlacesSide(const FDreamCityVehicle& Vehicle) const;

	/** The side a vehicle wanting to be at Wanted goes for: the one it is at, where one beside it in its lane or just ahead
	 *  keeps it from going over towards the kerb. */
	double SideHeldBy(int32 Slot, double Wanted) const;

	/** How far to the right of its lane's middle a vehicle is drawn, cm: moving over from another lane and over towards the
	 *  kerb. The one value TransformOf and WayAhead both put it at. */
	double AcrossOf(const FDreamCityVehicle& Vehicle) const;

	/** Whether a vehicle pulling over may stand: its body, where it has one and has told where, as near the side it goes for as
	 *  leaves another room to pass it -- or it has stood still long enough that waiting longer would not bring it nearer. */
	bool StandsWhereTold(int32 Slot) const;

	/** A step on with pulling over, and with its side in the lane: where it is at, and whether there is room to go back. */
	void TendSide(int32 Slot, double DeltaSeconds);

	/** Who makes way, as the step begins, for the vehicles with the way: those on their way ahead of them, as near as YieldReach
	 *  (Traffic.md, Emergency); and the movements they take through a junction they are about to come to. */
	void TendYield();
	TArray<int32> PriorityMovements;

	/** Of each vehicle with the way, the tracks of its way as the step began: how far ahead of its front each starts, cm, and
	 *  how fast it goes, as PriorityComing reads them. */
	struct FPriorityAhead
	{
		double Start = 0.0;
		double Speed = 0.0;
		double Length = 0.0;
	};
	TMap<int32, TArray<FPriorityAhead, TInlineAllocator<1>>> PriorityAheads;

	/** Whether one with the way has to stop for what is in, or about to be in, the junction it comes to. */
	bool PriorityWaits(int32 Slot, double ToLine) const;

	/** Whether Vehicle, without the way, is to take a way through a junction that crosses one a vehicle with the way is about
	 *  to take: stopped short of it for that one, as long as it comes. */
	bool HeldForPriority(const FDreamCityVehicle& Vehicle) const;

	/** Whether Vehicle, braking as it means to from where it is, would come to stand on a place to keep clear on its way -- a
	 *  crossing -- or stands on one now. */
	bool StopsOnKeepClear(const FDreamCityVehicle& Vehicle) const;

	/** Whether the vehicle in Slot, first of its lane and ToLine short of its stop line, waits there where no lights stand: for
	 *  a stop sign, until it has stood at the line; for whoever is on a way through the junction that crosses its own; for
	 *  whoever comes up to such a way with the way over its own, as YieldTime asks -- unless that one stands at its line, and
	 *  this has waited YieldPatience; for one without the way over it that has waited YieldPatience, where it can still stop
	 *  comfortably; and for one with no more way than its own that came to wait first -- an order none can wait round in a
	 *  circle in. Not for one held for a vehicle with the way (HeldForPriority): it goes nowhere till that one has come
	 *  through, which may be waiting behind this. */
	bool WaitsForWay(int32 Slot, double ToLine) const;

	/** What a vehicle would have ahead on Track at Here, other than Skip: whatever is in front on the track, and what is in
	 *  the lane. Where it would move over to. */
	FAhead AheadOn(int32 Track, double Here, int32 Skip) const;

	/** The vehicle on Track whose front is nearest behind Here, other than Skip; INDEX_NONE where none. */
	int32 BehindOn(int32 Track, double Here, int32 Skip) const;

	/** The lane beside its own a vehicle should move over to, and how far along it it would be: INDEX_NONE where it should
	 *  stay. Accelerations are every slot's as it is. */
	int32 ChooseLane(int32 Slot, TConstArrayView<double> Accelerations, double& OutDistance) const;

	/** Signals for the lane change a vehicle chose, Onto (INDEX_NONE: none), and says whether it moves over now: one moving over
	 *  of its own choosing signals SignalLead first and moves then only where it still chooses to, else gives up; one whose way
	 *  moves over signals as soon as its way says and moves at the first room. Its signal stays on while it moves over. */
	bool SignalOver(FDreamCityVehicle& Vehicle, int32 Onto) const;

	/** How far along Track the point of it nearest Point is. */
	double Along(int32 Track, const FVector& Point) const;

	/** Notes when a vehicle came to wait at the line of a junction no lights run; and one that has stood at the stop line of a
	 *  road that stops before the junction ahead long enough to go on. */
	void NoteStop(FDreamCityVehicle& Vehicle) const;

	/** The intelligent driver model's acceleration. */
	double Accelerate(const FDreamCityVehicle& Vehicle, const FAhead& What) const;

	/** Lights a vehicle's lamps for where it is and how it goes, at the end of a step. */
	void LightLamps(FDreamCityVehicle& Vehicle) const;

	/** How free the start of a track is: from its start to the back of the last vehicle on it, or its length. */
	double FreeAtStart(int32 Track) const;

	/** Whether the lane a movement goes out onto has room for one Length long, with its gap, as the vehicles are now. */
	bool HasRoomOut(int32 Movement, double Length) const;

	/** The movement Vehicle takes at the end of Lane, as the policy says: drawn by how traffic tends to go on, by its own. */
	int32 ChooseMovement(int32 Lane, const FDreamCityVehicle& Vehicle);

	/** The movement a vehicle takes at the end of Lane: on its way, where it is going somewhere, else as it chooses. */
	int32 ChooseNext(int32 Lane, FDreamCityVehicle& Vehicle);

	/** Whether a way, past the track it starts on, goes into any track closed (SetClosed). */
	bool GoesIntoClosed(TConstArrayView<int32> Route) const;

	/** Vehicle on its way again as what is closed changed (SetClosed): by another way where its way left goes into what is
	 *  closed, nowhere in particular where none goes there; the way it turns at the junction ahead chosen again where that is
	 *  closed. */
	void FindWayRound(FDreamCityVehicle& Vehicle);

	/** Whether Other is a lane beside the lane Lane, going the same way. */
	bool IsBeside(int32 Lane, int32 Other) const;

	/** Where on the tracks a vehicle's back is, Distance back from its front. */
	FVector PointBehind(const FDreamCityVehiclePlace& Place, double Back, FVector* OutDirection) const;

	/** Moves a vehicle Distance on from its place, onto the tracks after it. False when it ran off the end of the city or of
	 *  what leads anywhere. */
	bool MoveOn(FDreamCityVehicle& Vehicle, double Distance);

	/** Vehicles by track, each track's front first, made afresh at the start of a step. */
	void Sort();

	/** The obstacles on a track, front first. */
	TConstArrayView<FDreamCityObstacle> ObstaclesOn(int32 Track) const;

	/** How far along a track the place to keep clear where it begins reaches, cm: 0 where none begins there. */
	double ClearAtStart(int32 Track) const;

public:
	/** The tracks a vehicle's way goes along from its place: its track, the movement it takes, the lane that joins. */
	void WayOf(const FDreamCityVehicle& Vehicle, TArray<int32, TInlineAllocator<4>>& OutTracks) const;

private:

	/** Takes away what has gone too far or stood stuck unseen, and adds vehicles round the viewers, seen or not. */
	void Despawn(TConstArrayView<FDreamCityViewer> Viewers);
	void Spawn(TConstArrayView<FDreamCityViewer> Viewers, int32 Most, bool bSeenToo);

	/** The lanes round the viewers new vehicles may come onto, and the vehicles they ask for. */
	void Gather(TConstArrayView<FDreamCityViewer> Viewers);

	/** What a save of the traffic was written for: its tracks, how long each, and its kinds. */
	uint32 Signature() const;

public:
	/**
	 * A vehicle of Kind put down standing pulled over at Distance along a lane, as far over to its kerb as it has room, about to
	 * go back into it: signalling away from the kerb, it does once whoever comes behind it has room (Traffic.md, Parking) --
	 * one come out of a spot by the road. A null handle where Track is no lane.
	 */
	FDreamCityAgentHandle AddPulledOver(int32 Track, double Distance, int32 Kind);

	/** Whether one Length long may come out onto a lane with its front at Front: none on it beside there or just ahead, and
	 *  whoever comes up behind it, on it or on the way onto it, able to stop short of it braking no harder than is safe. */
	bool HasRoomToPullOut(int32 Track, double Front, double Length) const;

	/** How far along Track the point on it nearest Point is, cm; and how far over towards its kerb a vehicle of Kind on it can
	 *  stand, cm, as far as its width leaves room. */
	double AlongTrack(const int32 Track, const FVector& Point) const
	{
		return Along(Track, Point);
	}
	double MaxSideOf(int32 Track, int32 Kind) const;

	/** How fast vehicles may go on a track, cm/s: its road's limit, or a turn's. */
	double LimitOf(const int32 Track) const
	{
		return SpeedLimits.IsValidIndex(Track) ? SpeedLimits[Track] : 0.0;
	}

private:
	TSharedRef<const FDreamCityLaneGraph> Graph;
	TArray<double> SpeedLimits;
	TArray<FDreamCityVehicleKind> Kinds;
	FDreamCityTrafficSettings Settings;
	FDreamCityRandom Random;
	uint64 SeedRoot = 0;
	TSharedRef<IDreamCityTrafficPolicy> Policy;

	TDreamCityAgentPool<FDreamCityVehicle> Vehicles;
	uint32 Made = 0;
	double Time = 0.0;

	/** The active areas (SetActiveAreas), and the steps taken: whose turn it is out of them. */
	TArray<FDreamCityActiveArea> Areas;
	uint32 Steps = 0;

	/** The movements that give way, merging onto a freeway, by track. */
	TArray<bool> Yields;

	/** Where no lights stand at a junction, by movement track: how its road comes in (0 where the junction has lights, or no
	 *  rule; else 1 + EDreamCityApproach), whether it turns across the traffic coming the other way, and the movements through
	 *  the junction from other roads whose ways cross its own or end on its lane. */
	TArray<uint8> Approach;
	TArray<bool> TurnsAcross;
	TArray<TArray<int32>> Conflicts;

	/** Of each of those, how far along the other way it is crossed -- that way's end where the two end on one lane, cm. */
	TArray<TArray<double>> ConflictsAt;

	/** The same, of every junction, lights or not: what one with the way waits for, and who stops for it. */
	TArray<TArray<int32>> Crossings;

	/** Of each of those, how far along the other way it is crossed -- that way's end where the two end on one lane, cm. */
	TArray<TArray<double>> CrossingsAt;

	/** Signalled junctions: their roads in, in turn; the turn each movement's road has; each junction's offset in the cycle. */
	TMap<int32, TArray<int32>> Legs;
	TArray<int32> LegOf;
	TMap<int32, double> Offsets;

	/** The vehicles on each track, front first, by slot: Ranges[Track] is a span of Order. */
	TArray<int32> Order;
	TMap<int32, TPair<int32, int32>> Ranges;

	/** Where each slot's vehicle is in Order. */
	TArray<int32> Position;

	/** The obstacles, by track, front first. */
	TMap<int32, TArray<FDreamCityObstacle>> Obstacles;

	/** The places to keep clear, by track, nearest its start first: from and to, cm along it. */
	TMap<int32, TArray<TPair<double, double>>> KeepClear;
	TMap<int32, TArray<TPair<double, double>>> NoStopping;
	TMap<int32, TArray<TPair<double, double>>> NoStoppingLines;
	TMap<int32, double> KerbRooms;
	TMap<int32, TArray<TPair<double, double>>> Slow;
	double SlowSpeed = 0.0;
	TFunction<bool(const FVector&)> NoneSpawnAt;

	/** The tracks shut (SetShut); which piece of the tracks each is of, whole and without them -- INDEX_NONE for one shut --
	 *  worked out while any is; and the pieces the viewers stood in, whole and open, as last gathered. */
	TBitArray<> Shut;
	TArray<int32> WholePieces;
	TArray<int32> OpenPieces;
	TArray<int32> ViewerWhole;
	TArray<int32> ViewerOpen;

	/** The tracks closed (SetClosed), as worked out; empty while none is. */
	TBitArray<> Closed;

	/** Where vehicles moving over still are, half in the lane they left, by track, front first: made with the step's order. */
	TMap<int32, TArray<FDreamCityObstacle>> Ghosts;

	/** The lanes new vehicles may come onto, their lengths added up, and where the viewers stood when they were found. */
	TArray<int32> Candidates;
	TArray<double> CandidateLengths;
	FDreamCityDensity Density;
	TArray<FVector> GatheredAt;
	int32 Target = 0;

	/** Steps since Redeal while the lanes are filled again; -1, none. */
	int32 RedealSteps = -1;
};
