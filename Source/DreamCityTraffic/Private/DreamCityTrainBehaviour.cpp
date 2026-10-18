// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrainBehaviour.h"

#include "DreamCityTrains.h"
#include "DreamCityTrainsComponent.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

namespace DreamCityTrainBehaviourPrivate
{
	/** What every task that sets a rule is: no tick, no say in whether its state is done. */
	void MakeRuleTask(FStateTreeTaskBase& Task)
	{
		Task.bShouldCallTick = false;
		Task.bShouldStateChangeOnReselect = false;
		Task.bShouldCopyBoundPropertiesOnTick = false;
		Task.bShouldCopyBoundPropertiesOnExitState = false;
#if WITH_EDITORONLY_DATA
		Task.bConsideredForCompletion = false;
#endif
	}
}

#define DREAMCITY_TRAIN_RULE_TASK(TaskType) \
	TaskType::TaskType() \
	{ \
		DreamCityTrainBehaviourPrivate::MakeRuleTask(*this); \
	} \
	bool TaskType::Link(FStateTreeLinker& Linker) \
	{ \
		Linker.LinkExternalData(MindHandle); \
		return true; \
	} \
	EStateTreeRunStatus TaskType::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const \
	{ \
		return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this)); \
	} \
	void TaskType::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const \
	{ \
		TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this)); \
	}

DREAMCITY_TRAIN_RULE_TASK(FDreamCityStopRuleTask)
DREAMCITY_TRAIN_RULE_TASK(FDreamCityTrainHoldTask)
DREAMCITY_TRAIN_RULE_TASK(FDreamCitySlowOrderTask)
DREAMCITY_TRAIN_RULE_TASK(FDreamCityHaltTask)

#undef DREAMCITY_TRAIN_RULE_TASK

FDreamCityAnswerStopTask::FDreamCityAnswerStopTask()
{
	bShouldCallTick = false;
}

bool FDreamCityAnswerStopTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityAnswerStopTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	if (Mind.Question.GetPtr<FDreamCityStopQuestion>())
	{
		Mind.Give(Context.GetInstanceData(*this));
	}
	return EStateTreeRunStatus::Succeeded;
}

bool FDreamCityDelayAboveCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrainsHandle);
	return true;
}

bool FDreamCityDelayAboveCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Context.GetExternalData(TrainsHandle).GetDelay(Data.Agent.Number) > Data.Seconds) != bInvert;
}

FDreamCityTrainOrders DreamCity::Trains::OrdersOf(const FDreamCityMind& Mind)
{
	FDreamCityTrainOrders Orders;
	Orders.bHold = Mind.FindRule<FDreamCityTrainHoldRule>() != nullptr;
	Orders.bHalt = Mind.FindRule<FDreamCityHaltRule>() != nullptr;
	if (const FDreamCitySlowOrderRule* Slow = Mind.FindRule<FDreamCitySlowOrderRule>())
	{
		Orders.SlowFactor = FMath::Clamp(Slow->Factor, 0.0f, 1.0f);
	}
	return Orders;
}

UDreamCityTrainSchema::UDreamCityTrainSchema()
{
	Kind = EDreamCityAgentKind::Train;
	ActorClass = ADreamCityTrainCar::StaticClass();
	UpdateActorClass();
}

bool FDreamCityAtStationCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrainsHandle);
	return true;
}

bool FDreamCityAtStationCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityTrainPlace Place;
	int32 Line = INDEX_NONE;
	int32 Train = INDEX_NONE;
	const bool bAt = Context.GetExternalData(TrainsHandle).PlaceOfTrain(Data.Agent.Number, Place, Line, Train)
		&& Place.Station != INDEX_NONE && (Data.Station < 0 || Place.Station == Data.Station);
	return bAt != bInvert;
}

bool FDreamCityTrainPlaceEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrainsHandle);
	return true;
}

void FDreamCityTrainPlaceEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityTrainPlaceEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityTrainPlace Place;
	if (!Context.GetExternalData(TrainsHandle).PlaceOfTrain(Data.Agent.Number, Place, Data.Line, Data.Train))
	{
		Data.Line = INDEX_NONE;
		Data.Train = INDEX_NONE;
		Data.Station = INDEX_NONE;
		Data.Speed = 0.0f;
		Data.Along = 0.0f;
		Data.Delay = 0.0f;
		return;
	}
	Data.Station = Place.Station;
	Data.Speed = float(Place.Speed);
	Data.Along = float(Place.Along);
	Data.Delay = float(Context.GetExternalData(TrainsHandle).GetDelay(Data.Agent.Number));
}
