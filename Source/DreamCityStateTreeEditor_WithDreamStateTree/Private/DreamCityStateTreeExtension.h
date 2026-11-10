// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamStateTreeExtension.h"
#include "DreamCityStateTreeExtension.generated.h"

/**
 * What DreamStateTree text needs to know of a behaviour of the city's agents (Behaviour.md): the payload each question it is
 * asked carries, and each event of the city's, so that `on Cross` reads `Event.bClear` with no payload type written.
 */
UCLASS()
class UDreamCityStateTreeExtension : public UDreamStateTreeExtension
{
	GENERATED_BODY()

public:
	virtual bool AppliesTo(const UStateTreeSchema& Schema) const override;
	virtual const UScriptStruct* GetDefaultEventPayload(const UStateTreeSchema& Schema, const FGameplayTag& Tag) const override;
};
