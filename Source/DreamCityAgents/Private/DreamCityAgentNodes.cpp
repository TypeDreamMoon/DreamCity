// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgentNodes.h"

#include "DreamCityAgents.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityPlaces.h"
#include "DreamCityAgentsSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

namespace DreamCityAgentNodesPrivate
{
	/** What a player looking at the agent sees of it, cm across: about a car, about a person among others. */
	constexpr double SeenRadius = 200.0;

	float HourOf(const UDreamCityAgentsSubsystem* Clock, const FDreamCityMind& Mind)
	{
		return float(DreamCity::Behaviour::HourAt(Clock, Mind.Time));
	}
}

FDreamCityAgentEvent DreamCity::Behaviour::MakeEvent(const FStateTreeExecutionContext& Context, const FDreamCityAgent& Agent, const FGameplayTag Tag, FInstancedStruct Payload)
{
	FDreamCityAgentEvent Event;
	Event.Tag = Tag;
	Event.Location = Agent.Location;
	const FStateTreeDataView Actor = Context.GetContextDataByName(ActorName);
	Event.Actor = Actor.IsValid() ? Actor.GetMutablePtr<AActor>() : nullptr;
	Event.Payload = MoveTemp(Payload);
	return Event;
}

bool FDreamCityHourCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

bool FDreamCityHourCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const float Hour = DreamCityAgentNodesPrivate::HourOf(Data.Clock, Context.GetExternalData(MindHandle));
	const bool bWithin = Data.From <= Data.To ? Hour >= Data.From && Hour < Data.To : Hour >= Data.From || Hour < Data.To;
	return bWithin != bInvert;
}

bool FDreamCityHourHeldCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Data.Clock && Data.Clock->IsHourOfDayHeld()) != bInvert;
}

bool FDreamCityRainingCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Data.Clock && Data.Clock->GetRain() >= FMath::Max(Data.Least, UE_KINDA_SMALL_NUMBER)) != bInvert;
}

bool FDreamCityRoundCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const int32 Round = Data.Clock ? Data.Clock->GetRound() : 0;
	return (Round >= Data.Min && Round <= Data.Max) != bInvert;
}

bool FDreamCityChanceCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

bool FDreamCityChanceCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	return (Mind.Random.FRand() < Data.P) != bInvert;
}

bool FDreamCityTierCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Data.Agent.Tier >= Data.Min && Data.Agent.Tier <= Data.Max) != bInvert;
}

bool FDreamCityPlayerWithinCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

bool FDreamCityPlayerWithinCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	return (DreamCity::Agents::NearestViewer(Data.Agent.Location, Mind.Viewers) <= Data.Distance) != bInvert;
}

FDreamCityWhere DreamCity::Agents::WhereIs(const UDreamCityData& City, const EDreamCityAgentKind Kind, const FVector& Location)
{
	FDreamCityWhere Where;
	const FDreamCityAgentGraphs Graphs = GraphsOf(City);
	if (!Graphs.IsValid())
	{
		return Where;
	}
	if (Kind == EDreamCityAgentKind::Person)
	{
		const FDreamCityWalkPoint On = Graphs.Walks->FindNearest(Location, WhereReach);
		if (On.IsValid())
		{
			Where.Way = On.Edge;
			Where.Use = Graphs.Places->UseAlongWalk(On.Edge);
			Where.District = Graphs.Places->DistrictAlongWalk(On.Edge);
		}
	}
	else if (Kind == EDreamCityAgentKind::Vehicle)
	{
		const FDreamCityTrackPoint On = Graphs.Lanes->FindNearest(Location, WhereReach, /*bLanesOnly*/ true);
		if (On.IsValid())
		{
			Where.Way = On.Track;
			Where.Use = Graphs.Places->UseAlongLane(On.Track);
			Where.District = Graphs.Places->DistrictAlongLane(On.Track);
		}
	}
	return Where;
}

namespace DreamCityAgentNodesPrivate
{
	/** The city an agent's behaviour is of. */
	const UDreamCityData* CityOf(const FDreamCityAgent& Agent)
	{
		const IDreamCityBehaviourHost* Host = Cast<IDreamCityBehaviourHost>(Agent.Agents.Get());
		return Host ? Host->GetAgentsCity() : nullptr;
	}
}

bool FDreamCityDistrictCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityData* City = DreamCityAgentNodesPrivate::CityOf(Data.Agent);
	const bool bIn = City && !Data.District.IsNone()
		&& DreamCity::Agents::WhereIs(*City, Data.Agent.Kind, Data.Agent.Location).District == DreamCity::DistrictId(DreamCity::CityId(City->City), Data.District);
	return bIn != bInvert;
}

bool FDreamCityLotUseCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityData* City = DreamCityAgentNodesPrivate::CityOf(Data.Agent);
	const bool bFor = City && !Data.Use.IsNone() && DreamCity::Agents::WhereIs(*City, Data.Agent.Kind, Data.Agent.Location).Use == Data.Use;
	return bFor != bInvert;
}

bool FDreamCityPlayerSeesCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

bool FDreamCityPlayerSeesCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	return DreamCity::Agents::IsSeen(Data.Agent.Location, DreamCityAgentNodesPrivate::SeenRadius, Mind.Viewers, Data.Distance) != bInvert;
}

bool FDreamCityStandingForCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Data.Agent.Standing >= Data.Seconds) != bInvert;
}

bool FDreamCityTypeCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Data.Types.Contains(Data.Agent.Type) != bInvert;
}

bool FDreamCityClockEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

void FDreamCityClockEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityClockEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	Data.Time = float(Mind.Time);
	Data.Hour = DreamCityAgentNodesPrivate::HourOf(Data.Clock, Mind);
	Data.Round = Data.Clock ? Data.Clock->GetRound() : 0;
	Data.bHourHeld = Data.Clock && Data.Clock->IsHourOfDayHeld();
	Data.TimeScale = Data.Clock ? Data.Clock->GetTimeScale() : 1.0f;
}

void FDreamCitySelfEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCitySelfEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Data.Number = Data.Agent.Number;
	Data.Type = Data.Agent.Type;
	Data.Location = Data.Agent.Location;
	Data.Forward = Data.Agent.Forward;
	Data.Speed = Data.Agent.Speed;
	Data.Tier = Data.Agent.Tier;
	Data.Standing = Data.Agent.Standing;
}

bool FDreamCityNearestPlayerEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

void FDreamCityNearestPlayerEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityNearestPlayerEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	Data.Pawn = nullptr;
	Data.Distance = TNumericLimits<float>::Max();
	Data.Direction = FVector::ZeroVector;
	if (const UWorld* World = Context.GetWorld())
	{
		for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* Controller = It->Get();
			APawn* Pawn = Controller && Controller->IsLocalController() ? Controller->GetPawn() : nullptr;
			if (!Pawn)
			{
				continue;
			}
			const FVector Towards = Pawn->GetActorLocation() - Data.Agent.Location;
			if (Towards.Size() < Data.Distance)
			{
				Data.Pawn = Pawn;
				Data.Distance = float(Towards.Size());
				Data.Direction = Towards.GetSafeNormal2D();
			}
		}
	}
	Data.bSees = DreamCity::Agents::IsSeen(Data.Agent.Location, DreamCityAgentNodesPrivate::SeenRadius, Mind.Viewers, Data.ViewDistance);
}

bool FDreamCityLastEventEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

void FDreamCityLastEventEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const FDreamCityAgentEvent& Heard = Context.GetExternalData(MindHandle).Heard;
	Data.Tag = Heard.Tag;
	Data.Other = Heard.Other.Get();
	Data.Speed = Heard.Speed;
	Data.Time = float(Heard.Time);
	Data.Location = Heard.Location;
}

FDreamCityWaitTask::FDreamCityWaitTask()
{
	bShouldCopyBoundPropertiesOnTick = false;
	bShouldCopyBoundPropertiesOnExitState = false;
}

bool FDreamCityWaitTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityWaitTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (!Data.bForever)
	{
		FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
		Data.Left = FMath::Max(Data.Duration + (Data.Deviation > 0.0f ? Mind.Random.FRandRange(-Data.Deviation, Data.Deviation) : 0.0f), 0.0f);
	}
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDreamCityWaitTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.bForever)
	{
		return EStateTreeRunStatus::Running;
	}
	Data.Left -= DeltaTime;
	return Data.Left <= 0.0f ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

FDreamCityTellTask::FDreamCityTellTask()
{
	bShouldCallTick = false;
#if WITH_EDITORONLY_DATA
	// Telling is done at once; what the state is for goes on.
	bConsideredForCompletion = false;
#endif
}

bool FDreamCityTellTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityTellTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Tag.IsValid())
	{
		Context.GetExternalData(MindHandle).Told.Add(DreamCity::Behaviour::MakeEvent(Context, Data.Agent, Data.Tag, Data.Payload));
	}
	return EStateTreeRunStatus::Succeeded;
}
