// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAgentSchema.h"

#include "Components/ActorComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "GameFramework/Actor.h"
#include "StateTreeConsiderationBase.h"
#include "StateTreePropertyFunctionBase.h"
#include "Subsystems/WorldSubsystem.h"

namespace DreamCityAgentSchemaPrivate
{
	/** What a behaviour's context data are known by in its bindings: the same for every kind. */
	const FGuid AgentID(0x5DC1A7E1, 0x4B2E4C11, 0x9A3D21F0, 0x7C11A001);
	const FGuid CityID(0x5DC1A7E1, 0x4B2E4C11, 0x9A3D21F0, 0x7C11A002);
	const FGuid ClockID(0x5DC1A7E1, 0x4B2E4C11, 0x9A3D21F0, 0x7C11A003);
	const FGuid ActorID(0x5DC1A7E1, 0x4B2E4C11, 0x9A3D21F0, 0x7C11A004);

	/** The engine's Random condition, which draws from FMath's randomness. */
	const TCHAR* const RandomCondition = TEXT("/Script/StateTreeModule.StateTreeRandomCondition");
}

UDreamCityAgentSchema::UDreamCityAgentSchema()
	: ActorClass(AActor::StaticClass())
{
	using namespace DreamCityAgentSchemaPrivate;
	using namespace DreamCity::Behaviour;
	ContextDataDescs.Emplace(AgentName, FDreamCityAgent::StaticStruct(), AgentID);
	ContextDataDescs.Emplace(CityName, UDreamCityData::StaticClass(), CityID);
	ContextDataDescs.Emplace(ClockName, UDreamCityAgentsSubsystem::StaticClass(), ClockID);
	ContextDataDescs.Emplace(ActorName, AActor::StaticClass(), ActorID);
	// Outside a game there is no clock; far off, no actor.
	ContextDataDescs[2].Requirement = EStateTreeExternalDataRequirement::Optional;
	ContextDataDescs[3].Requirement = EStateTreeExternalDataRequirement::Optional;
}

bool UDreamCityAgentSchema::IsStructAllowed(const UScriptStruct* InScriptStruct) const
{
	if (!InScriptStruct || IsBarred(*InScriptStruct) || IsOfOtherKind(*InScriptStruct, Kind))
	{
		return false;
	}
	return InScriptStruct->IsChildOf(FStateTreeConditionCommonBase::StaticStruct())
		|| InScriptStruct->IsChildOf(FStateTreeEvaluatorCommonBase::StaticStruct())
		|| InScriptStruct->IsChildOf(FStateTreeTaskCommonBase::StaticStruct())
		|| InScriptStruct->IsChildOf(FStateTreeConsiderationCommonBase::StaticStruct())
		|| InScriptStruct->IsChildOf(FStateTreePropertyFunctionCommonBase::StaticStruct());
}

bool UDreamCityAgentSchema::IsClassAllowed(const UClass* InClass) const
{
	return IsChildOfBlueprintBase(InClass);
}

bool UDreamCityAgentSchema::IsExternalItemAllowed(const UStruct& InStruct) const
{
	return &InStruct == FDreamCityMind::StaticStruct()
		|| InStruct.IsChildOf(UWorldSubsystem::StaticClass())
		|| InStruct.IsChildOf(UActorComponent::StaticClass());
}

TConstArrayView<FStateTreeExternalDataDesc> UDreamCityAgentSchema::GetContextDataDescs() const
{
	return ContextDataDescs;
}

void UDreamCityAgentSchema::PostLoad()
{
	Super::PostLoad();
	UpdateActorClass();
}

#if WITH_EDITOR
void UDreamCityAgentSchema::PostEditChangeChainProperty(FPropertyChangedChainEvent& Event)
{
	Super::PostEditChangeChainProperty(Event);
	if (Event.Property && Event.Property->GetFName() == GET_MEMBER_NAME_CHECKED(UDreamCityAgentSchema, ActorClass))
	{
		UpdateActorClass();
	}
}
#endif

void UDreamCityAgentSchema::UpdateActorClass()
{
	if (ContextDataDescs.IsValidIndex(3))
	{
		ContextDataDescs[3].Struct = ActorClass.Get() ? ActorClass.Get() : AActor::StaticClass();
	}
}

bool UDreamCityAgentSchema::IsOfOtherKind(const UScriptStruct& Struct, const EDreamCityAgentKind Kind)
{
	const auto IsOf = [&Struct](const UScriptStruct* Task, const UScriptStruct* Condition, const UScriptStruct* Evaluator)
	{
		return Struct.IsChildOf(Task) || Struct.IsChildOf(Condition) || Struct.IsChildOf(Evaluator);
	};
	const bool bVehicle = IsOf(FDreamCityVehicleTaskBase::StaticStruct(), FDreamCityVehicleConditionBase::StaticStruct(), FDreamCityVehicleEvaluatorBase::StaticStruct());
	const bool bPerson = IsOf(FDreamCityPersonTaskBase::StaticStruct(), FDreamCityPersonConditionBase::StaticStruct(), FDreamCityPersonEvaluatorBase::StaticStruct());
	const bool bTrain = IsOf(FDreamCityTrainTaskBase::StaticStruct(), FDreamCityTrainConditionBase::StaticStruct(), FDreamCityTrainEvaluatorBase::StaticStruct());
	switch (Kind)
	{
	case EDreamCityAgentKind::Vehicle:
		return bPerson || bTrain;
	case EDreamCityAgentKind::Person:
		return bVehicle || bTrain;
	default:
		return bVehicle || bPerson;
	}
}

bool UDreamCityAgentSchema::IsBarred(const UScriptStruct& Struct)
{
	static const FTopLevelAssetPath Random(DreamCityAgentSchemaPrivate::RandomCondition);
	for (const UStruct* Each = &Struct; Each; Each = Each->GetSuperStruct())
	{
		if (Each->GetStructPathName() == Random)
		{
			return true;
		}
	}
	return false;
}
