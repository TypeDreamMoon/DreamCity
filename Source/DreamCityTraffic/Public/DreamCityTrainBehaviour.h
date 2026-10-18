// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentSchema.h"
#include "DreamCityBehaviour.h"
#include "DreamCityTrains.h"
#include "DreamCityTrainBehaviour.generated.h"

class UDreamCityTrainsComponent;

// A train's behaviour (DreamCityBehaviour.h): a train goes by its timetable, and its behaviour says what it does off it --
// stands longer at a station or not at all, is held, slowed or stopped -- and hears it come to stations and leave them. The
// trains' component runs one for every train of a line that has one (FDreamCityTrainRuns).

/** A train's behaviour: Train's nodes and those of every kind. */
UCLASS(BlueprintType, EditInlineNew, CollapseCategories, meta = (DisplayName = "Dream City Train", CommonSchema, DreamStateTree = "Train", DreamStateTreeNamespace = "Train;DreamCity"))
class DREAMCITYTRAFFIC_API UDreamCityTrainSchema : public UDreamCityAgentSchema
{
	GENERATED_BODY()

public:
	UDreamCityTrainSchema();
};

/** What a train does at the stations it comes to. */
UENUM(BlueprintType)
enum class EDreamCityStopMode : uint8
{
	/** It stands, as long as its timetable says and ExtraDwell more. */
	Stop,

	/** It does not stand: it slows to the platform and goes on. */
	Skip,

	/** Its behaviour is asked, at each: DreamCity.Decide.Train.Stop. */
	Ask,
};

/** What a train does at the stations it comes to while its state is active. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityStopRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityStopMode Mode = EDreamCityStopMode::Stop;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0"))
	float ExtraDwell = 0.0f;
};

USTRUCT(meta = (DisplayName = "Stop Rule", Category = "Dream City|Train", DreamStateTree = "Train.StopRule", DreamStateTreeArgs = "Mode,ExtraDwell"))
struct DREAMCITYTRAFFIC_API FDreamCityStopRuleTask : public FDreamCityTrainTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityStopRule;

	FDreamCityStopRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Train.Stop's payload: the station come to, how long the timetable has the train stand there, s, and how
 *  late it is, s. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityStopQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Station = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Dwell = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	float Delay = 0.0f;
};

/** The answer: stand ExtraDwell longer than the timetable says, or not at all. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityStopAnswer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City", meta = (Units = "s", ClampMin = "0"))
	float ExtraDwell = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	bool bSkip = false;
};

USTRUCT(meta = (DisplayName = "Answer Stop", Category = "Dream City|Train", DreamStateTree = "Train.AnswerStop", DreamStateTreeArgs = "ExtraDwell,bSkip", DreamStateTreeTags = "Instant"))
struct DREAMCITYTRAFFIC_API FDreamCityAnswerStopTask : public FDreamCityTrainTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityStopAnswer;

	FDreamCityAnswerStopTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** A train stands at the station it stands at, or at the next it comes to, while its state is active. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityTrainHoldRule : public FDreamCityRule
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Hold", Category = "Dream City|Train", DreamStateTree = "Train.Hold"))
struct DREAMCITYTRAFFIC_API FDreamCityTrainHoldTask : public FDreamCityTrainTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTrainHoldRule;

	FDreamCityTrainHoldTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Between stations a train goes Factor of its timetable's speed while its state is active. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCitySlowOrderRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "1"))
	float Factor = 0.5f;
};

USTRUCT(meta = (DisplayName = "Slow Order", Category = "Dream City|Train", DreamStateTree = "Train.SlowOrder", DreamStateTreeArgs = "Factor"))
struct DREAMCITYTRAFFIC_API FDreamCitySlowOrderTask : public FDreamCityTrainTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCitySlowOrderRule;

	FDreamCitySlowOrderTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** A train stops where it is, as soon as it can, and stands, while its state is active. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityHaltRule : public FDreamCityRule
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Halt", Category = "Dream City|Train", DreamStateTree = "Train.Halt"))
struct DREAMCITYTRAFFIC_API FDreamCityHaltTask : public FDreamCityTrainTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHaltRule;

	FDreamCityHaltTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Whether a train is more than Seconds late. */
USTRUCT()
struct FDreamCityDelayAboveInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s"))
	float Seconds = 60.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Delay Above", Category = "Dream City|Train", DreamStateTree = "Train.DelayAbove", DreamStateTreeArgs = "Seconds"))
struct DREAMCITYTRAFFIC_API FDreamCityDelayAboveCondition : public FDreamCityTrainConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityDelayAboveInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityTrainsComponent> TrainsHandle;
};

/** Whether a train stands at Station, by its index in its line's; at any, below 0. */
USTRUCT()
struct FDreamCityAtStationInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	int32 Station = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "At Station", Category = "Dream City|Train", DreamStateTree = "Train.AtStation", DreamStateTreeArgs = "Station"))
struct DREAMCITYTRAFFIC_API FDreamCityAtStationCondition : public FDreamCityTrainConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityAtStationInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityTrainsComponent> TrainsHandle;
};

/** Where a train is: its line, which of the line's trains it is, the station it stands at -- none between --, how fast it
 *  goes and how far along its line its front is. */
USTRUCT()
struct FDreamCityTrainPlaceInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Line = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Train = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Station = INDEX_NONE;

	/** cm/s. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float Speed = 0.0f;

	/** cm. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float Along = 0.0f;

	/** How late it is, s. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float Delay = 0.0f;
};

USTRUCT(meta = (DisplayName = "Train Place", Category = "Dream City|Train", DreamStateTree = "Train.Place"))
struct DREAMCITYTRAFFIC_API FDreamCityTrainPlaceEvaluator : public FDreamCityTrainEvaluatorBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTrainPlaceInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<UDreamCityTrainsComponent> TrainsHandle;
};

namespace DreamCity::Trains
{
	/** What a train's behaviour's rules tell it, over its timetable. */
	DREAMCITYTRAFFIC_API FDreamCityTrainOrders OrdersOf(const FDreamCityMind& Mind);
}
