// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPersonDay.h"

#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "StateTreeExecutionContext.h"

namespace DreamCityPersonDayPrivate
{
	/** The crowd an agent is of. */
	const UDreamCityCrowdComponent* CrowdOf(const FDreamCityAgent& Agent)
	{
		return Agent.Kind == EDreamCityAgentKind::Person ? Cast<UDreamCityCrowdComponent>(Agent.Agents.Get()) : nullptr;
	}
}

bool FDreamCityRoutineCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityCrowdComponent* Crowd = DreamCityPersonDayPrivate::CrowdOf(Data.Agent);
	return (Crowd && !Data.Routine.IsNone() && Crowd->GetRoutine(Data.Agent.Number) == Data.Routine) != bInvert;
}

bool FDreamCityActivityCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityCrowdComponent* Crowd = DreamCityPersonDayPrivate::CrowdOf(Data.Agent);
	return (Crowd && Crowd->GetActivity(Data.Agent.Number) == Data.Activity) != bInvert;
}

bool FDreamCityShopOpenCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityCrowdComponent* Crowd = DreamCityPersonDayPrivate::CrowdOf(Data.Agent);
	return (Crowd && Crowd->AreShopsOpen(Data.Category)) != bInvert;
}
