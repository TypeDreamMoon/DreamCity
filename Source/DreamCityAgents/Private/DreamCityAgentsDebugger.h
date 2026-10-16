// Copyright DreamMoon. All Rights Reserved.

#pragma once

#if WITH_GAMEPLAY_DEBUGGER

#include "CoreMinimal.h"
#include "GameplayDebuggerCategory.h"

/**
 * The gameplay debugger's Dream City category: the behaviour of the agent looked at -- a vehicle, a person, a train's car
 * near the players -- its states, the rules they set, the last question it was asked and the last event it heard.
 */
class FDreamCityAgentsDebuggerCategory : public FGameplayDebuggerCategory
{
public:
	FDreamCityAgentsDebuggerCategory();

	static TSharedRef<FGameplayDebuggerCategory> MakeInstance();

	virtual void CollectData(APlayerController* OwnerPC, AActor* DebugActor) override;
};

#endif
