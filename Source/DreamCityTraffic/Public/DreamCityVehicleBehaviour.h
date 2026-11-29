// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentSchema.h"
#include "DreamCityBehaviour.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "DreamCityVehicleBehaviour.generated.h"

class FDreamCityRandom;
class UDreamCityTrafficComponent;

// A vehicle's behaviour (DreamCityBehaviour.h): which way it turns at junctions, how it drives, stopping and leaving, and
// what it can read of the road. The traffic's component runs one for every vehicle of a type that has one.

/** A vehicle's behaviour: Vehicle's nodes and those of every kind. */
UCLASS(BlueprintType, EditInlineNew, CollapseCategories, meta = (DisplayName = "Dream City Vehicle", CommonSchema, DreamStateTree = "Vehicle", DreamStateTreeNamespace = "Vehicle;DreamCity"))
class DREAMCITYTRAFFIC_API UDreamCityVehicleSchema : public UDreamCityAgentSchema
{
	GENERATED_BODY()

public:
	UDreamCityVehicleSchema();
};

/** What a light shows, as a behaviour reads it. */
UENUM(BlueprintType)
enum class EDreamCityLight : uint8
{
	/** No light: a junction without, or none ahead. */
	None,
	Green,
	Yellow,
	Red,
};

/** How a vehicle chooses its way through a junction. */
UENUM(BlueprintType)
enum class EDreamCityTurnMode : uint8
{
	/** As the traffic would, each way's chance weighed by the rule's weights. */
	Weighted,
	Straight,
	Left,
	Right,

	/** The way whose lane on ends nearest Target. */
	Toward,

	/** Its behaviour is asked: DreamCity.Decide.Vehicle.Turn. */
	Ask,

	/** The way onto the lane its traffic's sweepers went along longest ago: a street sweeper's round (Traffic.md, Duties). */
	Sweep,

	/** Only onto lanes along District, or within Margin of it -- back towards it where none is: a patrol's beat. */
	Within,

	/** Never onto a road of a lower Rank than Rank, where there is another way: freight on the main roads. */
	MinRank,
};

/**
 * Which way a vehicle goes through the junctions it comes to while its state is active. Straight, Left, Right go that way
 * where they can, as the traffic would where they cannot.
 */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityTurnRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityTurnMode Mode = EDreamCityTurnMode::Weighted;

	/** Weighted: how many times as often as the traffic's own it goes on straight, turns left, right, and back. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float StraightWeight = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float LeftWeight = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float RightWeight = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float UTurnWeight = 1.0f;

	/** Toward: where it heads for. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	FVector Target = FVector::ZeroVector;

	/** Never onto a lane that leads nowhere, where there is another way. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bAvoidDeadEnds = true;

	/** Within: the district, by name, and how far out of it it may go, cm. */
	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName District;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm", ClampMin = "0"))
	float Margin = 20000.0f;

	/** MinRank: the lowest rank of road it goes onto (a road class's Rank). */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	int32 Rank = 2;
};

USTRUCT(meta = (DisplayName = "Turn Rule", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.TurnRule", DreamStateTreeArgs = "Mode,Target"))
struct DREAMCITYTRAFFIC_API FDreamCityTurnRuleTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTurnRule;

	FDreamCityTurnRuleTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** DreamCity.Decide.Vehicle.Turn's payload: the lane coming to the junction, the movements out of it there -- tracks of the
 *  traffic's lane graph -- which way each turns, and how likely the traffic of its own would take each. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityTurnQuestion
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Lane = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<int32> Movements;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<EDreamCityTurn> Turns;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TArray<float> Weights;
};

/** The answer: a movement by its index in the question's, or the first that turns as Turn says. */
USTRUCT(BlueprintType)
struct DREAMCITYTRAFFIC_API FDreamCityTurnAnswer
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	int32 Index = INDEX_NONE;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	EDreamCityTurn Turn = EDreamCityTurn::Straight;
};

/** Answers DreamCity.Decide.Vehicle.Turn: a movement by Index, or, Index below 0, the first that turns as Turn says. */
USTRUCT(meta = (DisplayName = "Answer Turn", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.AnswerTurn", DreamStateTreeArgs = "Turn", DreamStateTreeTags = "Instant"))
struct DREAMCITYTRAFFIC_API FDreamCityAnswerTurnTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityTurnAnswer;

	FDreamCityAnswerTurnTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Whether a vehicle moves over to other lanes. */
UENUM(BlueprintType)
enum class EDreamCityLaneChanges : uint8
{
	/** As the traffic does. */
	AsTraffic,
	Always,
	Never,
};

/** How a vehicle drives while its state is active, over what its traffic says: a hurried driver, a careful one. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityDriveRule : public FDreamCityRule
{
	GENERATED_BODY()

	/** How fast it likes to go, as a share of what it would. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float SpeedFactor = 1.0f;

	/** The time it keeps behind the vehicle ahead, as a share of what it would. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	float HeadwayFactor = 1.0f;

	/** How much it counts what moving over costs the vehicle it pulls in ahead of; below 0, as the traffic does. */
	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMax = "1"))
	float Politeness = -1.0f;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityLaneChanges ChangeLanes = EDreamCityLaneChanges::AsTraffic;
};

USTRUCT(meta = (DisplayName = "Drive", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.Drive", DreamStateTreeArgs = "SpeedFactor,HeadwayFactor"))
struct DREAMCITYTRAFFIC_API FDreamCityDriveTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityDriveRule;

	FDreamCityDriveTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** A vehicle stops where it is, and stays stopped, while its state is active: blocking the road, waiting for someone. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityHoldRule : public FDreamCityRule
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Hold", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.Hold"))
struct DREAMCITYTRAFFIC_API FDreamCityHoldTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHoldRule;

	FDreamCityHoldTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/**
 * A vehicle drives to a place by the shortest way: one of the nearest few of those for Goal -- a lot's use, Home or Office, or
 * a place's tag -- or the way into the lot whose story is Story, chosen as the state is entered; with bPark, it parks in a
 * free spot near it, where there is one and no player is near, and is gone from the road. Done when it comes there; failed
 * where there is no such place within MaxDistance. DreamCity.Event.Vehicle.Arrived is told as it comes.
 */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityDriveToRule : public FDreamCityRule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Goal;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Story;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bPark = false;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "cm", ClampMin = "0"))
	float MaxDistance = 300000.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	/** The place chosen, of the city's places (FDreamCityPlaces); INDEX_NONE before. */
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Place = INDEX_NONE;

	/** The agent's arrivals as the state was entered. */
	uint32 Arrivals = 0;
};

USTRUCT(meta = (DisplayName = "Drive To", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.DriveTo", DreamStateTreeArgs = "Goal,bPark"))
struct DREAMCITYTRAFFIC_API FDreamCityDriveToTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityDriveToRule;

	FDreamCityDriveToTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual EStateTreeRunStatus Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
	TStateTreeExternalDataHandle<UDreamCityTrafficComponent> TrafficHandle;
};

/** A vehicle goes, the first step no player sees it, while its state is active. */
USTRUCT()
struct DREAMCITYTRAFFIC_API FDreamCityLeaveRule : public FDreamCityRule
{
	GENERATED_BODY()
};

USTRUCT(meta = (DisplayName = "Leave", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.Leave"))
struct DREAMCITYTRAFFIC_API FDreamCityLeaveTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityLeaveRule;

	FDreamCityLeaveTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;
	virtual void ExitState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** Sounds the horn, as the state is entered: DreamCity.Event.Vehicle.Honk told, for a sound to play. Near the players. */
USTRUCT()
struct FDreamCityHonkInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Honk", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.Honk", DreamStateTreeTags = "Instant;NeedsActor"))
struct DREAMCITYTRAFFIC_API FDreamCityHonkTask : public FDreamCityVehicleTaskBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityHonkInstanceData;

	FDreamCityHonkTask();

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual EStateTreeRunStatus EnterState(FStateTreeExecutionContext& Context, const FStateTreeTransitionResult& Transition) const override;

	TStateTreeExternalDataHandle<FDreamCityMind> MindHandle;
};

/** What a vehicle's behaviour reads of its road: the lane or movement it is on, its road's rank, the light ahead and how
 *  far the stop line is. */
USTRUCT()
struct FDreamCityRoadInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	/** The track of the traffic's lane graph it is on: a lane, or a movement through a junction. */
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 Track = INDEX_NONE;

	UPROPERTY(EditAnywhere, Category = "Output")
	bool bInJunction = false;

	/** The rank of its road's class: 0 and 1 the smallest. */
	UPROPERTY(EditAnywhere, Category = "Output")
	int32 RoadRank = INDEX_NONE;

	/** The light for the way it goes at the junction ahead. */
	UPROPERTY(EditAnywhere, Category = "Output")
	EDreamCityLight Light = EDreamCityLight::None;

	/** cm to where it stops for the junction ahead; below 0 where there is none. */
	UPROPERTY(EditAnywhere, Category = "Output")
	float ToStopLine = -1.0f;
};

USTRUCT(meta = (DisplayName = "Road", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.Road"))
struct DREAMCITYTRAFFIC_API FDreamCityRoadEvaluator : public FDreamCityVehicleEvaluatorBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityRoadInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual void TreeStart(FStateTreeExecutionContext& Context) const override;
	virtual void Tick(FStateTreeExecutionContext& Context, float DeltaTime) const override;

	TStateTreeExternalDataHandle<UDreamCityTrafficComponent> TrafficHandle;
};

/** Whether the light for the way a vehicle goes at the junction ahead shows Light. */
USTRUCT()
struct FDreamCityLightInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityLight Light = EDreamCityLight::Red;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Light", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.Light", DreamStateTreeArgs = "Light"))
struct DREAMCITYTRAFFIC_API FDreamCityLightCondition : public FDreamCityVehicleConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityLightInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityTrafficComponent> TrafficHandle;
};

/** Whether the rank of the class of a vehicle's road is from Min up to Max: 0 and 1 the smallest roads. */
USTRUCT()
struct FDreamCityRoadRankInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	int32 Min = 0;

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (ClampMin = "0"))
	int32 Max = MAX_int32;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Road Rank", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.RoadRank", DreamStateTreeArgs = "Min,Max"))
struct DREAMCITYTRAFFIC_API FDreamCityRoadRankCondition : public FDreamCityVehicleConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityRoadRankInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool Link(FStateTreeLinker& Linker) override;
	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;

	TStateTreeExternalDataHandle<UDreamCityTrafficComponent> TrafficHandle;
};

/** Whether a vehicle goes faster than Speed. */
USTRUCT()
struct FDreamCitySpeedAboveInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Parameter", meta = (Units = "km/h", ClampMin = "0"))
	float Speed = 30.0f;

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;
};

USTRUCT(meta = (DisplayName = "Speed Above", Category = "Dream City|Vehicle", DreamStateTree = "Vehicle.SpeedAbove", DreamStateTreeArgs = "Speed"))
struct DREAMCITYTRAFFIC_API FDreamCitySpeedAboveCondition : public FDreamCityVehicleConditionBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCitySpeedAboveInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

namespace DreamCity::Traffic
{
	/** Which of Choice's movements a rule takes, by its index; INDEX_NONE where it leaves the choice to the traffic, or asks. */
	DREAMCITYTRAFFIC_API int32 ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random, const FDreamCityTurnRule& Rule);

	/** The question a vehicle's behaviour is asked for Choice. */
	DREAMCITYTRAFFIC_API FDreamCityTurnQuestion MakeQuestion(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice);

	/** Which of Choice's movements an answer takes, by its index; INDEX_NONE where it takes none of them. */
	DREAMCITYTRAFFIC_API int32 TurnOfAnswer(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, const FDreamCityTurnAnswer& Answer);

	/** What a vehicle's behaviour's rules tell it of how to drive. */
	DREAMCITYTRAFFIC_API FDreamCityVehicleOrders OrdersOf(const FDreamCityMind& Mind);

	/** A light as a behaviour reads it. */
	DREAMCITYTRAFFIC_API EDreamCityLight LightOf(EDreamCitySignal Signal);
}
