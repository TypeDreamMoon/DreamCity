// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBehaviour.h"
#include "StateTreeConditionBase.h"
#include "StateTreeEvaluatorBase.h"
#include "StateTreeSchema.h"
#include "StateTreeTaskBase.h"
#include "DreamCityAgentSchema.generated.h"

class AActor;

/**
 * What a behaviour of the city's agents is: a StateTree of one of the kinds, a vehicle's, a person's or a train's
 * (DreamCityBehaviour.h). Every one has the same context -- Agent, the agent as it is (FDreamCityAgent); City, the baked city;
 * Clock, the world's city agents, the clock and its events, none outside a game; Actor, the agent's actor near the players,
 * none far off -- and may use what every StateTree may, and the nodes of its own kind and of every kind, but no node of
 * another kind's, and nothing that draws from randomness of its own: the engine's Random condition draws where the same seed
 * should make the same city (Chance and Wait draw from the agent's own).
 */
UCLASS(Abstract)
class DREAMCITYAGENTS_API UDreamCityAgentSchema : public UStateTreeSchema
{
	GENERATED_BODY()

public:
	UDreamCityAgentSchema();

	/** What an agent's actor is near the players: what a behaviour reads of it, bound as Actor. */
	UPROPERTY(EditAnywhere, Category = "Dream City", meta = (DreamStateTreeContext = "Actor"))
	TSubclassOf<AActor> ActorClass;

	EDreamCityAgentKind GetKind() const
	{
		return Kind;
	}

	virtual bool IsStructAllowed(const UScriptStruct* InScriptStruct) const override;
	virtual bool IsClassAllowed(const UClass* InClass) const override;
	virtual bool IsExternalItemAllowed(const UStruct& InStruct) const override;
	virtual TConstArrayView<FStateTreeExternalDataDesc> GetContextDataDescs() const override;
	virtual void PostLoad() override;

#if WITH_EDITOR
	virtual void PostEditChangeChainProperty(FPropertyChangedChainEvent& Event) override;
#endif

	/** Whether a node is one of another kind of agent's than Kind: a person's task, say, in a vehicle's behaviour. */
	static bool IsOfOtherKind(const UScriptStruct& Struct, EDreamCityAgentKind Kind);

	/** Whether a node draws from randomness of its own, which no behaviour of the city's may: the engine's Random condition. */
	static bool IsBarred(const UScriptStruct& Struct);

protected:
	/** Sets the Actor context to ActorClass. */
	void UpdateActorClass();

	EDreamCityAgentKind Kind = EDreamCityAgentKind::Vehicle;

	UPROPERTY()
	TArray<FStateTreeExternalDataDesc> ContextDataDescs;
};

// The bases of each kind's nodes: what tells a person's node from a vehicle's. The nodes every kind may use derive from the
// engine's common bases straight.

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityVehicleTaskBase : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityVehicleConditionBase : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityVehicleEvaluatorBase : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityPersonTaskBase : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityPersonConditionBase : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityPersonEvaluatorBase : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityTrainTaskBase : public FStateTreeTaskCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityTrainConditionBase : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()
};

USTRUCT(meta = (Hidden))
struct DREAMCITYAGENTS_API FDreamCityTrainEvaluatorBase : public FStateTreeEvaluatorCommonBase
{
	GENERATED_BODY()
};
