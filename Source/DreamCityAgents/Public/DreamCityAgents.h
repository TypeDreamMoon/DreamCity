// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SharedPointer.h"
#include "UObject/WeakObjectPtrTemplates.h"

class FDreamCityCrossings;
class FDreamCityLaneGraph;
class FDreamCityPlaces;
class AActor;
class FDreamCityWalkGraph;
class UDreamCityData;
class UStaticMesh;
class UWorld;

// What the city's traffic and its people share at run time. Agents move a fixed step at a time, so the same city, seed and
// players give the same streets every time; what each agent is -- a line of numbers, an instance, an actor, a body in the
// physics scene -- follows from how near it is to the players, the way open-world games keep a few things real around the
// player and many more cheap further off.

/**
 * Time cut into equal steps. Each frame's time is added and as many whole steps as it makes are taken, the rest kept for the
 * next; Alpha is how far into the next step the frame is, for drawing between steps. A frame that would take more than
 * MaxSteps takes MaxSteps and drops the rest: a slow frame slows the city instead of making the next slower still.
 */
struct DREAMCITYAGENTS_API FDreamCityFixedStep
{
	/** Seconds a step. */
	double Step = 1.0 / 30.0;

	int32 MaxSteps = 4;

	/** Time not yet stepped, seconds. */
	double Pending = 0;

	/** Steps taken since the start. */
	int64 Taken = 0;

	/** Adds a frame's time; how many steps to take now. */
	int32 Advance(double DeltaSeconds);

	/** How far into the next step the time not yet stepped reaches, from 0 to 1. */
	double Alpha() const;
};

/**
 * Where the agents step every step (Agents.md, Active areas): a game's sweep closing in, Radius about Center on the ground. Out
 * of every such area set, each steps once every OutsideEvery steps, as far as as many steps take it -- the people, the vehicles,
 * by turns, never all on the same step.
 */
struct FDreamCityActiveArea
{
	FVector Center = FVector::ZeroVector;
	double Radius = 0.0;
	int32 OutsideEvery = 4;
};

/** Where a player sees from: the camera, the way it looks and half its field of view. */
struct FDreamCityViewer
{
	FVector Location = FVector::ZeroVector;
	FVector Forward = FVector::ForwardVector;

	/** Radians, across; 0 sees nothing. */
	double HalfFieldOfView = 0;
};

/**
 * One tier an agent can be at, above the lowest: it rises to it within Enter of the nearest viewer and falls from it beyond
 * Leave, no less than Enter, so one on the edge does not flicker between two. At most Budget agents hold it, the nearest.
 */
struct FDreamCityTierRule
{
	double Enter = 0;
	double Leave = 0;
	int32 Budget = MAX_int32;
};

/**
 * Something that moves among the agents and is none of theirs to move: a vehicle near the players, a player. What people
 * keep out of the way of, and are knocked down by.
 */
struct FDreamCityMover
{
	TWeakObjectPtr<AActor> Actor;

	/** Its middle, on the ground, facing the way it faces; and half its length, width and height, cm. */
	FTransform Ground;
	FVector HalfSize = FVector::ZeroVector;

	/** cm/s. */
	FVector Velocity = FVector::ZeroVector;
};

/**
 * Something that stands in the way where it should not -- a piece of a city knocked over onto a road or a walk -- as a box:
 * its middle and the way it is turned, and half its size, cm; and, where it has one, the mesh it is drawn with and where, to
 * read what of it takes the ground under a height (DreamCity::Agents::BlockedGround). What vehicles stop short of and
 * people step round.
 */
struct FDreamCityBlocker
{
	FTransform Where;
	FVector HalfSize = FVector::ZeroVector;
	TWeakObjectPtr<const UStaticMesh> Mesh;
	FTransform MeshWhere;
};

/** A point on the ground a blocker takes, and how far round it it reaches, cm. */
struct FDreamCityBlockedGround
{
	FVector At = FVector::ZeroVector;
	double Radius = 0.0;
};

/**
 * Where a blocker lies on the ground, seen from above, however it is turned -- a lamp knocked over lies along what was its
 * height: its middle, the way it is longest across the ground, half as long that way and half as wide across it, cm, and
 * the height of the lowest it reaches.
 */
struct FDreamCityBlockerFootprint
{
	FVector Middle = FVector::ZeroVector;
	FVector Along = FVector::ForwardVector;
	double HalfLong = 0.0;
	double HalfWide = 0.0;
	double FootZ = 0.0;
};

/** A city's graphs for agents to move along, as its asset is at one revision. */
struct FDreamCityAgentGraphs
{
	TSharedPtr<const FDreamCityLaneGraph> Lanes;
	TSharedPtr<const FDreamCityWalkGraph> Walks;
	TSharedPtr<const FDreamCityCrossings> Crossings;

	/** The places people and vehicles go to, where they are reached on foot and by road. */
	TSharedPtr<const FDreamCityPlaces> Places;

	bool IsValid() const
	{
		return Lanes.IsValid() && Walks.IsValid() && Crossings.IsValid() && Places.IsValid();
	}
};

namespace DreamCity::Agents
{
	/**
	 * The graphs of a city's traffic, made the first time they are asked for at its revision and shared after; a new bake
	 * makes them again. Game thread.
	 */
	DREAMCITYAGENTS_API FDreamCityAgentGraphs GraphsOf(const UDreamCityData& City);

	/** The local players' views: each player controller's camera and its field of view. */
	DREAMCITYAGENTS_API TArray<FDreamCityViewer> ViewersOf(const UWorld& World);

	/**
	 * The first and last of Now that differ from Sent -- every one beyond Sent's end differs -- and Sent made Now: what of a
	 * component's instances to send again. False, nothing to send, when none differs.
	 */
	DREAMCITYAGENTS_API bool ChangedRange(TConstArrayView<FTransform> Now, TArray<FTransform>& Sent, int32& OutFirst, int32& OutLast);
	DREAMCITYAGENTS_API bool ChangedRange(TConstArrayView<float> Now, TArray<float>& Sent, int32 PerInstance, int32& OutFirst, int32& OutLast);

	/** How far Point is from the nearest viewer; the largest double when there is none. */
	DREAMCITYAGENTS_API double NearestViewer(const FVector& Point, TConstArrayView<FDreamCityViewer> Viewers);

	/** How many steps an agent at Location steps once in (FDreamCityActiveArea): 1 with none set, or in any; else the fewest of
	 *  the areas' OutsideEvery. */
	DREAMCITYAGENTS_API int32 StepEveryAt(TConstArrayView<FDreamCityActiveArea> Areas, const FVector& Location);

	/** The same of the world's areas, as its agents subsystem has them (UDreamCityAgentsSubsystem::SetActiveArea): 1 in a world
	 *  that has none. For anything of a city's that does something each step to read. */
	DREAMCITYAGENTS_API int32 StepEveryAt(const UWorld& World, const FVector& Location);

	/** Whether two sets of active areas are the same, area by area. */
	inline bool SameAreas(const TConstArrayView<FDreamCityActiveArea> A, const TConstArrayView<FDreamCityActiveArea> B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (A[Index].Center != B[Index].Center || A[Index].Radius != B[Index].Radius || A[Index].OutsideEvery != B[Index].OutsideEvery)
			{
				return false;
			}
		}
		return true;
	}

	/** Whether an agent of Number, stepping once every Every steps, steps on the step Steps: by turns, by its number. */
	inline bool StepsOn(const uint32 Steps, const uint32 Number, const int32 Every)
	{
		return Every <= 1 || (Steps + Number) % uint32(Every) == 0;
	}

	/** Of an agent stepping once every Every steps, Alpha of the way through the step Steps: how far it is drawn from where it
	 *  was to where it is, the steps since it last stepped counted. */
	inline double AlphaOf(const uint32 Steps, const uint32 Number, const int32 Every, const double Alpha)
	{
		return Every <= 1 ? Alpha : (double((Steps + uint32(Every) - 1 + Number) % uint32(Every)) + Alpha) / Every;
	}

	/**
	 * Whether a viewer may see something of Radius at Point: within MaxDistance and inside a viewer's field of view, widened by
	 * the thing's size. Nothing in between is looked for: a thing behind a building is taken as seen.
	 */
	DREAMCITYAGENTS_API bool IsSeen(const FVector& Point, double Radius, TConstArrayView<FDreamCityViewer> Viewers, double MaxDistance);

	/** Where a blocker lies on the ground: the box's three axes as they lie, the longest across the ground the way along. */
	DREAMCITYAGENTS_API FDreamCityBlockerFootprint FootprintOf(const FDreamCityBlocker& Blocker);

	/**
	 * What of a blocker takes the ground under Height over its lowest, as points on it no more than about Step apart, each with
	 * how far round it it reaches, into Out: of its mesh where it can be read (FootprintBelow) -- a lamp standing, its post and
	 * not its arm; knocked over, all of it -- kept within where its box lies (FootprintOf), so that one lying across the
	 * ground at a slant takes no more than it lies on; of one with no mesh, all of where its box lies. Game thread.
	 */
	DREAMCITYAGENTS_API void BlockedGround(const FDreamCityBlocker& Blocker, double Height, double Step, TArray<FDreamCityBlockedGround>& Out);

	/**
	 * The tier of each agent, from its distance to the nearest viewer: Rules[0] is tier 1, the next tier 2, and so on up; tier
	 * 0 is what none of them takes. From the highest down, an agent is at a tier when it is within Enter, or within Leave and
	 * was at that tier or a higher one before (InOutTiers holds what each was), and is among the Budget nearest of those. An
	 * agent Forced to a tier is at that tier at least, whatever its distance, and before the others for its budget.
	 * Distances of the largest double are agents that are not there: tier 0. The same every time: ties go to the smaller index.
	 */
	DREAMCITYAGENTS_API void AssignTiers(TConstArrayView<double> Distances, TConstArrayView<FDreamCityTierRule> Rules, TConstArrayView<uint8> Forced, TArray<uint8>& InOutTiers);
}
