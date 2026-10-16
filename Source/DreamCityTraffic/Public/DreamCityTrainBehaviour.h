// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentSchema.h"
#include "DreamCityBehaviour.h"
#include "DreamCityTrainBehaviour.generated.h"

class UDreamCityTrainsComponent;

// A train's behaviour (DreamCityBehaviour.h): where a train is is its timetable's, so a behaviour hears it come to stations
// and leave them, reads where it is, and tells the city what it will. The trains' component runs one for every train of a
// line that has one.

/** A train's behaviour: Train's nodes and those of every kind. */
UCLASS(BlueprintType, EditInlineNew, CollapseCategories, meta = (DisplayName = "Dream City Train", CommonSchema, DreamStateTree = "Train", DreamStateTreeNamespace = "Train;DreamCity"))
class DREAMCITYTRAFFIC_API UDreamCityTrainSchema : public UDreamCityAgentSchema
{
	GENERATED_BODY()

public:
	UDreamCityTrainSchema();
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
