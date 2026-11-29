// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityVehicleBehaviour.h"

#include "DreamCityAgentNodes.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRandom.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrafficPolicy.h"
#include "DreamCityVehicle.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

namespace DreamCityVehicleBehaviourPrivate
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

	/** Whether a movement leads nowhere: onto a lane that goes on to nothing, and does not leave the city. */
	bool LeadsNowhere(const FDreamCityLaneGraph& Graph, const int32 Movement)
	{
		const TConstArrayView<int32> Onto = Graph.NextOf(Movement);
		return !Onto.IsEmpty() && Graph.NextOf(Onto[0]).IsEmpty() && !Graph.GetTrack(Onto[0]).bLeaves;
	}

	EDreamCityTurn TurnOf(const EDreamCityTurnMode Mode)
	{
		return Mode == EDreamCityTurnMode::Left ? EDreamCityTurn::Left : Mode == EDreamCityTurnMode::Right ? EDreamCityTurn::Right : EDreamCityTurn::Straight;
	}

	/** Of the movements that turn as Turn, one drawn by the traffic's weights; INDEX_NONE where none turns so. */
	int32 OneTurning(const FDreamCityLaneGraph& Graph, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random, const EDreamCityTurn Turn)
	{
		TArray<double, TInlineAllocator<8>> Weights;
		bool bAny = false;
		for (int32 Index = 0; Index < Choice.Movements.Num(); ++Index)
		{
			const bool bTurns = Graph.GetTrack(Choice.Movements[Index]).Turn == Turn;
			Weights.Add(bTurns ? FMath::Max(Choice.Weights[Index], UE_DOUBLE_SMALL_NUMBER) : 0.0);
			bAny |= bTurns;
		}
		return bAny ? Random.Weighted(Weights) : INDEX_NONE;
	}
}

UDreamCityVehicleSchema::UDreamCityVehicleSchema()
{
	Kind = EDreamCityAgentKind::Vehicle;
}

FDreamCityTurnRuleTask::FDreamCityTurnRuleTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCityTurnRuleTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityTurnRuleTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCityTurnRuleTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityAnswerTurnTask::FDreamCityAnswerTurnTask()
{
	bShouldCallTick = false;
}

bool FDreamCityAnswerTurnTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityAnswerTurnTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	if (Mind.Question.GetPtr<FDreamCityTurnQuestion>())
	{
		Mind.Give(Context.GetInstanceData(*this));
	}
	return EStateTreeRunStatus::Succeeded;
}

FDreamCityDriveTask::FDreamCityDriveTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCityDriveTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityDriveTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCityDriveTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityHoldTask::FDreamCityHoldTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCityHoldTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityHoldTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCityHoldTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityDriveToTask::FDreamCityDriveToTask()
{
	bShouldStateChangeOnReselect = false;
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityDriveToTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

EStateTreeRunStatus FDreamCityDriveToTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	FDreamCityRandom Random(Mind.Random.GetUnsignedInt());
	Data.Place = Context.GetExternalData(TrafficHandle).ChoosePlace(Data.Goal, Data.Story, Data.Agent.Location, Random, Data.MaxDistance);
	if (Data.Place == INDEX_NONE)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Arrivals = Mind.Arrivals;
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Mind, Data);
}

EStateTreeRunStatus FDreamCityDriveToTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	return Context.GetExternalData(MindHandle).Arrivals != Context.GetInstanceData(*this).Arrivals ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDreamCityDriveToTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityLeaveTask::FDreamCityLeaveTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCityLeaveTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityLeaveTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCityLeaveTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityHonkTask::FDreamCityHonkTask()
{
	bShouldCallTick = false;
#if WITH_EDITORONLY_DATA
	bConsideredForCompletion = false;
#endif
}

bool FDreamCityHonkTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityHonkTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	Context.GetExternalData(MindHandle).Told.Add(DreamCity::Behaviour::MakeEvent(Context, Data.Agent, DreamCity::Tags::VehicleHonk));
	return EStateTreeRunStatus::Succeeded;
}

bool FDreamCityRoadEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

void FDreamCityRoadEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityRoadEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityTrafficComponent& Traffic = Context.GetExternalData(TrafficHandle);
	const FDreamCityVehicleSim* Sim = Traffic.GetSim();
	const FDreamCityVehicle* Vehicle = Traffic.FindVehicle(Data.Agent.Number);
	if (!Sim || !Vehicle)
	{
		Data.Track = INDEX_NONE;
		Data.bInJunction = false;
		Data.RoadRank = INDEX_NONE;
		Data.Light = EDreamCityLight::None;
		Data.ToStopLine = -1.0f;
		return;
	}
	const FDreamCityTrack& Track = Sim->GetGraph().GetTrack(Vehicle->Place.Track);
	Data.Track = Vehicle->Place.Track;
	Data.bInJunction = !Track.IsLane();
	Data.RoadRank = Traffic.GetRoadRank(Vehicle->Place.Track);
	Data.Light = Vehicle->NextMovement != INDEX_NONE ? DreamCity::Traffic::LightOf(Sim->SignalOf(Vehicle->NextMovement)) : EDreamCityLight::None;
	Data.ToStopLine = Track.IsLane() && Track.StopAt >= 0.0 ? float(FMath::Max(Track.StopAt - Vehicle->Place.Distance, 0.0)) : -1.0f;
}

bool FDreamCityLightCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

bool FDreamCityLightCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityTrafficComponent& Traffic = Context.GetExternalData(TrafficHandle);
	const FDreamCityVehicle* Vehicle = Traffic.FindVehicle(Data.Agent.Number);
	const EDreamCityLight Light = Vehicle && Traffic.GetSim() && Vehicle->NextMovement != INDEX_NONE
		? DreamCity::Traffic::LightOf(Traffic.GetSim()->SignalOf(Vehicle->NextMovement)) : EDreamCityLight::None;
	return (Light == Data.Light) != bInvert;
}

bool FDreamCityRoadRankCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

bool FDreamCityRoadRankCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityTrafficComponent& Traffic = Context.GetExternalData(TrafficHandle);
	const FDreamCityVehicle* Vehicle = Traffic.FindVehicle(Data.Agent.Number);
	const int32 Rank = Vehicle ? Traffic.GetRoadRank(Vehicle->Place.Track) : INDEX_NONE;
	return (Rank != INDEX_NONE && Rank >= Data.Min && Rank <= Data.Max) != bInvert;
}

bool FDreamCitySpeedAboveCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Data.Agent.Speed > Data.Speed / 3.6f * 100.0f) != bInvert;
}

FDreamCitySirenTask::FDreamCitySirenTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCitySirenTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCitySirenTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCitySirenTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityHazardsTask::FDreamCityHazardsTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCityHazardsTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityHazardsTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCityHazardsTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityBeaconTask::FDreamCityBeaconTask()
{
	DreamCityVehicleBehaviourPrivate::MakeRuleTask(*this);
}

bool FDreamCityBeaconTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityBeaconTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

void FDreamCityBeaconTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityStopAtTask::FDreamCityStopAtTask()
{
	bShouldStateChangeOnReselect = false;
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityStopAtTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

EStateTreeRunStatus FDreamCityStopAtTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	FDreamCityRandom Random(Mind.Random.GetUnsignedInt());
	if (!Context.GetExternalData(TrafficHandle).ChooseStoppingPlace(Data, Random))
	{
		return EStateTreeRunStatus::Failed;
	}
	// Sent somewhere, as long as it was sent for; else as told, give or take.
	if (!Data.bCall)
	{
		Data.Drawn = FMath::Max(Data.Dwell + float(Random.Range(-Data.Deviation, Data.Deviation)), 0.0f);
	}
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Mind, Data);
}

EStateTreeRunStatus FDreamCityStopAtTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityTrafficComponent& Traffic = Context.GetExternalData(TrafficHandle);
	const FDreamCityVehicle* Vehicle = Traffic.FindVehicle(Data.Agent.Number);
	// Done once back in its lane from where it was told to stop; its place gone from its way, done all the same.
	const bool bDone = Vehicle && Vehicle->Orders.PullOver.Track == Data.Track && Vehicle->bPullDone && Vehicle->PullStage == EDreamCityPullStage::None;
	return !Vehicle ? EStateTreeRunStatus::Failed : bDone ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDreamCityStopAtTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

bool FDreamCityOnCallCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

bool FDreamCityOnCallCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return Context.GetExternalData(TrafficHandle).HasCall(Data.Agent.Number) != bInvert;
}

bool FDreamCitySweptCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(TrafficHandle);
	return true;
}

bool FDreamCitySweptCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Context.GetExternalData(TrafficHandle).GetSwept(Data.Agent.Number) >= Data.Least) != bInvert;
}

int32 DreamCity::Traffic::ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random, const FDreamCityTurnRule& Rule)
{
	using namespace DreamCityVehicleBehaviourPrivate;
	const FDreamCityLaneGraph& Graph = Traffic.GetGraph();
	if (Choice.Movements.IsEmpty() || Choice.Weights.Num() != Choice.Movements.Num())
	{
		return INDEX_NONE;
	}
	switch (Rule.Mode)
	{
	case EDreamCityTurnMode::Weighted:
	{
		TArray<double, TInlineAllocator<8>> Weights;
		for (int32 Index = 0; Index < Choice.Movements.Num(); ++Index)
		{
			const int32 Movement = Choice.Movements[Index];
			const EDreamCityTurn Turn = Graph.GetTrack(Movement).Turn;
			const double Times = Turn == EDreamCityTurn::Left ? Rule.LeftWeight : Turn == EDreamCityTurn::Right ? Rule.RightWeight
				: Turn == EDreamCityTurn::UTurn ? Rule.UTurnWeight : Rule.StraightWeight;
			Weights.Add(Rule.bAvoidDeadEnds && LeadsNowhere(Graph, Movement) && Choice.Movements.Num() > 1 ? 0.0 : Choice.Weights[Index] * FMath::Max(Times, 0.0));
		}
		return Random.Weighted(Weights);
	}
	case EDreamCityTurnMode::Straight:
	case EDreamCityTurnMode::Left:
	case EDreamCityTurnMode::Right:
		return OneTurning(Graph, Choice, Random, TurnOf(Rule.Mode));
	case EDreamCityTurnMode::Sweep:
	case EDreamCityTurnMode::Within:
	case EDreamCityTurnMode::MinRank:
	{
		// What the traffic knows of its roads chooses these (UDreamCityTrafficComponent::ChooseTurnByRule); without, as it would.
		FDreamCityTurnRule Weighted = Rule;
		Weighted.Mode = EDreamCityTurnMode::Weighted;
		return ChooseTurn(Traffic, Choice, Random, Weighted);
	}
	case EDreamCityTurnMode::Toward:
	{
		// The way whose lane on ends nearest where it heads for: a way through the city by its junctions, taken one at a time.
		int32 Best = INDEX_NONE;
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Choice.Movements.Num(); ++Index)
		{
			const int32 Movement = Choice.Movements[Index];
			if (Rule.bAvoidDeadEnds && LeadsNowhere(Graph, Movement) && Choice.Movements.Num() > 1)
			{
				continue;
			}
			const TConstArrayView<int32> Onto = Graph.NextOf(Movement);
			const FDreamCityTrack& Lane = Graph.GetTrack(Onto.IsEmpty() ? Movement : Onto[0]);
			const double Distance = Lane.Points.IsEmpty() ? TNumericLimits<double>::Max() : FVector::Dist2D(Lane.Points.Last(), Rule.Target);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Best = Index;
			}
		}
		return Best;
	}
	default:
		return INDEX_NONE;
	}
}

FDreamCityTurnQuestion DreamCity::Traffic::MakeQuestion(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice)
{
	FDreamCityTurnQuestion Question;
	Question.Lane = Choice.Lane;
	for (int32 Index = 0; Index < Choice.Movements.Num(); ++Index)
	{
		Question.Movements.Add(Choice.Movements[Index]);
		Question.Turns.Add(Traffic.GetGraph().GetTrack(Choice.Movements[Index]).Turn);
		Question.Weights.Add(Choice.Weights.IsValidIndex(Index) ? float(Choice.Weights[Index]) : 0.0f);
	}
	return Question;
}

int32 DreamCity::Traffic::TurnOfAnswer(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, const FDreamCityTurnAnswer& Answer)
{
	if (Answer.Index >= 0)
	{
		return Choice.Movements.IsValidIndex(Answer.Index) ? Answer.Index : INDEX_NONE;
	}
	return Choice.Movements.IndexOfByPredicate([&](const int32 Movement) { return Traffic.GetGraph().GetTrack(Movement).Turn == Answer.Turn; });
}

FDreamCityVehicleOrders DreamCity::Traffic::OrdersOf(const FDreamCityMind& Mind)
{
	FDreamCityVehicleOrders Orders;
	if (const FDreamCityDriveRule* Drive = Mind.FindRule<FDreamCityDriveRule>())
	{
		Orders.SpeedFactor = FMath::Max(Drive->SpeedFactor, 0.0f);
		Orders.HeadwayFactor = FMath::Max(Drive->HeadwayFactor, 0.0f);
		Orders.Politeness = Drive->Politeness;
		Orders.ChangeLanes = Drive->ChangeLanes == EDreamCityLaneChanges::Always ? 1 : Drive->ChangeLanes == EDreamCityLaneChanges::Never ? -1 : 0;
		Orders.MaxSpeed = FMath::Max(Drive->MaxSpeed, 0.0f) / 3.6 * 100.0;
		Orders.Side = Drive->Side;
		Orders.bKerbLane = Drive->bKerbLane;
	}
	// On duty (Traffic.md, Duties): the way, its lamps, and where it pulls over.
	Orders.bPriority = Mind.FindRule<FDreamCitySirenRule>() != nullptr;
	Orders.bHazards = Mind.FindRule<FDreamCityHazardsRule>() != nullptr;
	Orders.bBeacon = Orders.bPriority || Mind.FindRule<FDreamCityBeaconRule>() != nullptr;
	if (const FDreamCityStopAtRule* Stop = Mind.FindRule<FDreamCityStopAtRule>(); Stop && Stop->Track != INDEX_NONE)
	{
		Orders.PullOver.Track = Stop->Track;
		Orders.PullOver.Distance = Stop->Distance;
		Orders.PullOver.Side = Stop->Side;
		Orders.PullOver.Dwell = Stop->Drawn;
		Orders.PullOver.bHazards = Stop->bHazards;
	}
	Orders.bHold = Mind.FindRule<FDreamCityHoldRule>() != nullptr;
	Orders.bLeave = Mind.FindRule<FDreamCityLeaveRule>() != nullptr;
	return Orders;
}

EDreamCityLight DreamCity::Traffic::LightOf(const EDreamCitySignal Signal)
{
	switch (Signal)
	{
	case EDreamCitySignal::Green:
		return EDreamCityLight::Green;
	case EDreamCitySignal::Yellow:
		return EDreamCityLight::Yellow;
	case EDreamCitySignal::Red:
		return EDreamCityLight::Red;
	default:
		return EDreamCityLight::None;
	}
}
