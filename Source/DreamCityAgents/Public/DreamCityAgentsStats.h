// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Stats/Stats.h"

// What the city's agents cost a frame, and how many there are: stat DreamCity; and, under Unreal Insights, each as a CPU scope.

DECLARE_STATS_GROUP(TEXT("DreamCity"), STATGROUP_DreamCity, STATCAT_Advanced);

DECLARE_CYCLE_STAT_EXTERN(TEXT("Traffic"), STAT_DreamCityTraffic, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Traffic: steps"), STAT_DreamCityTrafficSteps, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Traffic: near the players"), STAT_DreamCityTrafficNear, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Traffic: drawing"), STAT_DreamCityTrafficDraw, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Crowd"), STAT_DreamCityCrowd, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Crowd: steps"), STAT_DreamCityCrowdSteps, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Crowd: near the players"), STAT_DreamCityCrowdNear, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Crowd: drawing"), STAT_DreamCityCrowdDraw, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Trains"), STAT_DreamCityTrains, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Behaviours"), STAT_DreamCityBehaviours, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Trips"), STAT_DreamCityTrips, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Reactions"), STAT_DreamCityReactions, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Interaction"), STAT_DreamCityInteraction, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Interaction: finding points"), STAT_DreamCityInteractionFind, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Interaction: pieces made ready"), STAT_DreamCityInteractionReady, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_CYCLE_STAT_EXTERN(TEXT("Interaction: pieces put back"), STAT_DreamCityInteractionRestore, STATGROUP_DreamCity, DREAMCITYAGENTS_API);

DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Vehicles"), STAT_DreamCityVehicles, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("People"), STAT_DreamCityPeople, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Passengers"), STAT_DreamCityPassengers, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Behaviours running"), STAT_DreamCityBrains, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Points held"), STAT_DreamCitySpotsHeld, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Pieces changed"), STAT_DreamCityPiecesChanged, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Pieces with a body"), STAT_DreamCityPiecesPromoted, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Doors moving"), STAT_DreamCityDoorsMoving, STATGROUP_DreamCity, DREAMCITYAGENTS_API);
DECLARE_DWORD_COUNTER_STAT_EXTERN(TEXT("Vehicles' lamps written"), STAT_DreamCityLampWrites, STATGROUP_DreamCity, DREAMCITYAGENTS_API);

/** The Visual Logger's category for the city's agents: the ways those near the players go, as they go. */
DREAMCITYAGENTS_API DECLARE_LOG_CATEGORY_EXTERN(LogDreamCityAgents, Log, All);

/** A scope that counts towards a stat of the group and shows under Unreal Insights by the same name. */
#define DREAMCITY_SCOPE(Stat) \
	SCOPE_CYCLE_COUNTER(Stat); \
	TRACE_CPUPROFILER_EVENT_SCOPE(Stat)
