// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBehaviour.h"
#include "DreamCityLife.h"
#include "StateTreeConditionBase.h"
#include "DreamCityPersonDay.generated.h"

/**
 * What a person's behaviour asks of their day (Life.md, Routines; Behaviour.md): the routine they keep, what it has them do
 * now, and whether the city's shops of a category are open. Someone's day is the crowd's, where it sends them of its own; a
 * behaviour that sends them somewhere of its own asks these to follow it or not.
 */

/** Whether the person keeps a routine, by its name in the city's life. */
USTRUCT()
struct FDreamCityRoutineInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Routine;
};

USTRUCT(meta = (DisplayName = "Routine", Category = "Dream City|Person", DreamStateTree = "Person.Routine", DreamStateTreeArgs = "Routine"))
struct DREAMCITYCROWD_API FDreamCityRoutineCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityRoutineInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether the person's routine has them at an activity now: at home, on their way, at work, at lunch, ... */
USTRUCT()
struct FDreamCityActivityInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	EDreamCityActivity Activity = EDreamCityActivity::Commute;
};

USTRUCT(meta = (DisplayName = "Activity", Category = "Dream City|Person", DreamStateTree = "Person.Activity", DreamStateTreeArgs = "Activity"))
struct DREAMCITYCROWD_API FDreamCityActivityCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityActivityInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};

/** Whether the city's shops of a category are open now, by its hours for it -- the city's, else the library's. */
USTRUCT()
struct FDreamCityShopOpenInstanceData
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Context")
	FDreamCityAgent Agent;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	FName Category = TEXT("Cafe");
};

USTRUCT(meta = (DisplayName = "Shop Open", Category = "Dream City|Person", DreamStateTree = "Person.ShopOpen", DreamStateTreeArgs = "Category"))
struct DREAMCITYCROWD_API FDreamCityShopOpenCondition : public FStateTreeConditionCommonBase
{
	GENERATED_BODY()

	using FInstanceDataType = FDreamCityShopOpenInstanceData;

	virtual const UStruct* GetInstanceDataType() const override
	{
		return FInstanceDataType::StaticStruct();
	}

	virtual bool TestCondition(FStateTreeExecutionContext& Context) const override;

	UPROPERTY(EditAnywhere, Category = "Parameter")
	bool bInvert = false;
};
