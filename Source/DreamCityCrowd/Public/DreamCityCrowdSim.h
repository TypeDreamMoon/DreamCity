// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentPool.h"
#include "DreamCityAgents.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "DreamCityCrowdPolicy.h"
#include "DreamCityRandom.h"
#include "Tasks/Task.h"

class FDreamCityCrossings;
class FDreamCityVehicleSim;
class FDreamCityWalkGraph;
struct FDreamCityJaywalk;
struct FDreamCityObstacle;

// The city's people as numbers: each a place on a walkway and a speed, moved a fixed step at a time. Nothing here draws,
// collides or loads anything, so it runs the same in a test as in a game, the same every time for the same seed, viewers and
// traffic: what a person is to the player -- drawn far off, an actor near, knocked down by a car -- is the crowd component's.

/** What a kind of person is to the crowd: the room they take, and how often they come among the others. */
/** What stands in the way on the walkways, still -- a piece of a city knocked over -- as a disc where it stands on the ground. */
struct FDreamCityWalkBlock
{
	FVector Location = FVector::ZeroVector;
	double Radius = 0.0;
};

/** Someone to go round who walks where they will -- a player -- where they are and how fast they go. */
struct FDreamCityPasser
{
	FVector Location = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	double Radius = 40.0;
};

struct FDreamCityPersonKind
{
	/** cm: the circle they stand in. */
	double Radius = 30.0;

	double Weight = 1.0;
};

/** How people walk, cross roads and keep out of each other's way, and how many there are, round which viewers. */
struct FDreamCityCrowdSettings
{
	/** How fast people like to walk, cm/s, and how much faster or slower each does, as a share of it either way. */
	double WalkSpeed = 135.0;
	double SpeedSpread = 0.15;

	/** How fast they get up to speed, and how hard they slow down, cm/s². */
	double Acceleration = 200.0;
	double Deceleration = 500.0;

	/** How far ahead they look for someone in their way, and the gap they keep behind someone, cm. */
	double LookAhead = 400.0;
	double Gap = 30.0;

	/** How fast they step aside, cm/s. */
	double SideSpeed = 70.0;

	/** The side they keep to, passing those coming the other way on the other. */
	bool bKeepRight = true;

	// At the end of a walkway each goes on one of the ways from there, drawn by these weights: along the next stretch of
	// sidewalk, round a corner, over a road, across open ground. Back the way they came only where there is no other.

	double AlongWeight = 2.0;
	double CornerWeight = 1.0;
	double CrossingWeight = 1.0;
	double OpenWeight = 1.0;

	/** Over a crossing with lights people start only on red for the road, with this long to spare beyond what crossing
	 *  takes them, s. */
	double CrossingMargin = 2.0;

	/** How much faster than they walk they cross a road. */
	double CrossingHurry = 1.15;

	/** Nobody steps onto a crossing a vehicle with its siren on comes over within this long, s (Traffic.md, Duties). */
	double SirenLead = 8.0;

	// Away from its crossings people now and then cross a road straight over, between its sidewalks: going somewhere, where
	// that saves them going round by a crossing; going nowhere in particular, from a stretch of sidewalk along the way. Never
	// a road of more lanes than JaywalkMaxLanes, and only into a gap in its traffic: nothing on it reaching where they cross a
	// lane until JaywalkGap after they are over it.

	/** How likely someone is to, from each stretch of sidewalk they come onto. */
	double JaywalkShare = 0.1;

	/** s. */
	double JaywalkGap = 3.0;

	int32 JaywalkMaxLanes = 4;

	// The people there are: as many as Density asks of the walkways within SpawnRadius of the viewers, MaxPeople at most.

	/** People to a kilometre of walkway. */
	double Density = 40.0;

	int32 MaxPeople = 300;

	/** New people come between MinSpawnDistance and SpawnRadius of a viewer, where no viewer sees them, cm. */
	double SpawnRadius = 15000.0;
	double MinSpawnDistance = 4000.0;

	/** People go beyond DespawnRadius of every viewer, where none sees them, cm. */
	double DespawnRadius = 18000.0;

	/** Past a way shut (SetShut) -- a blockade's, a stage kept clear -- where the viewers cannot walk on to, people still come
	 *  this far along the walkways beyond it, cm: what is seen past it is not left empty. 0 for none. */
	double SeenPastBlockade = 8000.0;

	/** How far a viewer sees a person, cm. */
	double ViewDistance = 20000.0;

	/** New people a step at most. */
	int32 SpawnsPerStep = 4;

	/** Someone stood still this long where no viewer sees them is taken away, s. */
	double StuckTime = 120.0;
};

/** What someone is told of how they walk, over what the crowd's settings say: by their behaviour, say. */
struct FDreamCityPersonOrders
{
	/** How fast they walk, as a share of their own pace. */
	double PaceFactor = 1.0;

	/** They stand where they are. */
	bool bStand = false;

	/** Turned round each time this changes, once, at the next step: 0 never turns them. */
	uint32 TurnBack = 0;

	/** Over a road away from its crossings: how likely they are to, the gap they want, s, and the most lanes they cross so;
	 *  below 0, as the crowd's settings say. */
	double JaywalkShare = -1.0;
	double JaywalkGap = -1.0;
	int32 JaywalkMaxLanes = -1;

	bool operator==(const FDreamCityPersonOrders& Other) const = default;
};

/** Where a person is on the walkways: the edge, how far along it from its Start, which way along it they walk, and how far
 *  to the right of its middle they are, as it runs from its Start to its End, cm. */
struct FDreamCityPersonPlace
{
	int32 Edge = INDEX_NONE;
	double Distance = 0.0;
	bool bForward = true;
	double Side = 0.0;
};

/** Where someone is with a point someone uses, off the walkway (FDreamCityCrowdSim::SitDown): on their way to it from where
 *  they left the walkway, settling onto it, there, getting up, or on their way back; None, on the walkway. */
enum class EDreamCityAtSpot : uint8
{
	None,
	Going,
	Settling,
	There,
	Rising,
	Leaving,
};

/** Someone at a point someone uses: the point, where they step onto it from, how they are there, and how far into it. */
struct FDreamCityPersonAtSpot
{
	EDreamCityAtSpot Stage = EDreamCityAtSpot::None;

	/** Where they are there -- the point's reference, X the way they face, for someone lying the way their head is -- and the
	 *  way onto it, on the ground. */
	FTransform Point;
	FVector Way = FVector::ZeroVector;

	/** How they are there, as drawn far off: 1 sitting, 2 leaning, 3 lying; 0 standing. */
	uint8 Pose = 0;

	/** Seconds into the stage; and where they stood a step ago, for drawing between. */
	double Time = 0.0;
	FTransform Was;
};

/** One person of the crowd. */
struct FDreamCityPerson
{
	int32 Kind = 0;

	/** Where they are now, and were a step ago, for drawing between the two. */
	FDreamCityPersonPlace Place;
	FDreamCityPersonPlace Previous;

	/** cm/s along the walkway; and how fast they like to walk. */
	double Speed = 0.0;
	double Pace = 135.0;

	/** How far to their own side of the walkway they keep, from 0 at its middle to 1 at its edge. */
	double Keep = 0.5;

	/** The edge they go on to at the end of the one they are on, chosen as they came onto it. */
	int32 NextEdge = INDEX_NONE;

	/** Standing at the end of their edge for the road they cross next, or where they step off it to cross away from its
	 *  crossings; and let over it, as they came to it. */
	bool bWaiting = false;
	bool bCleared = false;

	/** The way over the road away from its crossings they mean to take off the sidewalk they are on, its walk edge; INDEX_NONE
	 *  for none. And, on one, the way they walked along the road, to walk on by on the other side. */
	int32 Jaywalk = INDEX_NONE;
	FVector2D Heading = FVector2D::ZeroVector;

	/** Seconds they have stood still. */
	double Standing = 0.0;

	/** cm walked since they came: for a walk to be drawn in step with them. */
	double Walked = 0.0;

	/** Which person this is, counted from the first the crowd made. */
	uint32 Number = 0;

	/** How many steps they walk once in, where they stand (FDreamCityActiveArea): 1 in an active area or with none set. */
	int32 Every = 1;

	/** Their place is told from outside, where they are an actor knocked down or running from a car: the crowd moves them no
	 *  further, nor takes them away. */
	bool bExternal = false;

	/** What they are told, over the crowd's settings; and the turn back they last took. */
	FDreamCityPersonOrders Orders;
	uint32 TurnedBack = 0;

	/** Where they are going -- a walk edge, and how far along it from its start -- and the edges they go on by after the one
	 *  they are on, the last of them the goal's; GoalEdge INDEX_NONE for nowhere in particular. */
	int32 GoalEdge = INDEX_NONE;
	double GoalDistance = 0.0;
	TArray<int32> Route;

	/** They came to their goal, and stand there until told otherwise. */
	bool bArrived = false;

	/** Kept, however far from every viewer and however long they stand: someone of a story. */
	bool bKept = false;

	/** At a point someone uses, off the walkway: none of the walkway's to move, nor in anyone's way there. */
	FDreamCityPersonAtSpot AtSpot;
};

/**
 * A city's people, moved a fixed step at a time. Each step: every person finds how fast to walk and which side to keep from
 * where everyone was at the step's start -- someone ahead going their way, someone coming the other way, a road to wait at
 * -- and moves; at the end of a walkway each goes on along another; people too far from every viewer, or stood still where
 * none sees them, go; and new ones come round the viewers where they are not seen. Over a road at lights they cross on red
 * for that road, when there is time; over one without, when nothing coming could not stop for them; and the traffic stops
 * short of a crossing anyone is on. The same seed, viewers and traffic make the same people.
 */
class DREAMCITYCROWD_API FDreamCityCrowdSim
{
public:
	/**
	 * People on Walks. Crossings, where given, keep them to the traffic's lights and gaps; Kinds are the people it makes, by
	 * weight; one of 30 cm when there are none.
	 */
	FDreamCityCrowdSim(TSharedRef<const FDreamCityWalkGraph> InWalks, TSharedPtr<const FDreamCityCrossings> InCrossings, TArray<FDreamCityPersonKind> InKinds,
		const FDreamCityCrowdSettings& InSettings, uint64 Seed);

	/** Waits for a step begun ahead. */
	~FDreamCityCrowdSim();

	FDreamCityCrowdSim(const FDreamCityCrowdSim&) = delete;
	FDreamCityCrowdSim& operator=(const FDreamCityCrowdSim&) = delete;

	/**
	 * One step of DeltaSeconds round Viewers, crossing roads as Traffic lets them; with no traffic, people cross as they come
	 * to a road. How fast each walks and where across the way, from where everyone was at its start, is worked out for them all
	 * at once on the task graph; what they are let do at the roads, and the moving, one by one in slot order.
	 */
	void Step(double DeltaSeconds, TConstArrayView<FDreamCityViewer> Viewers, const FDreamCityVehicleSim* Traffic);

	/**
	 * Begins the next step now, on other threads, while the game goes on: how fast each would walk and where across the way,
	 * from where everyone is. Step, called next, takes that up; anything told the crowd in between -- someone added, ordered,
	 * put somewhere -- waits for it, and Step works it out again. The same people either way.
	 */
	void BeginStep();

	/** Fills the walkways round the viewers at once, out to the spawn radius, seen or not: people already there as the city
	 *  appears. */
	void Populate(TConstArrayView<FDreamCityViewer> Viewers);

	/**
	 * Deals the walkways again, as after a jump of the time: everyone no viewer sees taken away -- not the kept, nor those whose
	 * place is told from outside -- and the walkways round the viewers filled again where none sees, many a step until they are
	 * full (IsRedealing). With bEvenSeen everyone else too, and the walkways filled again at once, seen or not.
	 */
	void Redeal(TConstArrayView<FDreamCityViewer> Viewers, bool bEvenSeen);

	/** Whether the walkways are still being filled again after Redeal, and for how many steps they have been. */
	bool IsRedealing() const
	{
		return RedealSteps >= 0;
	}

	int32 GetRedealSteps() const
	{
		return RedealSteps;
	}

	/** A person of Kind at Place, walking off at their pace. An invalid handle when the place is on no edge. */
	FDreamCityAgentHandle Add(const FDreamCityPersonPlace& Place, int32 Kind = 0);

	bool Remove(const FDreamCityAgentHandle& Person);

	/** Makes a person's place told from outside, or the crowd's again: told from outside, at a point no more. */
	bool SetExternal(const FDreamCityAgentHandle& Person, bool bExternal);

	/** Keeps someone however far from every viewer and however long they stand, or lets them go as anyone. */
	bool SetKept(const FDreamCityAgentHandle& Person, bool bKept);

	/** Makes someone of Kind, walking at Pace: someone the city knows, whose looks and gait are their own. */
	bool Restyle(const FDreamCityAgentHandle& Person, int32 Kind, double Pace);

	/** How many come where, and of what kinds: per walk edge, a factor of the density and the kinds' weights there
	 *  (FDreamCityPlaces::Density); empty, everywhere as the settings say. People already about stay. */
	void SetDensity(FDreamCityDensity InDensity);

	/** What stands in the way on the walkways, from the next step on, until told again: people keep round each as round
	 *  someone standing there -- to whichever side there is room, nearer their own -- and slow short of it while it is in
	 *  their way. */
	void SetBlocks(TArray<FDreamCityWalkBlock> InBlocks);

	/** Those to go round who walk where they will -- the players, with a profile that has the crowd step round them (Life.md,
	 *  Profiles) -- from the next step on: people coming at them seen as far off as anyone coming, kept to their own side of
	 *  them at their own pace, and stood a step short where too near to go round. */
	void SetPassers(TArray<FDreamCityPasser> InPassers);

	/** Where none comes, by walk edge, from the next look on (a game's areas and fade-outs: Life.md, Profiles): those about
	 *  stay. */
	void SetNoneCome(TBitArray<> InNoneCome);

	/** Where people walk every step (Agents.md, Active areas): out of all of them, each walking once every OutsideEvery steps,
	 *  by turns by their number, as far as those steps take them; none, everyone every step. Told from outside, like the
	 *  density: not written with the crowd. */
	void SetActiveAreas(TArray<FDreamCityActiveArea> InAreas);

	/** How many steps the crowd has taken. */
	uint32 GetSteps() const
	{
		return Steps;
	}

	/** Over 0, everyone's own pace given up for this, cm/s; 0, each their own again. */
	void SetSyncedPace(double Pace);

	/** The share of people who cross away from the crossings, for those planning it from now on. */
	void SetJaywalkShare(double Share);
	/** How fast someone walks unhurried: their own pace, else the synced one. */
	double PaceOf(const FDreamCityPerson& Person) const
	{
		return SyncedPace > 0.0 ? SyncedPace : Person.Pace;
	}

	/** The kinds' weights on a walk edge: as the density says there, else their own. */
	TArray<double> KindWeightsAt(int32 Edge) const;

	/** Puts a person at Place, going at Speed: one coming back to the walkways where they got up. */
	bool SetPlace(const FDreamCityAgentHandle& Person, const FDreamCityPersonPlace& Place, double Speed = 0.0);

	/** Tells someone how to walk, from the next step on, until told again; a turn back new to them turns them round now. */
	bool SetOrders(const FDreamCityAgentHandle& Person, const FDreamCityPersonOrders& Orders);

	/**
	 * Sends someone Distance along Edge, from its start, by the shortest way on the walkways -- turning round now where it lies
	 * behind them -- to stand there when they come to it (bArrived). False, and nothing changed, where there is no way there.
	 */
	bool SetGoal(const FDreamCityAgentHandle& Person, int32 Edge, double Distance);

	/** Sends someone nowhere in particular: they walk on as they choose. */
	bool ClearGoal(const FDreamCityAgentHandle& Person);

	/** How long someone takes to sit down, lean or lie at a point, and to get up from it, s. */
	static constexpr double SettleTime = 1.0;

	/**
	 * Takes someone off the walkway where they stand to a point someone uses: a straight walk to Way, the way onto it on the
	 * ground, then SettleTime onto Point, there as Pose says -- 1 sitting, 2 leaning, 3 lying, 0 standing -- until GetUp. At
	 * it they are moved by none of the walkway's, in nobody's way, and stood still only from when they are there. bThere puts
	 * them there at once: someone come to the crowd as they were at it. False for someone gone, or told from outside.
	 */
	bool SitDown(const FDreamCityAgentHandle& Person, const FTransform& Point, const FVector& Way, uint8 Pose, bool bThere = false);

	/** Gets someone up from the point they are at and back to where they left the walkway, walking on from there as they are
	 *  told; at once, one only on their way to it. bAtOnce, what they were at gone from under them -- knocked over, taken,
	 *  packed away: on their feet this step where they stepped onto it, walking back from there. False for someone at none. */
	bool GetUp(const FDreamCityAgentHandle& Person, bool bAtOnce = false);

	/** What the traffic must stop for: anyone on a crossing, or stepping onto it, stops every track over it short of it. */
	void GatherObstacles(TArray<FDreamCityObstacle>& Out) const;

	/** The walk edge someone is let over the road onto: the way over it away from the crossings, where they mean to cross so,
	 *  else the crossing they go onto next; none where they are not let over, or let over nothing. What the traffic is kept
	 *  off for them (GatherObstacles), and what a game or a test asks to know who is let over where. */
	int32 ClearedOnto(const FDreamCityPerson& Person) const;

	/** How long someone takes over the road by a walk edge, s: its length at the pace they hurry over roads at. What they are
	 *  asked whether to cross with (FDreamCityCrossChoice::Takes). */
	double CrossingTime(const FDreamCityPerson& Person, int32 Edge) const;

	/** Sets the crowd's time, s. For a crowd just made, so that it runs on the city's clock. */
	void SetTime(const double InTime)
	{
		Settle();
		Time = InTime;
	}

	/** Who answers for people where they decide (DreamCityCrowdPolicy.h); none puts back the crowd's own. */
	void SetPolicy(TSharedPtr<IDreamCityCrowdPolicy> InPolicy);

	/**
	 * Shuts these walk edges, and opens every other (Crowd.md, Ways shut). Whoever is on one leaves it away from where it is
	 * shut -- by its nearer end, where all of it is -- never past it; whoever is going somewhere finds their way again round
	 * them, and goes on as they will where there is none; whoever was to walk onto one goes on another; and none comes on one.
	 * Someone over a road away from its crossings, or at a point someone uses, is left to it. Told from outside, like the
	 * density: not written with the crowd.
	 */
	void SetShut(TConstArrayView<FDreamCityShutEdge> InShut);

	/** The walk edges shut now, by edge. */
	const TBitArray<>& GetShut() const
	{
		return Shut;
	}

	/** Spans along a walk edge, from and to, cm along it. */
	using FSpans = TArray<FVector2D, TInlineAllocator<2>>;

	/**
	 * Whether people come, and stay where none sees them, Distance along Edge from its Start, as the viewers stood when the
	 * walkways round them were last gathered (Crowd.md, Where people come): where they can walk to from there, past what is shut;
	 * within SeenPastBlockade beyond it, along the walkways; and anywhere of the walkways nothing shut parts from the viewers'.
	 * Everywhere, with nothing shut.
	 */
	bool MayBeAt(int32 Edge, double Distance) const;

	IDreamCityCrowdPolicy& GetPolicy() const
	{
		return *Policy;
	}

	/** Takes these settings from the next step on: how people walk, cross and choose their way, and how many come and go
	 *  where; each keeps the pace they were given, and the side they keep to is the crowd's from when it was made. */
	void SetSettings(const FDreamCityCrowdSettings& InSettings);

	const TDreamCityAgentPool<FDreamCityPerson>& GetPeople() const
	{
		return People;
	}

	const FDreamCityWalkGraph& GetWalks() const
	{
		return *Walks;
	}

	/** Whether someone is on an escalator, carried, standing: their feet keep still however fast they go. */
	bool IsRiding(const FDreamCityPerson& Person) const;

	/** How fast someone walks: what they go, but nothing on an escalator, where they stand. */
	double WalkingSpeedOf(const FDreamCityPerson& Person) const;

	TConstArrayView<FDreamCityPersonKind> GetKinds() const
	{
		return Kinds;
	}

	const FDreamCityCrowdSettings& GetSettings() const
	{
		return Settings;
	}

	/** Where a place is, on the ground: its edge's middle there, Side to its right; and the way someone there walks. */
	FVector LocationOf(const FDreamCityPersonPlace& Place, FVector* OutFacing = nullptr) const;

	/** Where a person stands Alpha of the way from where they were a step ago to where they are, and the way they face; at a
	 *  point someone uses, where they are with it. */
	FTransform TransformOf(int32 Slot, double Alpha) const;

	/** Where someone at a point someone uses is with it now, its stage as far as it has gone. */
	FTransform AtSpotTransform(const FDreamCityPerson& Person) const;

	/** Of those at a point someone uses, how they are there: 1 sitting, 2 leaning, 3 lying, from when they are settled on it
	 *  until they rise; 0 otherwise. */
	static uint8 PoseOf(const FDreamCityPerson& Person)
	{
		return Person.AtSpot.Stage == EDreamCityAtSpot::There || Person.AtSpot.Stage == EDreamCityAtSpot::Settling || Person.AtSpot.Stage == EDreamCityAtSpot::Rising
			? Person.AtSpot.Pose : 0;
	}

	/** Seconds simulated. */
	double GetTime() const
	{
		return Time;
	}

	/** How many people the walkways round the viewers ask for, as last worked out. */
	int32 GetTarget() const
	{
		return Target;
	}

	/** A digest of every person's state, for telling two runs apart. */
	uint32 Digest() const;

	/**
	 * Writes all the crowd is now to Ar -- everyone in their slot, the count it numbers them by, its time, where its stream is,
	 * the walkways it last found round the viewers -- or, loading, takes that back, to go on from there as it would have: the
	 * same steps after as there would have been. A step begun ahead is let go of. Loading takes only what was written for the
	 * same walkways and kinds, and none of it where any is amiss: false, and the crowd as it was. What it is told from outside
	 * -- its policy, its density -- it is told again.
	 */
	bool Serialize(FArchive& Ar);

private:
	/** What a save of the crowd was written for: its walk edges, how long each, its nodes and its kinds. */
	uint32 Signature() const;

	/** How far either side of an edge's middle someone of Radius can be, cm. */
	double Room(int32 Edge, double Radius) const;

	/** The way a person goes on at the end of Edge, from Node: drawn by the ways' weights, never back unless it is the only way. */
	int32 ChooseNext(int32 Edge, int32 Node, const FDreamCityPerson& Person);

	/** Finds someone's way to their goal from where they are, and turns them to it. */
	bool Route(FDreamCityPerson& Person, int32 Edge, double Distance);

	/** Puts a person onto the start of Edge from Node, Over cm along it: on the same side of their way as they were on, or
	 *  LandSide across it where set, as far over as there is room. EnterPlace is where, for someone of Kind from a place. */
	void Enter(FDreamCityPerson& Person, int32 Edge, int32 Node, double Over, TOptional<double> LandSide = {});
	FDreamCityPersonPlace EnterPlace(int32 Kind, const FDreamCityPersonPlace& From, int32 Edge, int32 Node, double Over, TOptional<double> LandSide) const;

	/** Who goes before whom where their ways meet, the higher first: riding; over the road; let over it and stepping onto it,
	 *  or just off it and leaving its kerb; walking; standing -- waiting at a kerb, told to, or come where they were going.
	 *  Within each, whoever was made first; never two the same. Everyone gives way, and makes way, to whoever ranks higher,
	 *  and only to them, so that none waits on anyone waiting on them. */
	uint64 RankOf(const FDreamCityPerson& Person) const;

	/** Where someone ends up moving Travel on, Side across their way (to its right as they walk), as the step moves them --
	 *  coming onto another walkway LandSide across it where set; Travel cut short where the step would take them round more
	 *  than one turn, or off a way over the road onto the far sidewalk. */
	FDreamCityPersonPlace PlaceAfter(const FDreamCityPerson& Person, double Side, double& InOutTravel, TOptional<double> LandSide) const;

	/** Whether someone in Slot may move to At this step: no nearer than the room both take to anyone on the walkway At is on
	 *  -- those already moved this step where they are now, those still to move where they were -- or, as near already, no
	 *  nearer than that. */
	bool Fits(const FDreamCityPerson& Person, int32 Slot, const FDreamCityPersonPlace& At) const;

	/** Someone's move this step, Side across their way and Travel on, cut to what fits: as they want; or, coming onto another
	 *  walkway beside someone, onto it as near the side they would come onto it at as there is room (LandSide); or on but not
	 *  across; or as far on as fits; or, as always fits, where they are. */
	void FitMove(const FDreamCityPerson& Person, int32 Slot, double& Side, double& Travel, TOptional<double>& LandSide) const;

	/** What someone stepping onto a crossing now has to go by, given what the traffic is doing: whether they may, as the crowd
	 *  sees it. A way over the road away from its crossings too, from the sidewalk they are on. */
	FDreamCityCrossChoice CrossingAhead(int32 Edge, const FDreamCityPerson& Person, const FDreamCityVehicleSim* Traffic);

	/** Whether there is room to step off the road at the far side of Edge, a way over it, for someone about to go onto it
	 *  (FDreamCityCrossChoice::bRoomOff): from where everyone stood at the step's start. */
	bool RoomToStepOff(int32 Edge, const FDreamCityPerson& Person) const;

	/** Whether a vehicle is over a crossing's place on Track, or coming to it too fast to stop short, or in the junction already
	 *  on its way out over the place where that way begins; or, Within more than 0, reaching it within that many seconds at
	 *  the speed it goes. */
	bool Threatens(const FDreamCityVehicleSim& Traffic, int32 Track, double ZoneStart, double ZoneEnd, double Within = 0.0);

	/** Whether someone just come onto a sidewalk crosses its road away from its crossings, and where: their Jaywalk. Drawn from
	 *  who they are, the edge and how far they have walked, not from the crowd's stream, so that it reshuffles nothing else. */
	void PlanJaywalk(FDreamCityPerson& Person);

	/** Chooses again the way on from the end someone walks towards, and whether they cross a road away from its crossings:
	 *  going on another way than before, no longer waiting to cross, nor let over. */
	void ChooseOnward(FDreamCityPerson& Person);

	/** Of someone on a shut edge, the way they leave it: true by its End. Unset where their edge is open. */
	TOptional<bool> WayOffShut(const FDreamCityPerson& Person) const;

	/** Off the sidewalk onto their way over the road, where they stand; and off it onto the far sidewalk, walking on the way
	 *  they walked, or on their way where they are going somewhere. JaywalkStartPlace is where on it, for someone of Kind
	 *  stepping off From. */
	void StartJaywalk(FDreamCityPerson& Person);
	FDreamCityPersonPlace JaywalkStartPlace(int32 Kind, const FDreamCityJaywalk& Jaywalk, const FDreamCityPersonPlace& From) const;
	FDreamCityPersonPlace JaywalkEndPlace(int32 Kind, const FDreamCityJaywalk& Jaywalk, const FDreamCityPersonPlace& From, const FVector2D& Heading,
		TOptional<double> LandSide = {}) const;
	void EndJaywalk(FDreamCityPerson& Person, TOptional<double> LandSide = {});

public:
	/**
	 * The slots of those walking or standing about Center, within Radius and a little more, as they stood at the step's start,
	 * by the cells they stood in then -- none told from outside, none at a point someone uses (AtSpot), whom the cells do not
	 * hold. Read only, for what goes on about them (a stimulus they feel): where each is now is the caller's to say. Someone
	 * come since the step began is not among them till the next.
	 */
	void PeopleAbout(const FVector& Center, double Radius, TArray<int32>& OutSlots) const;

private:
	/** Where everyone not told from outside stands and faces, and the cells they stand in, made afresh at the start of a step. */
	void Locate();
	FIntPoint CellOf(const FVector& Location) const;

	/** A person's move this step, from where everyone was at its start: how fast, where across the way, whether they wait at a
	 *  kerb, are let over or give up crossing away from the crossings. And what is still to be asked of a road they come up
	 *  to -- its walk edge, how far short of it they would stop -- and what finishing the move takes then. */
	struct FMove
	{
		int32 Slot = INDEX_NONE;
		double Speed = 0.0;
		double Side = 0.0;
		bool bWaiting = false;
		bool bCleared = false;
		bool bDropJaywalk = false;
		/** Stepping back out of the way of someone who goes before them. */
		bool bBack = false;
		int32 Ask = INDEX_NONE;
		double AskStop = 0.0;
		double Cap = 0.0;
		double Pace = 0.0;
		double Here = 0.0;
		double Want = 0.0;
		/** The steps it covers (FDreamCityPerson::Every). */
		int32 Every = 1;
	};

	/** Every person's move worked out from where everyone stands, each reading only that: on the task graph. */
	void WorkOutMoves();
	void WorkOutMove(FMove& Move) const;

	/** The asks, highest ranked first, and every move finished. */
	void FinishMoves(double DeltaSeconds, const FDreamCityVehicleSim* Traffic);

	/** Waits for a step begun ahead and drops it: what is about to be told the crowd changes where everyone is. */
	void Settle();

	/** Those at a point someone uses, a step on with it. */
	void StepAtSpots(double DeltaSeconds);

	void Despawn(TConstArrayView<FDreamCityViewer> Viewers);
	void Spawn(TConstArrayView<FDreamCityViewer> Viewers, int32 Most, bool bSeenToo);
	void Gather(TConstArrayView<FDreamCityViewer> Viewers);

	/** Which piece each place is of with what is shut now, and what is in sight past it: worked out each time it is shut. */
	void WorkOutReach();

	/** Of the walk nodes and after them the ways over the roads, which piece each is of: of the walk graph whole, or with what
	 *  is shut now, an edge shut partway joining its ends no more. */
	void WorkOutPieces(bool bOpen, TArray<int32>& Out) const;

	/** Which of those Distance along Edge is with: of a way over a road, it; of an edge shut partway, with what is shut, its end
	 *  on that side; of one shut all along, none; else its Start. */
	int32 PlaceKey(int32 Edge, double Distance, bool bOpen) const;

	/** The spans along Edge people come on (MayBeAt), from and to, cm along it, in order. */
	void SpansOf(int32 Edge, FSpans& Out) const;

	TSharedRef<const FDreamCityWalkGraph> Walks;
	TSharedPtr<const FDreamCityCrossings> Crossings;
	TArray<FDreamCityPersonKind> Kinds;
	FDreamCityCrowdSettings Settings;
	FDreamCityRandom Random;
	uint64 JaywalkSeed = 0;
	TSharedRef<IDreamCityCrowdPolicy> Policy;

	TDreamCityAgentPool<FDreamCityPerson> People;
	uint32 Made = 0;
	double Time = 0.0;

	/** The active areas (SetActiveAreas), and the steps taken: whose turn it is out of them. */
	TArray<FDreamCityActiveArea> Areas;
	uint32 Steps = 0;

	/** Where each slot's person stood at the step's start, the way they faced and their right; and the slots in each cell of
	 *  the ground, LookAhead across, in slot order. */
	struct FSpot
	{
		FVector Location = FVector::ZeroVector;
		FVector Facing = FVector::ForwardVector;
		FVector Right = FVector::RightVector;
		/** Who goes before whom (RankOf). */
		uint64 Rank = 0;
	};
	TArray<FSpot> Spots;
	TMap<FIntPoint, TArray<int32>> Cells;

	/** Where each slot's person stands as the step moves them, one by one: moved, or still where they were. */
	TArray<FVector> StepSpots;

	/** The walk nodes a crossing begins or ends at. */
	TBitArray<> Kerbs;

	/** The walk edges shut (SetShut), and how far along each its way is shut, where not all of it. */
	TBitArray<> Shut;
	TMap<int32, double> ShutAt;

	/**
	 * Which piece of the walk graph each place is of (PlaceKey), whole and with what is shut; worked out only while something
	 * is. Past what is shut, the spans of each edge within SeenPastBlockade of it along the walkways. And the pieces the viewers
	 * stood in, whole and open, as the walkways round them were last gathered.
	 */
	TArray<int32> WholePieces;
	TArray<int32> OpenPieces;
	TMap<int32, FSpans> PastShut;
	TArray<int32> ViewerWhole;
	TArray<int32> ViewerOpen;

	/** What stands in the way, and in which of the cells each stands. */
	TArray<FDreamCityWalkBlock> Blocks;
	TArray<FDreamCityPasser> Passers;
	TBitArray<> NoneCome;
	double SyncedPace = 0.0;
	TMap<FIntPoint, TArray<int32>> BlockCells;

	/** The moves of the step under way, or of the one begun ahead; and that one, while it holds. */
	TArray<FMove> Moves;
	UE::Tasks::FTask Begun;
	bool bBegun = false;

	/** The traffic's vehicles by track, for the step under way; made when first asked for. */
	TMap<int32, TArray<int32>> VehiclesOn;
	bool bVehiclesSorted = false;

	/** The edges new people may come onto, their lengths, and where the viewers stood when they were found. */
	TArray<int32> Candidates;
	TArray<double> CandidateLengths;
	/** Of each, the spans along it people come on (SpansOf); not written. */
	TArray<FSpans> CandidateSpans;
	FDreamCityDensity Density;
	TArray<FVector> GatheredAt;
	int32 Target = 0;

	/** Steps since Redeal while the walkways are filled again; -1, none. */
	int32 RedealSteps = -1;
};
