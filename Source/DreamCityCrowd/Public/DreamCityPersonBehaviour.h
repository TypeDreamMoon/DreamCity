// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentSchema.h"
#include "DreamCityBehaviour.h"
#include "DreamCityCrowdPerson.h"
#include "DreamCityCrowdPolicy.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleBehaviour.h"
#include "DreamCityPersonBehaviour.generated.h"

class FDreamCityRandom;
class UAnimSequenceBase;
class UDreamCityCrowdComponent;

// A person's behaviour (DreamCityBehaviour.h): which way they go, when they cross, how they take a hit and whether they run
// from what comes at them; how fast they walk, standing, turning back, running from something; and, near the players, how
// they react, step by step. The crowd's component runs one for everyone of a type that has one.

/** A person's behaviour: Person's nodes and those of every kind. */
UCLASS(BlueprintType, EditInlineNew, CollapseCategories, meta = (DisplayName = "Dream City Person", CommonSchema, DreamStateTree = "Person", DreamStateTreeNamespace = "Person;DreamCity"))
class DREAMCITYCROWD_API UDreamCityPersonSchema : public UDreamCityAgentSchema
{
	GENERATED_BODY()

public:
	UDreamCityPersonSchema();
};

/** How someone chooses where to go on at the end of a walkway. */
UENUM(BlueprintType)
enum class EDreamCityWayMode : uint8
{
	/** As the crowd would, each way's chance weighed by the rule's weights. */
	Weighted,

	/** The way whose far end is nearest Target. */
	Toward,

	/** Never over a road, where there is another way; back the way they came where there is none. */
	StayOnBlock,

	/** Over a road a tenth as often as the crowd would. */
	AvoidCrossings,

	/** Their behaviour is asked: DreamCity.Decide.Person.Way. */
	Ask,
};

/** Where someone goes on at the end of each walkway while their state is active. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityWayRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityWayMode Mode = EDreamCityWayMode::Weighted;

	/** Weighted: how many times as often as the crowd's own they go on along the sidewalk, round a corner, over a road. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float AlongWeight = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float CornerWeight = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float CrossingWeight = 1.0f;

	/** Toward: where they head for. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	FVector Target = FVector::ZeroVector;
};

USTRUCT(meta = (DisplayName = "Way Rule", Category = "Dream City|Person", DreamStateTree = "Person.WayRule", DreamStateTreeArgs = "Mode,Target"))
struct DREAMCITYCROWD_API FDreamCityWayRuleTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityWayRule;

	FDreamCityWayRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** When someone steps onto a road. */
UENUM(BlueprintType)
enum class EDreamCityCrossWhen : uint8
{
	/** When it is clear: red for the road with Margin to spare where there are lights, nothing about to come over it. */
	Clear,

	/** As soon as they come to it, whatever comes. */
	Always,

	/** Never: they wait at the kerb. */
	Never,

	/** Their behaviour is asked, each step as they come up to it: DreamCity.Decide.Person.Cross. */
	Ask,
};

/** When someone steps onto the roads they come to while their state is active. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityCrossRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityCrossWhen When = EDreamCityCrossWhen::Clear;

	/** Clear, at lights: how long to spare beyond what crossing takes them, s; below 0, as the crowd has it. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s"))
	float Margin = -1.0f;
};

USTRUCT(meta = (DisplayName = "Cross Rule", Category = "Dream City|Person", DreamStateTree = "Person.CrossRule", DreamStateTreeArgs = "When,Margin"))
struct DREAMCITYCROWD_API FDreamCityCrossRuleTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityCrossRule;

	FDreamCityCrossRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** How someone crosses roads away from their crossings while their state is active: how likely they are to, from each
 *  stretch of sidewalk they come onto; the gap in the traffic they want, s; the most lanes they cross so. Below 0, as the
 *  crowd has it. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityJaywalkRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMax = "1"))
	float Share = -1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s"))
	float Gap = -1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	int32 MaxLanes = -1;
};

USTRUCT(meta = (DisplayName = "Jaywalk Rule", Category = "Dream City|Person", DreamStateTree = "Person.JaywalkRule", DreamStateTreeArgs = "Share,Gap"))
struct DREAMCITYCROWD_API FDreamCityJaywalkRuleTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityJaywalkRule;

	FDreamCityJaywalkRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** How someone takes a hit. */
UENUM(BlueprintType)
enum class EDreamCityHitResponse : uint8
{
	/** As the crowd grades it, by how fast it came at them. */
	AsGraded,

	/** No worse than a stagger; no worse than knocked down. */
	AtMostStagger,
	AtMostKnockDown,

	/** They take no notice. */
	Ignore,

	/** Their behaviour is asked: DreamCity.Decide.Person.TakeHit. */
	Ask,
};

/** How someone near the players takes a hit while their state is active. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityHitRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityHitResponse Response = EDreamCityHitResponse::AsGraded;

	/** How much harder than the crowd's speeds a hit has to be to grade the same: above 1 they take more. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0.01"))
	float SpeedScale = 1.0f;

	/** Whether they react of their own -- stagger, fall, get up -- or stand, held, for the behaviour to have them react step
	 *  by step (Person.Stagger, Fall, Limp, GetUp); held, they go on of their own after a second it does nothing. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bReactOfTheirOwn = true;
};

USTRUCT(meta = (DisplayName = "Hit Rule", Category = "Dream City|Person", DreamStateTree = "Person.HitRule", DreamStateTreeArgs = "Response"))
struct DREAMCITYCROWD_API FDreamCityHitRuleTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHitRule;

	FDreamCityHitRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Whether someone runs from what comes at them. */
UENUM(BlueprintType)
enum class EDreamCityDodgeWhen : uint8
{
	Always,
	Never,

	/** Their behaviour is asked: DreamCity.Decide.Person.Dodge. */
	Ask,
};

/** Whether someone near the players runs from what comes at them while their state is active: from what comes no slower
 *  than FromSpeed, and would pass no further than Clearance beyond its half width and their room. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityDodgeRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityDodgeWhen Dodge = EDreamCityDodgeWhen::Always;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm/s", ClampMin = "0"))
	float FromSpeed = 0.0f;

	/** cm; below 0, as near as the crowd has it. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm"))
	float Clearance = -1.0f;
};

USTRUCT(meta = (DisplayName = "Dodge Rule", Category = "Dream City|Person", DreamStateTree = "Person.DodgeRule", DreamStateTreeArgs = "Dodge"))
struct DREAMCITYCROWD_API FDreamCityDodgeRuleTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityDodgeRule;

	FDreamCityDodgeRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** How someone takes a stimulus they feel (Life.md, Reactions). */
UENUM(BlueprintType)
enum class EDreamCityStimulusResponse : uint8
{
	/** As the crowd decides, by how they feel it and who they are. */
	AsDecided,

	/** As the crowd decides, felt no harder than Most: no more than a look, say, for one who has seen worse. */
	AtMost,

	/** They take no notice. */
	Ignore,

	/** Their behaviour is asked: DreamCity.Decide.Person.React. */
	Ask,
};

/** How someone takes a stimulus they feel while their state is active, far off as near. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityReactRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityStimulusResponse Response = EDreamCityStimulusResponse::AsDecided;

	/** AtMost: as hard as they feel any at most. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityReactionTier Most = EDreamCityReactionTier::Notice;
};

USTRUCT(meta = (DisplayName = "React Rule", Category = "Dream City|Person", DreamStateTree = "Person.ReactRule", DreamStateTreeArgs = "Response"))
struct DREAMCITYCROWD_API FDreamCityReactRuleTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityReactRule;

	FDreamCityReactRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Person.React's payload: the stimulus felt -- its tag, the incident it is of and where that began -- how
 *  they feel it, how far from its origin they are, cm, and what the crowd would have them do. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityReactQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FGameplayTag Stimulus;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Incident = 0;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FVector Origin = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityReactionTier Tier = EDreamCityReactionTier::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Felt = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Distance = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::None;
};

USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityReactAnswer
{
	GENERATED_BODY()

	/** What they do; None, they take no notice. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::Look;
};

USTRUCT(meta = (DisplayName = "Answer React", Category = "Dream City|Person", DreamStateTree = "Person.AnswerReact", DreamStateTreeArgs = "Reaction", DreamStateTreeTags = "Instant"))
struct DREAMCITYCROWD_API FDreamCityAnswerReactTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityReactAnswer;

	FDreamCityAnswerReactTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Person.Way's payload: the walkway walked and the walk node at its end, the ways on from there -- edges of
 *  the crowd's walk graph -- what each is, and how likely the crowd of its own would take each. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityWayQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Edge = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Node = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<int32> Ways;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<EDreamCityWalkwayKind> Kinds;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<float> Weights;
};

/** The answer: back the way they came; or a way by its index in the question's; or, Index below 0, the first of Kind. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityWayAnswer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bBack = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Index = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityWalkwayKind Kind = EDreamCityWalkwayKind::Sidewalk;
};

USTRUCT(meta = (DisplayName = "Answer Way", Category = "Dream City|Person", DreamStateTree = "Person.AnswerWay", DreamStateTreeArgs = "Kind", DreamStateTreeTags = "Instant"))
struct DREAMCITYCROWD_API FDreamCityAnswerWayTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityWayAnswer;

	FDreamCityAnswerWayTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Person.Cross's payload: the crossing ahead; whether the crowd of its own would let them over now; whether
 *  there are lights, what they show the road and for how much longer, s; how long crossing takes them, s; whether nothing
 *  on the road is about to come over it -- away from its crossings, nothing in the gap they want; and whether it is a way
 *  over the road away from its crossings. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityCrossQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Crossing = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bClear = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bLights = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityLight Light = EDreamCityLight::None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float LightLeft = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Takes = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bTrafficClear = true;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bJaywalk = false;
};

USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityCrossAnswer
{
	GENERATED_BODY()

	/** Whether they step onto the road now. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bCross = true;
};

USTRUCT(meta = (DisplayName = "Answer Cross", Category = "Dream City|Person", DreamStateTree = "Person.AnswerCross", DreamStateTreeArgs = "bCross", DreamStateTreeTags = "Instant"))
struct DREAMCITYCROWD_API FDreamCityAnswerCrossTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityCrossAnswer;

	FDreamCityAnswerCrossTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Person.TakeHit's payload: what hit them, how fast it came at them, cm/s, and how the crowd grades that. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityTakeHitQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<AActor> By;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Speed = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityHit Graded = EDreamCityHit::Stagger;
};

USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityTakeHitAnswer
{
	GENERATED_BODY()

	/** How they take it; or no notice at all. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityHit Grade = EDreamCityHit::Stagger;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bIgnore = false;
};

USTRUCT(meta = (DisplayName = "Answer Hit", Category = "Dream City|Person", DreamStateTree = "Person.AnswerHit", DreamStateTreeArgs = "Grade", DreamStateTreeTags = "Instant"))
struct DREAMCITYCROWD_API FDreamCityAnswerHitTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTakeHitAnswer;

	FDreamCityAnswerHitTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Person.Dodge's payload: what comes at them, how soon it passes nearest them, s, the way out of its path,
 *  and how fast it comes, cm/s. */
USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityDodgeQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<AActor> From;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float When = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	FVector Away = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Speed = 0.0f;
};

USTRUCT(BlueprintType)
struct DREAMCITYCROWD_API FDreamCityDodgeAnswer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bDodge = true;
};

USTRUCT(meta = (DisplayName = "Answer Dodge", Category = "Dream City|Person", DreamStateTree = "Person.AnswerDodge", DreamStateTreeArgs = "bDodge", DreamStateTreeTags = "Instant"))
struct DREAMCITYCROWD_API FDreamCityAnswerDodgeTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityDodgeAnswer;

	FDreamCityAnswerDodgeTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** How fast someone walks while their state is active, as a share of their own pace; running, faster still. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityPaceRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float Factor = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bRun = false;
};

USTRUCT(meta = (DisplayName = "Pace", Category = "Dream City|Person", DreamStateTree = "Person.Pace", DreamStateTreeArgs = "Factor,bRun"))
struct DREAMCITYCROWD_API FDreamCityPaceTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityPaceRule;

	FDreamCityPaceTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Someone stands where they are while their state is active. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityStandRule : public FDreamCityRule
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Stand", Category = "Dream City|Person", DreamStateTree = "Person.Stand"))
struct DREAMCITYCROWD_API FDreamCityStandTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityStandRule;

	FDreamCityStandTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Someone goes where their routine has them while their state is active (Life.md, Routines), whatever else of their behaviour
 *  sends them somewhere -- a GoTo of another state's still going, a goal rule: sent as their day has them, now and then looked
 *  at again. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityFollowRoutineRule : public FDreamCityRule
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Follow Routine", Category = "Dream City|Person", DreamStateTree = "Person.FollowRoutine"))
struct DREAMCITYCROWD_API FDreamCityFollowRoutineTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityFollowRoutineRule;

	FDreamCityFollowRoutineTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** What a behaviour has someone do once: turn back. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityTurnBackOrder
{
	GENERATED_BODY()
};

/** Turns someone back the way they came, as the state is entered: on a crossing too. */
USTRUCT(meta = (DisplayName = "Turn Back", Category = "Dream City|Person", DreamStateTree = "Person.TurnBack", DreamStateTreeTags = "Instant"))
struct DREAMCITYCROWD_API FDreamCityTurnBackTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	FDreamCityTurnBackTask();

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Someone runs from From -- FromActor where it is set -- going on by the ways away from it, until Distance from it. As the
 *  state is entered, DreamCity.Event.Person.Fled is told. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityFleeRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FVector From = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	TObjectPtr<AActor> FromActor;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm", ClampMin = "0"))
	float Distance = 3000.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Flee", Category = "Dream City|Person", DreamStateTree = "Person.Flee", DreamStateTreeArgs = "From,Distance"))
struct DREAMCITYCROWD_API FDreamCityFleeTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityFleeRule;

	FDreamCityFleeTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/**
 * Someone goes to a place by the shortest way and stands there: one of the nearest few of those for Goal -- a lot's use,
 * Home or Shop, or a place's tag, seat or stop -- or the way into the lot whose story is Story, chosen as the state is entered;
 * with bEnter, they go in, and are gone from the walkways. Done when they come to it; failed where there is no such place
 * within MaxDistance. DreamCity.Event.Person.Arrived is told as they come.
 */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityGoalRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Goal;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Story;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bEnter = false;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm", ClampMin = "0"))
	float MaxDistance = 100000.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	/** The place chosen, of the city's places (FDreamCityPlaces); INDEX_NONE before. */
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Place = INDEX_NONE;

	/** The agent's arrivals as the state was entered. */
	uint32 Arrivals = 0;
};

USTRUCT(meta = (DisplayName = "Go To", Category = "Dream City|Person", DreamStateTree = "Person.GoTo", DreamStateTreeArgs = "Goal,bEnter"))
struct DREAMCITYCROWD_API FDreamCityGoToTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityGoalRule;

	FDreamCityGoToTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** A place someone takes for themselves while their state is active: of those for Goal -- a place's tag, seat or stop, or a
 *  lot's use -- the nearest within MaxDistance they may have; they go to it and stand there. One that is a point someone uses
 *  -- a seat, a rail leant on -- is held for them in the world's interaction, nobody else's -- a player's, a crowd's -- until the
 *  state is left, the state failing where they are put off it; any other place is everyone's. Gone as soon as they go. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityUseRule : public FDreamCityGoalRule
{
	GENERATED_BODY()

	/** Of the places for Goal, those with every one of these tags too: a seat under a shelter, "sheltered". */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	TArray<FName> Tags;

	/** They have come to it. */
	UPROPERTY(EditAnywhere, Category = "Output")
	bool bThere = false;
};

USTRUCT(meta = (DisplayName = "Use", Category = "Dream City|Person", DreamStateTree = "Person.Use", DreamStateTreeArgs = "Goal"))
struct DREAMCITYCROWD_API FDreamCityUseTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityUseRule;

	FDreamCityUseTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** Someone going by a line while their state is active: Line, a rail line's name or a bus or tram line's -- none for whatever
 *  stops nearest them -- from the nearest way up to one of its stations, or the nearest of its stops, to To, a station or stop
 *  of it by name, or one drawn for them where none is named or it is where they get on. They walk there and are handed to the
 *  trains or the traffic as they come, leaving the crowd; at the other end they are taken back, going on. */
USTRUCT()
struct DREAMCITYCROWD_API FDreamCityBoardRule : public FDreamCityGoalRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Line;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName To;

	/** The line found: a bus or tram line of the traffic's, or a rail line; its index; the station or stop they get on at and
	 *  the one they get off at, by index (FDreamCityTransit::Stations, or FDreamCityLine::Stops). */
	bool bByRoad = false;
	int32 Along = INDEX_NONE;
	int32 From = INDEX_NONE;
	int32 Off = INDEX_NONE;
};

USTRUCT(meta = (DisplayName = "Board", Category = "Dream City|Person", DreamStateTree = "Person.Board", DreamStateTreeArgs = "Line,To"))
struct DREAMCITYCROWD_API FDreamCityBoardTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityBoardRule;

	FDreamCityBoardTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** A step of how someone near the players reacts, as the state is entered; done when it is over. Pushed by Push, cm/s, or,
 *  with none, by what last hit them; for Duration, s, or as long as the person's own. */
USTRUCT()
struct FDreamCityReactInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0"))
	float Duration = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FVector Push = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AActor> Actor;

	bool bStarted = false;
};

/** The reaction steps' base: one step of IDreamCityCrowdPerson::React. */
USTRUCT(meta = (Hidden))
struct DREAMCITYCROWD_API FDreamCityReactTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityReactInstanceData;

	FDreamCityReactTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	/** Which step. */
	virtual EDreamCityReaction GetStep() const
	{
		return EDreamCityReaction::Hold;
	}

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

USTRUCT(meta = (DisplayName = "Stagger", Category = "Dream City|Person", DreamStateTree = "Person.Stagger", DreamStateTreeArgs = "Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityStaggerTask : public FDreamCityReactTask
{
	GENERATED_BODY()

	virtual EDreamCityReaction GetStep() const override
	{
		return EDreamCityReaction::Stagger;
	}
};

USTRUCT(meta = (DisplayName = "Fall", Category = "Dream City|Person", DreamStateTree = "Person.Fall", DreamStateTreeArgs = "Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityFallTask : public FDreamCityReactTask
{
	GENERATED_BODY()

	virtual EDreamCityReaction GetStep() const override
	{
		return EDreamCityReaction::Fall;
	}
};

USTRUCT(meta = (DisplayName = "Limp", Category = "Dream City|Person", DreamStateTree = "Person.Limp", DreamStateTreeArgs = "Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityLimpTask : public FDreamCityReactTask
{
	GENERATED_BODY()

	virtual EDreamCityReaction GetStep() const override
	{
		return EDreamCityReaction::Limp;
	}
};

USTRUCT(meta = (DisplayName = "Get Up", Category = "Dream City|Person", DreamStateTree = "Person.GetUp", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityGetUpTask : public FDreamCityReactTask
{
	GENERATED_BODY()

	virtual EDreamCityReaction GetStep() const override
	{
		return EDreamCityReaction::GetUp;
	}
};

/** Has someone near the players stand and play Animation, looping or not, for Duration -- or, with none, as long as the
 *  state is active, or the animation, where it does not loop. */
USTRUCT()
struct FDreamCityPlayAnimationInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	TObjectPtr<UAnimSequenceBase> Animation;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bLoop = true;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0"))
	float Duration = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AActor> Actor;

	float Left = 0.0f;
	uint32 Standing = 0;
};

USTRUCT(meta = (DisplayName = "Play Animation", Category = "Dream City|Person", DreamStateTree = "Person.PlayAnimation", DreamStateTreeArgs = "Animation,Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityPlayAnimationTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityPlayAnimationInstanceData;

	FDreamCityPlayAnimationTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/**
 * Has someone near the players stand as they would reacting to a stimulus (Life.md, Reactions), for Duration -- or, with
 * none, as long as the state is active: their kind's pose for it played (the crowd's Poses: cower, phone; standing as they
 * stand where it has none), facing what they last heard of -- where a stimulus began -- where they look at it.
 */
USTRUCT()
struct FDreamCityReactionPoseInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0"))
	float Duration = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<AActor> Actor;

	float Left = 0.0f;
	uint32 Standing = 0;
};

/** The reaction poses' base: a pose and whether it faces what they react to. */
USTRUCT(meta = (Hidden))
struct DREAMCITYCROWD_API FDreamCityReactionPoseTask : public FDreamCityPersonTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityReactionPoseInstanceData;

	FDreamCityReactionPoseTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	/** The kind of the crowd's Poses played, none for none; and whether they face what they react to. */
	virtual FName GetPose() const
	{
		return NAME_None;
	}

	virtual bool Faces() const
	{
		return true;
	}

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

USTRUCT(meta = (DisplayName = "Cower", Category = "Dream City|Person", DreamStateTree = "Person.Cower", DreamStateTreeArgs = "Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityCowerTask : public FDreamCityReactionPoseTask
{
	GENERATED_BODY()

	virtual FName GetPose() const override
	{
		return TEXT("cower");
	}

	virtual bool Faces() const override
	{
		return false;
	}
};

/** What someone has their phone up for: calling someone about it, or filming it, turned to it. */
UENUM(BlueprintType)
enum class EDreamCityPhoneUse : uint8
{
	Call,
	Film,
};

USTRUCT(meta = (DisplayName = "Phone", Category = "Dream City|Person", DreamStateTree = "Person.Phone", DreamStateTreeArgs = "Use,Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityPhoneTask : public FDreamCityReactionPoseTask
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityPhoneUse Use = EDreamCityPhoneUse::Call;

	virtual FName GetPose() const override
	{
		return TEXT("phone");
	}

	virtual bool Faces() const override
	{
		return Use == EDreamCityPhoneUse::Film;
	}
};

USTRUCT(meta = (DisplayName = "Look At", Category = "Dream City|Person", DreamStateTree = "Person.LookAt", DreamStateTreeArgs = "Duration", DreamStateTreeTags = "NeedsActor"))
struct DREAMCITYCROWD_API FDreamCityLookAtTask : public FDreamCityReactionPoseTask
{
	GENERATED_BODY()
};

/** Whether someone is reacting to a stimulus as Reaction (Life.md, Reactions): None, not reacting to any. */
USTRUCT()
struct FDreamCityReactionInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityStimulusReaction Reaction = EDreamCityStimulusReaction::Run;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Reaction", Category = "Dream City|Person", DreamStateTree = "Person.Reaction", DreamStateTreeArgs = "Reaction"))
struct DREAMCITYCROWD_API FDreamCityReactionCondition : public FDreamCityPersonConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityReactionInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** Where on the walkways someone is. */
UENUM(BlueprintType)
enum class EDreamCityWalkPlace : uint8
{
	/** Waiting at the kerb to cross. */
	Waiting,

	/** On a crossing, over a road. */
	OnCrossing,

	/** On a sidewalk, or round a corner. */
	OnSidewalk,

	/** Off the walkways: dodging, reacting, going back to them. */
	Off,

	/** Over a road away from its crossings. */
	Jaywalking,
};

/** Whether someone is where Place says. */
USTRUCT()
struct FDreamCityWalkPlaceInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityWalkPlace Place = EDreamCityWalkPlace::Waiting;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Walk Place", Category = "Dream City|Person", DreamStateTree = "Person.WalkPlace", DreamStateTreeArgs = "Place"))
struct DREAMCITYCROWD_API FDreamCityWalkPlaceCondition : public FDreamCityPersonConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityWalkPlaceInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** Whether the last hit someone took was taken as Grade. */
USTRUCT()
struct FDreamCityHitGradeInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityHit Grade = EDreamCityHit::KnockDown;
};

USTRUCT(meta = (DisplayName = "Hit Grade", Category = "Dream City|Person", DreamStateTree = "Person.HitGrade", DreamStateTreeArgs = "Grade"))
struct DREAMCITYCROWD_API FDreamCityHitGradeCondition : public FDreamCityPersonConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHitGradeInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** What someone's behaviour reads of the walkway they are on: the edge, what it is, how far to its end, and whether they wait
 *  at its kerb. */
USTRUCT()
struct FDreamCityWalkwayInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Edge = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Output")
	EDreamCityWalkwayKind Kind = EDreamCityWalkwayKind::Sidewalk;

	UPROPERTY(EditAnywhere, Category = "Output")
	EDreamCityWalkPlace Place = EDreamCityWalkPlace::Off;

	/** cm to the end of the walkway, the way they walk it. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float ToEnd = 0.0f;
};

USTRUCT(meta = (DisplayName = "Walkway", Category = "Dream City|Person", DreamStateTree = "Person.Walkway"))
struct DREAMCITYCROWD_API FDreamCityWalkwayEvaluator : public FDreamCityPersonEvaluatorBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityWalkwayInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** Whether someone holds a point someone uses of Kind -- any where none -- on their way to it or at it; with bThere, only once
 *  they are at it, sat, leant or lying. */
USTRUCT()
struct FDreamCitySpotKindInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Kind;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bThere = false;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Spot Kind", Category = "Dream City|Person", DreamStateTree = "Person.SpotKind", DreamStateTreeArgs = "Kind"))
struct DREAMCITYCROWD_API FDreamCitySpotKindCondition : public FDreamCityPersonConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCitySpotKindInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

/** What someone's behaviour reads of the point someone uses they hold: whether they hold one, its kind, where it is, whether
 *  it is in use by them and they are at it, and its tags. */
USTRUCT()
struct FDreamCityHeldSpotInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Output")
	bool bHolds = false;

	UPROPERTY(EditAnywhere, Category = "Output")
	FName Kind;

	UPROPERTY(EditAnywhere, Category = "Output")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Output")
	bool bInUse = false;

	UPROPERTY(EditAnywhere, Category = "Output")
	bool bThere = false;

	UPROPERTY(EditAnywhere, Category = "Output")
	TArray<FString> Tags;
};

USTRUCT(meta = (DisplayName = "Held Spot", Category = "Dream City|Person", DreamStateTree = "Person.HeldSpot"))
struct DREAMCITYCROWD_API FDreamCityHeldSpotEvaluator : public FDreamCityPersonEvaluatorBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHeldSpotInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<UDreamCityCrowdComponent> CrowdHandle;
};

namespace DreamCity::Crowd
{
	/** How much faster than their pace someone runs. */
	inline constexpr double RunFactor = 2.2;

	/** Which of Choice's ways a rule takes, by its index, or back with any other: false where it leaves the choice to the
	 *  crowd, or asks. */
	DREAMCITYCROWD_API bool ChooseWay(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, FDreamCityRandom& Random, const FDreamCityWayRule& Rule, int32& OutWay);

	/** The way of Choice's whose far end is furthest from From; back where they came from is furthest, when it is. */
	DREAMCITYCROWD_API int32 ChooseWayAway(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, const FVector& From);

	/** Whether a rule lets someone over: false where it asks. */
	DREAMCITYCROWD_API bool Cross(const FDreamCityCrossChoice& Choice, const FDreamCityCrossRule& Rule, bool& bOutCross);

	/** How a rule has someone take a hit, unset for no notice: false where it asks. */
	DREAMCITYCROWD_API bool TakeHit(const FDreamCityHitChoice& Choice, const FDreamCityHitRule& Rule, TOptional<EDreamCityHit>& OutHit);

	/** Whether a rule has someone run: false where it asks. */
	DREAMCITYCROWD_API bool Dodge(const FDreamCityDodgeChoice& Choice, const FDreamCityDodgeRule& Rule, bool& bOutDodge);

	DREAMCITYCROWD_API FDreamCityWayQuestion MakeQuestion(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice);
	DREAMCITYCROWD_API FDreamCityCrossQuestion MakeQuestion(const FDreamCityCrossChoice& Choice);
	DREAMCITYCROWD_API FDreamCityTakeHitQuestion MakeQuestion(const FDreamCityHitChoice& Choice);
	DREAMCITYCROWD_API FDreamCityDodgeQuestion MakeQuestion(const FDreamCityDodgeChoice& Choice);

	/** Which way an answer takes, by its index in the choice; any other for back. */
	DREAMCITYCROWD_API int32 WayOfAnswer(const FDreamCityCrowdSim& Crowd, const FDreamCityWayChoice& Choice, const FDreamCityWayAnswer& Answer);

	/** What someone's behaviour's rules tell them of how to walk; and where they run from, false when they run from nothing. */
	DREAMCITYCROWD_API FDreamCityPersonOrders OrdersOf(const FDreamCityMind& Mind);
	DREAMCITYCROWD_API bool FleesFrom(const FDreamCityMind& Mind, FVector& OutFrom);
}
