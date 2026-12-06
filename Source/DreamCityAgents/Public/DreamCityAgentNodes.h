// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBehaviour.h"
#include "DreamCityId.h"
#include "GameplayTagContainer.h"
#include "StateTreeConditionBase.h"
#include "StateTreeEvaluatorBase.h"
#include "StateTreeTaskBase.h"
#include "StructUtils/InstancedStruct.h"
#include "DreamCityAgentNodes.generated.h"

class UDreamCityData;

class AActor;
class APawn;
class UDreamCityAgentsSubsystem;

// What a behaviour of any of the city's agents can use: the hour, the round, chance, how near the players it is, what it last
// heard; waiting and telling. Each kind has its own besides (the traffic's, the crowd's, the trains'). What is drawn at random
// is drawn from the agent's own randomness, so the same seed makes the same city.

/** Whether it is between two hours of the day on the city's clock: From up to To, past midnight where To is the smaller. */
USTRUCT()
struct FDreamCityHourInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "24"))
	float From = 7.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "24"))
	float To = 9.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<UDreamCityAgentsSubsystem> Clock;
};

USTRUCT(meta = (DisplayName = "Hour", Category = "Dream City", DreamStateTree = "DreamCity.Hour", DreamStateTreeArgs = "From,To"))
struct DREAMCITYAGENTS_API FDreamCityHourCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHourInstanceData;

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

/** Whether the city's clock holds the hour. */
USTRUCT()
struct FDreamCityClockInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<UDreamCityAgentsSubsystem> Clock;
};

USTRUCT(meta = (DisplayName = "Hour Held", Category = "Dream City", DreamStateTree = "DreamCity.HourHeld"))
struct DREAMCITYAGENTS_API FDreamCityHourHeldCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityClockInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether it rains on the city as hard as Least or harder, as a game's time source says (IDreamCityTimeSource::GetRain): none
 *  where it gives none. */
USTRUCT()
struct FDreamCityRainingInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "1"))
	float Least = 0.1f;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<UDreamCityAgentsSubsystem> Clock;
};

USTRUCT(meta = (DisplayName = "Raining", Category = "Dream City", DreamStateTree = "DreamCity.Raining", DreamStateTreeArgs = "Least"))
struct DREAMCITYAGENTS_API FDreamCityRainingCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityRainingInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether the round the city's clock is in is from Min up to Max, both counted. */
USTRUCT()
struct FDreamCityRoundInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	int32 Min = 0;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	int32 Max = MAX_int32;

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<UDreamCityAgentsSubsystem> Clock;
};

USTRUCT(meta = (DisplayName = "Round", Category = "Dream City", DreamStateTree = "DreamCity.Round", DreamStateTreeArgs = "Min,Max"))
struct DREAMCITYAGENTS_API FDreamCityRoundCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityRoundInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** True P of the times it is asked, drawn from the agent's own randomness, so the same seed makes the same city: what to use
 *  for the engine's Random condition. */
USTRUCT()
struct FDreamCityChanceInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0", ClampMax = "1"))
	float P = 0.5f;
};

USTRUCT(meta = (DisplayName = "Chance", Category = "Dream City", DreamStateTree = "DreamCity.Chance", DreamStateTreeArgs = "P"))
struct DREAMCITYAGENTS_API FDreamCityChanceCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityChanceInstanceData;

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

/** Whether the agent is from Min up to Max of how near the players it is: Near and up for one that is an actor. */
USTRUCT()
struct FDreamCityTierInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityTier Min = EDreamCityTier::Near;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityTier Max = EDreamCityTier::Body;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Tier", Category = "Dream City", DreamStateTree = "DreamCity.Tier", DreamStateTreeArgs = "Min,Max"))
struct DREAMCITYAGENTS_API FDreamCityTierCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTierInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether a player is within Distance of the agent -- where they see from. */
USTRUCT()
struct FDreamCityPlayerWithinInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm", ClampMin = "0"))
	float Distance = 3000.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Player Within", Category = "Dream City", DreamStateTree = "DreamCity.PlayerWithin", DreamStateTreeArgs = "Distance"))
struct DREAMCITYAGENTS_API FDreamCityPlayerWithinCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityPlayerWithinInstanceData;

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

/** Whether a player may see the agent: within Distance and in their view. Nothing in between is looked for. */
USTRUCT(meta = (DisplayName = "Player Sees", Category = "Dream City", DreamStateTree = "DreamCity.PlayerSees", DreamStateTreeArgs = "Distance"))
struct DREAMCITYAGENTS_API FDreamCityPlayerSeesCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityPlayerWithinInstanceData;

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

/** What the lots along the way an agent is on are for, and the district they are in (DreamCity::Agents::WhereIs). */
struct FDreamCityWhere
{
	/** What they are for; none where no lot is along it. */
	FName Use;

	/** H(District, city, name); invalid where no lot is along it. */
	FDreamCityId District;

	/** The walk edge or lane it is on: INDEX_NONE where none is near. */
	int32 Way = INDEX_NONE;
};

namespace DreamCity::Agents
{
	/** How near the way an agent is on it must be to be found on it, cm. */
	inline constexpr double WhereReach = 3000.0;

	/**
	 * Where an agent at Location is, as a behaviour asks: the lots along the way it is on -- a person's the walkway nearest it, a
	 * vehicle's the lane -- within WhereReach, what they are for and their district (FDreamCityPlaces). A train is on no such way.
	 * Game thread.
	 */
	DREAMCITYAGENTS_API FDreamCityWhere WhereIs(const UDreamCityData& City, EDreamCityAgentKind Kind, const FVector& Location);
}

/** Whether the agent is in District, by the lots along the way it is on (DreamCity::Agents::WhereIs). */
USTRUCT()
struct FDreamCityDistrictInstanceData
{
	GENERATED_BODY()

	/** The district's name, as the .dct declares it. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName District;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "District", Category = "Dream City", DreamStateTree = "DreamCity.District", DreamStateTreeArgs = "District"))
struct DREAMCITYAGENTS_API FDreamCityDistrictCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityDistrictInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether the lots along the way the agent is on are for Use -- Shop, Home, Station, whatever the city's zoning says. */
USTRUCT()
struct FDreamCityLotUseInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Use;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Lot Use", Category = "Dream City", DreamStateTree = "DreamCity.LotUse", DreamStateTreeArgs = "Use"))
struct DREAMCITYAGENTS_API FDreamCityLotUseCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityLotUseInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether the agent has stood still Seconds or longer. */
USTRUCT()
struct FDreamCityStandingForInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0"))
	float Seconds = 5.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Standing For", Category = "Dream City", DreamStateTree = "DreamCity.StandingFor", DreamStateTreeArgs = "Seconds"))
struct DREAMCITYAGENTS_API FDreamCityStandingForCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityStandingForInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether the agent is one of Types of its traffic's vehicles, its crowd's people or its trains' lines, by index. */
USTRUCT()
struct FDreamCityTypeInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	TArray<int32> Types;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Type", Category = "Dream City", DreamStateTree = "DreamCity.Type", DreamStateTreeArgs = "Types"))
struct DREAMCITYAGENTS_API FDreamCityTypeCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTypeInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** The city's clock: its time, the hour, the round, whether the hour is held, how fast it runs. */
USTRUCT()
struct FDreamCityClockEvaluatorInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	TObjectPtr<UDreamCityAgentsSubsystem> Clock;

	/** s, since the round began, as the agent's traffic, crowd or trains are at. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float Time = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Output")
	float Hour = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Round = 0;

	UPROPERTY(EditAnywhere, Category = "Output")
	bool bHourHeld = false;

	UPROPERTY(EditAnywhere, Category = "Output")
	float TimeScale = 1.0f;
};

USTRUCT(meta = (DisplayName = "Clock", Category = "Dream City", DreamStateTree = "DreamCity.Clock"))
struct DREAMCITYAGENTS_API FDreamCityClockEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityClockEvaluatorInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** The agent, as it is now. */
USTRUCT()
struct FDreamCitySelfInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Number = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Type = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Output")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Output")
	FVector Forward = FVector::ForwardVector;

	/** cm/s. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float Speed = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Output")
	EDreamCityTier Tier = EDreamCityTier::Far;

	UPROPERTY(EditAnywhere, Category = "Output")
	float Standing = 0.0f;
};

USTRUCT(meta = (DisplayName = "Self", Category = "Dream City", DreamStateTree = "DreamCity.Self"))
struct DREAMCITYAGENTS_API FDreamCitySelfEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCitySelfInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
};

/** The nearest player: their pawn, how far, which way from the agent on the ground, and whether they may see it. */
USTRUCT()
struct FDreamCityNearestPlayerInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	/** How far a player sees, for Sees. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm", ClampMin = "0"))
	float ViewDistance = 20000.0f;

	UPROPERTY(EditAnywhere, Category = "Output")
	TObjectPtr<APawn> Pawn;

	/** cm; the largest float where there is none. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float Distance = TNumericLimits<float>::Max();

	UPROPERTY(EditAnywhere, Category = "Output")
	FVector Direction = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Output")
	bool bSees = false;
};

USTRUCT(meta = (DisplayName = "Nearest Player", Category = "Dream City", DreamStateTree = "DreamCity.NearestPlayer"))
struct DREAMCITYAGENTS_API FDreamCityNearestPlayerEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityNearestPlayerInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** The last event of the city's the agent was sent: what, who by, how fast, when and where. */
USTRUCT()
struct FDreamCityLastEventInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Output")
	FGameplayTag Tag;

	UPROPERTY(EditAnywhere, Category = "Output")
	TObjectPtr<AActor> Other;

	UPROPERTY(EditAnywhere, Category = "Output")
	float Speed = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Output")
	float Time = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Output")
	FVector Location = FVector::ZeroVector;
};

USTRUCT(meta = (DisplayName = "Last Event", Category = "Dream City", DreamStateTree = "DreamCity.LastEvent"))
struct DREAMCITYAGENTS_API FDreamCityLastEventEvaluator : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityLastEventInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Waits Duration, give or take Deviation drawn from the agent's own randomness, then succeeds; or for ever. As far off a
 *  behaviour runs a few times a second, it ends no sooner than its next run there. */
USTRUCT()
struct FDreamCityWaitInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0", EditCondition = "!bForever"))
	float Duration = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "s", ClampMin = "0", EditCondition = "!bForever"))
	float Deviation = 0.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bForever = false;

	float Left = 0.0f;
};

USTRUCT(meta = (DisplayName = "Wait", Category = "Dream City", DreamStateTree = "DreamCity.Wait", DreamStateTreeArgs = "Duration,Deviation"))
struct DREAMCITYAGENTS_API FDreamCityWaitTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityWaitInstanceData;

	FDreamCityWaitTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Tells the city Tag, as the state is entered: where the agent is, its actor where it is one, and Payload. Told once the
 *  behaviour is done running, to whoever listens to the city's agents (UDreamCityAgentsSubsystem::OnEvent). */
USTRUCT()
struct FDreamCityTellInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FGameplayTag Tag;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FInstancedStruct Payload;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Tell", Category = "Dream City", DreamStateTree = "DreamCity.Tell", DreamStateTreeArgs = "Tag,Payload", DreamStateTreeTags = "Instant"))
struct DREAMCITYAGENTS_API FDreamCityTellTask : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTellInstanceData;

	FDreamCityTellTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

namespace DreamCity::Behaviour
{
	/** Fills an event a behaviour tells: Tag, where its agent is, its actor where it is one, and Payload. */
	DREAMCITYAGENTS_API FDreamCityAgentEvent MakeEvent(const FStateTreeExecutionContext& Context, const FDreamCityAgent& Agent, FGameplayTag Tag, FInstancedStruct Payload = FInstancedStruct());
}
