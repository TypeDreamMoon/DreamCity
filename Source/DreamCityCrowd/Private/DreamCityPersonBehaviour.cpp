// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPersonBehaviour.h"

#include "Animation/AnimSequenceBase.h"
#include "DreamCityAgentNodes.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRandom.h"
#include "GameFramework/Actor.h"
#include "StateTreeExecutionContext.h"
#include "StateTreeLinker.h"

namespace DreamCityPersonBehaviourPrivate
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

	/** A walk edge's far end from Node. */
	FVector FarEnd(const FDreamCityWalkGraph& Walks, const int32 Edge, const int32 Node)
	{
		return Walks.GetNodes()[Walks.OtherEnd(Edge, Node)];
	}

	/** A hit's grade by its speed, Scale times the crowd's speeds; unset for a nudge. */
	TOptional<EDreamCityHit> Grade(const FDreamCityHitChoice& Choice, const double Scale)
	{
		const double Speed = Choice.Speed / FMath::Max(Scale, 0.01);
		if (Speed < Choice.StaggerSpeed)
		{
			return {};
		}
		if (Choice.bOnFoot)
		{
			return EDreamCityHit::Stagger;
		}
		return Speed < Choice.KnockDownSpeed ? EDreamCityHit::Stagger : Speed < Choice.ThrowSpeed ? EDreamCityHit::KnockDown : EDreamCityHit::Thrown;
	}

	/** What pushes someone reacting: Push, or what last hit them. */
	FVector PushOf(const FDreamCityReactInstanceData& Data, const FDreamCityMind& Mind)
	{
		if (!Data.Push.IsNearlyZero())
		{
			return Data.Push;
		}
		const FDreamCityAgentEvent& Hit = Mind.Heard;
		const AActor* By = Hit.Other.Get();
		if (!By)
		{
			return FVector::ZeroVector;
		}
		const FVector Velocity = By->GetVelocity();
		if (!Velocity.IsNearlyZero())
		{
			return Velocity;
		}
		return (Data.Agent.Location - By->GetActorLocation()).GetSafeNormal2D() * Hit.Speed;
	}
}

UDreamCityPersonSchema::UDreamCityPersonSchema()
{
	Kind = EDreamCityAgentKind::Person;
}

#define DREAMCITY_RULE_TASK(TaskType) \
	TaskType::TaskType() \
	{ \
		DreamCityPersonBehaviourPrivate::MakeRuleTask(*this); \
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

DREAMCITY_RULE_TASK(FDreamCityWayRuleTask)
DREAMCITY_RULE_TASK(FDreamCityCrossRuleTask)
DREAMCITY_RULE_TASK(FDreamCityJaywalkRuleTask)
DREAMCITY_RULE_TASK(FDreamCityHitRuleTask)
DREAMCITY_RULE_TASK(FDreamCityReactRuleTask)
DREAMCITY_RULE_TASK(FDreamCityDodgeRuleTask)
DREAMCITY_RULE_TASK(FDreamCityPaceTask)
DREAMCITY_RULE_TASK(FDreamCityStandTask)
DREAMCITY_RULE_TASK(FDreamCityFollowRoutineTask)

#undef DREAMCITY_RULE_TASK

#define DREAMCITY_ANSWER_TASK(TaskType, QuestionType) \
	TaskType::TaskType() \
	{ \
		bShouldCallTick = false; \
	} \
	bool TaskType::Link(FStateTreeLinker& Linker) \
	{ \
		Linker.LinkExternalData(MindHandle); \
		return true; \
	} \
	EStateTreeRunStatus TaskType::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const \
	{ \
		FDreamCityMind& Mind = Context.GetExternalData(MindHandle); \
		if (Mind.Question.GetPtr<QuestionType>()) \
		{ \
			Mind.Give(Context.GetInstanceData(*this)); \
		} \
		return EStateTreeRunStatus::Succeeded; \
	}

DREAMCITY_ANSWER_TASK(FDreamCityAnswerWayTask, FDreamCityWayQuestion)
DREAMCITY_ANSWER_TASK(FDreamCityAnswerCrossTask, FDreamCityCrossQuestion)
DREAMCITY_ANSWER_TASK(FDreamCityAnswerHitTask, FDreamCityTakeHitQuestion)
DREAMCITY_ANSWER_TASK(FDreamCityAnswerDodgeTask, FDreamCityDodgeQuestion)
DREAMCITY_ANSWER_TASK(FDreamCityAnswerReactTask, FDreamCityReactQuestion)

#undef DREAMCITY_ANSWER_TASK

FDreamCityTurnBackTask::FDreamCityTurnBackTask()
{
	bShouldCallTick = false;
#if WITH_EDITORONLY_DATA
	bConsideredForCompletion = false;
#endif
}

bool FDreamCityTurnBackTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityTurnBackTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	Context.GetExternalData(MindHandle).Order(FConstStructView::Make(FDreamCityTurnBackOrder()));
	return EStateTreeRunStatus::Succeeded;
}

FDreamCityFleeTask::FDreamCityFleeTask()
{
	bShouldStateChangeOnReselect = false;
}

bool FDreamCityFleeTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityFleeTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	if (const AActor* From = Data.FromActor.Get())
	{
		Data.From = From->GetActorLocation();
	}
	FDreamCityAgentEvent Fled = DreamCity::Behaviour::MakeEvent(Context, Data.Agent, DreamCity::Tags::PersonFled);
	Fled.Location = Data.From;
	Fled.Other = Data.FromActor.Get();
	Mind.Told.Add(MoveTemp(Fled));
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Mind, Data);
}

EStateTreeRunStatus FDreamCityFleeTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return FVector::Dist2D(Data.Agent.Location, Data.From) >= Data.Distance ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDreamCityFleeTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityGoToTask::FDreamCityGoToTask()
{
	bShouldStateChangeOnReselect = false;
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityGoToTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

EStateTreeRunStatus FDreamCityGoToTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	FDreamCityRandom Random(Mind.Random.GetUnsignedInt());
	Data.Place = Context.GetExternalData(CrowdHandle).ChoosePlace(Data.Goal, Data.Story, Data.Agent.Location, Random, Data.MaxDistance);
	if (Data.Place == INDEX_NONE)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Arrivals = Mind.Arrivals;
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Mind, Data);
}

EStateTreeRunStatus FDreamCityGoToTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	return Context.GetExternalData(MindHandle).Arrivals != Context.GetInstanceData(*this).Arrivals ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDreamCityGoToTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityUseTask::FDreamCityUseTask()
{
	bShouldStateChangeOnReselect = false;
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityUseTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

EStateTreeRunStatus FDreamCityUseTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	FDreamCityRandom Random(Mind.Random.GetUnsignedInt());
	Data.Place = Context.GetExternalData(CrowdHandle).TakePlace(Data.Goal, Data.Agent.Location, Random, Data.MaxDistance, Data.Agent.Number, Data.Tags);
	if (Data.Place == INDEX_NONE)
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Arrivals = Mind.Arrivals;
	Data.bThere = false;
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Mind, Data);
}

EStateTreeRunStatus FDreamCityUseTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	// Put off a point it held -- someone before them took it, it was knocked over, it ran out -- the state is done with.
	if (!Context.GetExternalData(CrowdHandle).StillHolds(Data.Place, Data.Agent.Number))
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.bThere |= Context.GetExternalData(MindHandle).Arrivals != Data.Arrivals;
	return EStateTreeRunStatus::Running;
}

void FDreamCityUseTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	Context.GetExternalData(CrowdHandle).FreePlace(Data.Place, Data.Agent.Number);
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Data);
}

FDreamCityBoardTask::FDreamCityBoardTask()
{
	bShouldStateChangeOnReselect = false;
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityBoardTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

EStateTreeRunStatus FDreamCityBoardTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	FDreamCityRandom Random(Mind.Random.GetUnsignedInt());
	if (!Context.GetExternalData(CrowdHandle).PlanBoarding(Data, Random))
	{
		return EStateTreeRunStatus::Failed;
	}
	Data.Arrivals = Mind.Arrivals;
	return TDreamCityRuleTask<FInstanceDataType>::Enter(Mind, Data);
}

EStateTreeRunStatus FDreamCityBoardTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	// Until they are handed over: then they are gone, and so is this.
	return EStateTreeRunStatus::Running;
}

void FDreamCityBoardTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	TDreamCityRuleTask<FInstanceDataType>::Exit(Context.GetExternalData(MindHandle), Context.GetInstanceData(*this));
}

FDreamCityReactTask::FDreamCityReactTask()
{
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityReactTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityReactTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	IDreamCityCrowdPerson* Person = Cast<IDreamCityCrowdPerson>(Data.Actor.Get());
	if (!Person)
	{
		// Far off there is no one to react.
		return EStateTreeRunStatus::Failed;
	}
	FDreamCityReaction Reaction;
	Reaction.Step = GetStep();
	Reaction.Velocity = DreamCityPersonBehaviourPrivate::PushOf(Data, Context.GetExternalData(MindHandle));
	Reaction.Duration = Data.Duration;
	Data.bStarted = Person->React(Reaction);
	return Data.bStarted ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Failed;
}

EStateTreeRunStatus FDreamCityReactTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const IDreamCityCrowdPerson* Person = Cast<IDreamCityCrowdPerson>(Data.Actor.Get());
	return Person && Person->IsReacting() ? EStateTreeRunStatus::Running : EStateTreeRunStatus::Succeeded;
}

FDreamCityPlayAnimationTask::FDreamCityPlayAnimationTask()
{
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityPlayAnimationTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

EStateTreeRunStatus FDreamCityPlayAnimationTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	IDreamCityCrowdPerson* Person = Cast<IDreamCityCrowdPerson>(Data.Actor.Get());
	if (!Person || !Data.Animation)
	{
		return EStateTreeRunStatus::Failed;
	}
	Person->SetCrowdAnimation(Data.Animation, Data.bLoop);
	Data.Left = Data.Duration > 0.0f ? Data.Duration : !Data.bLoop ? Data.Animation->GetPlayLength() : 0.0f;
	// Standing for it.
	Data.Standing = Context.GetExternalData(MindHandle).SetRule(FConstStructView::Make(FDreamCityStandRule()));
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDreamCityPlayAnimationTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Left <= 0.0f)
	{
		return EStateTreeRunStatus::Running;
	}
	Data.Left -= DeltaTime;
	return Data.Left <= 0.0f ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDreamCityPlayAnimationTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IDreamCityCrowdPerson* Person = Cast<IDreamCityCrowdPerson>(Data.Actor.Get()))
	{
		Person->SetCrowdAnimation(nullptr, true);
	}
	Context.GetExternalData(MindHandle).TakeRule(Data.Standing);
	Data.Standing = 0;
}

FDreamCityReactionPoseTask::FDreamCityReactionPoseTask()
{
	bShouldCopyBoundPropertiesOnTick = false;
}

bool FDreamCityReactionPoseTask::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

EStateTreeRunStatus FDreamCityReactionPoseTask::EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	IDreamCityCrowdPerson* Person = Cast<IDreamCityCrowdPerson>(Data.Actor.Get());
	if (!Person)
	{
		// Far off, the crowd draws them as they react of its own.
		return EStateTreeRunStatus::Failed;
	}
	UDreamCityCrowdComponent& Crowd = Context.GetExternalData(CrowdHandle);
	FDreamCityMind& Mind = Context.GetExternalData(MindHandle);
	const FName Pose = GetPose();
	if (!Pose.IsNone())
	{
		Person->SetCrowdAnimation(Crowd.ReactionPoseAnimation(Data.Agent.Number, Pose), true);
	}
	// Turned to where what they last heard of began, where they look at it.
	if (Faces() && Mind.Heard.Tag.IsValid())
	{
		Crowd.FaceToward(Data.Agent.Number, Mind.Heard.Location);
	}
	Data.Left = Data.Duration;
	Data.Standing = Mind.SetRule(FConstStructView::Make(FDreamCityStandRule()));
	return EStateTreeRunStatus::Running;
}

EStateTreeRunStatus FDreamCityReactionPoseTask::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (Data.Duration <= 0.0f)
	{
		return EStateTreeRunStatus::Running;
	}
	Data.Left -= DeltaTime;
	return Data.Left <= 0.0f ? EStateTreeRunStatus::Succeeded : EStateTreeRunStatus::Running;
}

void FDreamCityReactionPoseTask::ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	if (IDreamCityCrowdPerson* Person = Cast<IDreamCityCrowdPerson>(Data.Actor.Get()); Person && !GetPose().IsNone())
	{
		Person->SetCrowdAnimation(nullptr, true);
	}
	Context.GetExternalData(CrowdHandle).FaceToward(Data.Agent.Number, TOptional<FVector>());
	Context.GetExternalData(MindHandle).TakeRule(Data.Standing);
	Data.Standing = 0;
}

bool FDreamCityReactionCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

bool FDreamCityReactionCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Context.GetExternalData(CrowdHandle).GetReaction(Data.Agent.Number) == Data.Reaction) != bInvert;
}

bool FDreamCityWalkPlaceCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

bool FDreamCityWalkPlaceCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	return (Context.GetExternalData(CrowdHandle).WalkPlaceOf(Data.Agent.Number) == Data.Place) != bInvert;
}

bool FDreamCityHitGradeCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(MindHandle);
	return true;
}

bool FDreamCityHitGradeCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	const FGameplayTag& Heard = Context.GetExternalData(MindHandle).Heard.Tag;
	const FGameplayTag Grade = Data.Grade == EDreamCityHit::Stagger ? DreamCity::Tags::PersonHitStagger
		: Data.Grade == EDreamCityHit::KnockDown ? DreamCity::Tags::PersonHitKnockDown : DreamCity::Tags::PersonHitThrown;
	return Heard.MatchesTagExact(Grade) != bInvert;
}

bool FDreamCitySpotKindCondition::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

bool FDreamCitySpotKindCondition::TestCondition(FStateTreeExecutionContext& Context) const
{
	const FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityHeldSpot Held;
	const bool bHolds = Context.GetExternalData(CrowdHandle).DescribeHeldSpot(Data.Agent.Number, Held)
		&& (Data.Kind.IsNone() || Held.Kind == Data.Kind) && (!Data.bThere || Held.bThere);
	return bHolds != bInvert;
}

bool FDreamCityHeldSpotEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

void FDreamCityHeldSpotEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityHeldSpotEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	FDreamCityHeldSpot Held;
	Data.bHolds = Context.GetExternalData(CrowdHandle).DescribeHeldSpot(Data.Agent.Number, Held);
	Data.Kind = Held.Kind;
	Data.Location = Held.Location;
	Data.bInUse = Held.bInUse;
	Data.bThere = Held.bThere;
	Data.Tags = MoveTemp(Held.Tags);
}

bool FDreamCityWalkwayEvaluator::Link(FStateTreeLinker& Linker)
{
	Linker.LinkExternalData(CrowdHandle);
	return true;
}

void FDreamCityWalkwayEvaluator::TreeStart(FStateTreeExecutionContext& Context) const
{
	Tick(Context, 0.0f);
}

void FDreamCityWalkwayEvaluator::Tick(FStateTreeExecutionContext& Context, const float DeltaTime) const
{
	FInstanceDataType& Data = Context.GetInstanceData(*this);
	const UDreamCityCrowdComponent& Crowd = Context.GetExternalData(CrowdHandle);
	const FDreamCityPerson* Person = Crowd.FindPerson(Data.Agent.Number);
	Data.Place = Crowd.WalkPlaceOf(Data.Agent.Number);
	if (!Person || !Crowd.GetSim())
	{
		Data.Edge = INDEX_NONE;
		Data.ToEnd = 0.0f;
		return;
	}
	const FDreamCityWalkEdge& Edge = Crowd.GetSim()->GetWalks().GetEdges()[Person->Place.Edge];
	Data.Edge = Person->Place.Edge;
	Data.Kind = Edge.Kind;
	Data.ToEnd = float(Person->Place.bForward ? Edge.Length - Person->Place.Distance : Person->Place.Distance);
}

bool DreamCity::Crowd::ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random, const FDreamCityWayRule& Rule, int32& OutWay)
{
	using namespace DreamCityPersonBehaviourPrivate;
	const FDreamCityWalkGraph& Walks = Crowd.GetWalks();
	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();
	const auto KindOf = [&Edges](const int32 Way) { return Edges[Way].Kind; };
	if (Choice.Ways.IsEmpty() || Choice.Weights.Num() != Choice.Ways.Num())
	{
		return false;
	}
	TArray<double, TInlineAllocator<8>> Weights;
	switch (Rule.Mode)
	{
	case EDreamCityWayMode::Weighted:
	case EDreamCityWayMode::AvoidCrossings:
	case EDreamCityWayMode::StayOnBlock:
		for (int32 Index = 0; Index < Choice.Ways.Num(); ++Index)
		{
			const EDreamCityWalkwayKind Kind = KindOf(Choice.Ways[Index]);
			double Times = 1.0;
			if (Rule.Mode == EDreamCityWayMode::Weighted)
			{
				Times = Kind == EDreamCityWalkwayKind::Crossing ? Rule.CrossingWeight : Kind == EDreamCityWalkwayKind::Corner ? Rule.CornerWeight : Rule.AlongWeight;
			}
			else if (Kind == EDreamCityWalkwayKind::Crossing)
			{
				Times = Rule.Mode == EDreamCityWayMode::AvoidCrossings ? 0.1 : 0.0;
			}
			Weights.Add(Choice.Weights[Index] * FMath::Max(Times, 0.0));
		}
		OutWay = Random.Weighted(Weights);
		// Every way weighed out: back the way they came, but where only the weights the rule gave do it, the crowd's.
		return OutWay != INDEX_NONE || Rule.Mode == EDreamCityWayMode::StayOnBlock;
	case EDreamCityWayMode::Toward:
	{
		double Nearest = TNumericLimits<double>::Max();
		OutWay = INDEX_NONE;
		for (int32 Index = 0; Index < Choice.Ways.Num(); ++Index)
		{
			const double Distance = FVector::Dist2D(FarEnd(Walks, Choice.Ways[Index], Choice.Node), Rule.Target);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				OutWay = Index;
			}
		}
		return OutWay != INDEX_NONE;
	}
	default:
		return false;
	}
}

int32 DreamCity::Crowd::ChooseWayAway(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, const FVector& From)
{
	using namespace DreamCityPersonBehaviourPrivate;
	const FDreamCityWalkGraph& Walks = Crowd.GetWalks();
	// Back where they came from counts as a way.
	double Furthest = Walks.GetNodes().IsValidIndex(Choice.Node) && Walks.GetEdges().IsValidIndex(Choice.Edge)
		? FVector::Dist2D(FarEnd(Walks, Choice.Edge, Choice.Node), From) : -1.0;
	int32 Best = INDEX_NONE;
	for (int32 Index = 0; Index < Choice.Ways.Num(); ++Index)
	{
		const double Distance = FVector::Dist2D(FarEnd(Walks, Choice.Ways[Index], Choice.Node), From);
		if (Distance > Furthest)
		{
			Furthest = Distance;
			Best = Index;
		}
	}
	return Best;
}

bool DreamCity::Crowd::Cross(const FDreamCityCrossChoice& Choice, const FDreamCityCrossRule& Rule, bool& bOutCross)
{
	switch (Rule.When)
	{
	case EDreamCityCrossWhen::Always:
		bOutCross = true;
		return true;
	case EDreamCityCrossWhen::Never:
		bOutCross = false;
		return true;
	case EDreamCityCrossWhen::Clear:
		if (Rule.Margin < 0.0f || !Choice.bLights)
		{
			bOutCross = Choice.bClear;
		}
		else
		{
			bOutCross = Choice.bTrafficClear && Choice.Signal == EDreamCitySignal::Red && Choice.SignalLeft >= Choice.Takes + Rule.Margin;
		}
		return true;
	default:
		return false;
	}
}

bool DreamCity::Crowd::TakeHit(const FDreamCityHitChoice& Choice, const FDreamCityHitRule& Rule, TOptional<EDreamCityHit>& OutHit)
{
	using namespace DreamCityPersonBehaviourPrivate;
	if (Rule.Response == EDreamCityHitResponse::Ask)
	{
		return false;
	}
	if (Rule.Response == EDreamCityHitResponse::Ignore)
	{
		OutHit.Reset();
		return true;
	}
	OutHit = FMath::IsNearlyEqual(Rule.SpeedScale, 1.0f) ? TOptional<EDreamCityHit>(Choice.Hit) : Grade(Choice, Rule.SpeedScale);
	if (OutHit && Rule.Response == EDreamCityHitResponse::AtMostStagger)
	{
		OutHit = EDreamCityHit::Stagger;
	}
	else if (OutHit && Rule.Response == EDreamCityHitResponse::AtMostKnockDown && *OutHit == EDreamCityHit::Thrown)
	{
		OutHit = EDreamCityHit::KnockDown;
	}
	return true;
}

bool DreamCity::Crowd::Dodge(const FDreamCityDodgeChoice& Choice, const FDreamCityDodgeRule& Rule, bool& bOutDodge)
{
	if (Rule.Dodge == EDreamCityDodgeWhen::Ask)
	{
		return false;
	}
	bOutDodge = Rule.Dodge == EDreamCityDodgeWhen::Always && Choice.Speed >= Rule.FromSpeed && (Rule.Clearance < 0.0f || Choice.Passes <= Rule.Clearance);
	return true;
}

FDreamCityWayQuestion DreamCity::Crowd::MakeQuestion(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice)
{
	FDreamCityWayQuestion Question;
	Question.Edge = Choice.Edge;
	Question.Node = Choice.Node;
	for (int32 Index = 0; Index < Choice.Ways.Num(); ++Index)
	{
		Question.Ways.Add(Choice.Ways[Index]);
		Question.Kinds.Add(Crowd.GetWalks().GetEdges()[Choice.Ways[Index]].Kind);
		Question.Weights.Add(Choice.Weights.IsValidIndex(Index) ? float(Choice.Weights[Index]) : 0.0f);
	}
	return Question;
}

FDreamCityCrossQuestion DreamCity::Crowd::MakeQuestion(const FDreamCityCrossChoice& Choice)
{
	FDreamCityCrossQuestion Question;
	Question.Crossing = Choice.Crossing;
	Question.bClear = Choice.bClear;
	Question.bLights = Choice.bLights;
	Question.Light = DreamCity::Traffic::LightOf(Choice.Signal);
	Question.LightLeft = float(Choice.SignalLeft);
	Question.Takes = float(Choice.Takes);
	Question.bTrafficClear = Choice.bTrafficClear;
	Question.bJaywalk = Choice.bJaywalk;
	return Question;
}

FDreamCityTakeHitQuestion DreamCity::Crowd::MakeQuestion(const FDreamCityHitChoice& Choice)
{
	FDreamCityTakeHitQuestion Question;
	Question.By = Choice.By;
	Question.Speed = float(Choice.Speed);
	Question.Graded = Choice.Hit;
	return Question;
}

FDreamCityDodgeQuestion DreamCity::Crowd::MakeQuestion(const FDreamCityDodgeChoice& Choice)
{
	FDreamCityDodgeQuestion Question;
	Question.From = Choice.From;
	Question.When = float(Choice.When);
	Question.Away = Choice.Away;
	Question.Speed = float(Choice.Speed);
	return Question;
}

int32 DreamCity::Crowd::WayOfAnswer(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, const FDreamCityWayAnswer& Answer)
{
	if (Answer.bBack)
	{
		return INDEX_NONE;
	}
	if (Answer.Index >= 0)
	{
		return Choice.Ways.IsValidIndex(Answer.Index) ? Answer.Index : INDEX_NONE;
	}
	return Choice.Ways.IndexOfByPredicate([&](const int32 Way) { return Crowd.GetWalks().GetEdges()[Way].Kind == Answer.Kind; });
}

FDreamCityPersonOrders DreamCity::Crowd::OrdersOf(const FDreamCityMind& Mind)
{
	FDreamCityPersonOrders Orders;
	if (const FDreamCityPaceRule* Pace = Mind.FindRule<FDreamCityPaceRule>())
	{
		Orders.PaceFactor = FMath::Max(Pace->Factor, 0.0f) * (Pace->bRun ? RunFactor : 1.0);
	}
	if (Mind.FindRule<FDreamCityFleeRule>())
	{
		Orders.PaceFactor = FMath::Max(Orders.PaceFactor, RunFactor);
	}
	Orders.bStand = Mind.FindRule<FDreamCityStandRule>() != nullptr;
	if (const FDreamCityJaywalkRule* Jaywalk = Mind.FindRule<FDreamCityJaywalkRule>())
	{
		Orders.JaywalkShare = Jaywalk->Share;
		Orders.JaywalkGap = Jaywalk->Gap;
		Orders.JaywalkMaxLanes = Jaywalk->MaxLanes;
	}
	return Orders;
}

bool DreamCity::Crowd::FleesFrom(const FDreamCityMind& Mind, FVector& OutFrom)
{
	const FDreamCityFleeRule* Flee = Mind.FindRule<FDreamCityFleeRule>();
	if (!Flee)
	{
		return false;
	}
	OutFrom = Flee->From;
	return true;
}
