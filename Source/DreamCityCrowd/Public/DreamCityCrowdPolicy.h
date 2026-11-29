// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCrowdPerson.h"
#include "DreamCityStimuli.h"
#include "DreamCityVehicleSim.h"

class AActor;
class FDreamCityCrowdSim;
class FDreamCityRandom;
struct FDreamCityPerson;

/** Someone at the end of a walkway choosing where to go on: the walkway they walked, the walk node they reach, the ways on
 *  from it and how likely the crowd of its own would take each. */
struct FDreamCityWayChoice
{
	/** The person as they are; one being made, as they will be. Their Number is who they are for as long as they walk. */
	const FDreamCityPerson* Person = nullptr;

	int32 Edge = INDEX_NONE;
	int32 Node = INDEX_NONE;

	/** The walkways on, as edges of the walk graph, and the crowd's own weight for each: along the sidewalk, round the
	 *  corner, over the road, by the crowd's settings. None at a dead end. */
	TConstArrayView<int32> Ways;
	TConstArrayView<double> Weights;
};

/** Someone coming up to a road: the crossing ahead, and whether the crowd of its own would let them onto it now -- red for
 *  the road with time to spare where there are lights, and nothing on the road about to come over it. */
struct FDreamCityCrossChoice
{
	const FDreamCityPerson* Person = nullptr;
	int32 Crossing = INDEX_NONE;
	bool bClear = false;

	/** Whether the road has lights there; what they show the road, and for how many seconds more; and how long crossing
	 *  takes them, s. */
	bool bLights = false;
	EDreamCitySignal Signal = EDreamCitySignal::None;
	double SignalLeft = 0.0;
	double Takes = 0.0;

	/** Whether nothing on the road is over the crossing, or coming to it too fast to stop short; over a road away from its
	 *  crossings, nothing reaching where they cross a lane until the gap they want after they are over it. */
	bool bTrafficClear = true;

	/** Whether a vehicle with its siren on comes over the crossing within the crowd's SirenLead (Traffic.md, Duties): nobody
	 *  steps onto it then, green or not, whatever answers. */
	bool bSiren = false;

	/** The road is crossed away from its crossings, where there are no lights and nothing stops for them until they are on it. */
	bool bJaywalk = false;

	/** Whether there is room to step off the road at the far side: no more standing at its kerb there, but for those waiting
	 *  to cross back, and coming to it over the road ahead of them, than the walkways there have room for at its edge.
	 *  Without it nobody is let over, whatever answers. */
	bool bRoomOff = true;
};

/** Someone near a player hit by what moves: what hit them, how fast it came at them, and how the crowd grades that by its
 *  speeds -- what is on foot only ever knocks into them. */
struct FDreamCityHitChoice
{
	const FDreamCityPerson* Person = nullptr;
	AActor* PersonActor = nullptr;
	AActor* By = nullptr;
	double Speed = 0.0;
	EDreamCityHit Hit = EDreamCityHit::Stagger;

	/** The speeds the crowd grades by, cm/s: slower than the first only nudges, then stagger, knock down, throw; and whether
	 *  what hit them is on foot, which only ever staggers. */
	double StaggerSpeed = 0.0;
	double KnockDownSpeed = 0.0;
	double ThrowSpeed = 0.0;
	bool bOnFoot = false;
};

/** Someone near a player that something is coming at: what, how soon it passes nearest them, and the way out of its path. */
struct FDreamCityDodgeChoice
{
	const FDreamCityPerson* Person = nullptr;
	AActor* PersonActor = nullptr;
	AActor* From = nullptr;
	double When = 0.0;
	FVector Away = FVector::ZeroVector;

	/** How fast it comes, cm/s; and how near it passes them, beyond its half width and their room, cm. */
	double Speed = 0.0;
	double Passes = 0.0;
};

/** Someone feeling a stimulus (Life.md, Reactions): what it is, how they feel it -- its tier, how strongly, 0 to 1, how far
 *  from its origin, cm -- and what the crowd has them do about it, by that and who they are. Their actor near the players. */
struct FDreamCityReactionChoice
{
	const FDreamCityPerson* Person = nullptr;
	AActor* PersonActor = nullptr;
	const FDreamCityStimulus* Stimulus = nullptr;
	EDreamCityReactionTier Tier = EDreamCityReactionTier::None;
	float Felt = 0.0f;
	double Distance = 0.0;
	EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::None;
};

/**
 * What people decide, answered for the crowd: by a game, or by a behaviour. The crowd asks at the moments it decides -- which
 * way someone goes on at the end of a walkway, whether they step onto a road now, how they take a hit, whether they get out
 * of the way of what comes at them -- and does as it is told; how they walk between, keeping their side and out of each
 * other's way, is the crowd's. The last two are asked of people near the players only, who are actors.
 * FDreamCityCrowdPolicy is the crowd's own.
 */
class DREAMCITYCROWD_API IDreamCityCrowdPolicy
{
public:
	virtual ~IDreamCityCrowdPolicy() = default;

	/** Which of Choice.Ways they go on by, by its index; any other answer turns them back the way they came. Random is the
	 *  crowd's own: what draws from it, and nothing else, keeps the crowd the same for the same seed. */
	virtual int32 ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random) = 0;

	/** Whether they step onto the crossing now: asked each step as they come up to it, until they do. One not let over
	 *  waits at the kerb. */
	virtual bool Cross(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice) = 0;

	/** How they take the hit; unset, they take no notice of it. */
	virtual TOptional<EDreamCityHit> TakeHit(const FDreamCityHitChoice& Choice) = 0;

	/** Whether they run out of its way. */
	virtual bool Dodge(const FDreamCityDodgeChoice& Choice) = 0;

	/** What they do about a stimulus they feel, far off as near; None, they take no notice. By default, as the crowd has it. */
	virtual EDreamCityStimulusReaction ChooseReaction(const FDreamCityReactionChoice& Choice)
	{
		return Choice.Reaction;
	}
};

/** The crowd's own: a way drawn by its weight, over the road when it is clear, a hit taken as graded, out of every way. */
class DREAMCITYCROWD_API FDreamCityCrowdPolicy : public IDreamCityCrowdPolicy
{
public:
	virtual int32 ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random) override;
	virtual bool Cross(const FDreamCityCrowdSim& Crowd, const FDreamCityCrossChoice& Choice) override;
	virtual TOptional<EDreamCityHit> TakeHit(const FDreamCityHitChoice& Choice) override;
	virtual bool Dodge(const FDreamCityDodgeChoice& Choice) override;
};
