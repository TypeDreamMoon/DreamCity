// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStateTreeExtension.h"

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentSchema.h"
#include "DreamCityPersonBehaviour.h"
#include "DreamCityTrainBehaviour.h"
#include "DreamCityVehicleBehaviour.h"

bool UDreamCityStateTreeExtension::AppliesTo(const UStateTreeSchema& Schema) const
{
	return Schema.IsA<UDreamCityAgentSchema>();
}

const UScriptStruct* UDreamCityStateTreeExtension::GetDefaultEventPayload(const UStateTreeSchema& Schema, const FGameplayTag& Tag) const
{
	using namespace DreamCity::Tags;
	const TPair<FGameplayTag, const UScriptStruct*> Questions[] = {
		{ DecideTurn, FDreamCityTurnQuestion::StaticStruct() },
		{ DecideWay, FDreamCityWayQuestion::StaticStruct() },
		{ DecideCross, FDreamCityCrossQuestion::StaticStruct() },
		{ DecideTakeHit, FDreamCityTakeHitQuestion::StaticStruct() },
		{ DecideDodge, FDreamCityDodgeQuestion::StaticStruct() },
		{ DecideReact, FDreamCityReactQuestion::StaticStruct() },
		{ DecideStop, FDreamCityStopQuestion::StaticStruct() },
	};
	for (const TPair<FGameplayTag, const UScriptStruct*>& Question : Questions)
	{
		if (Tag.MatchesTag(Question.Key))
		{
			return Question.Value;
		}
	}
	return Tag.MatchesTag(Event) ? FDreamCityAgentEvent::StaticStruct() : nullptr;
}
