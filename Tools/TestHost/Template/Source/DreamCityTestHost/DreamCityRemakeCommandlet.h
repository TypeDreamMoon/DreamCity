// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityRemakeCommandlet.generated.h"

/**
 * Times a city made again as the editor makes it when a source or the level changes -- its caches kept from one build to
 * the next -- without a level or a renderer:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityRemake -City=@Game/cities/X [-Class=Collector] [-Nudge=300] [-Rounds=1]
 *
 * Compiles the city, builds and bakes it once with fresh caches, again unchanged, and then Rounds times with a point of a
 * road of Class moved Nudge cm east and back, each round's layout, buildings, streets and bake timed. Nothing is saved.
 */
UCLASS()
class UDreamCityRemakeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityRemakeCommandlet();

	virtual int32 Main(const FString& Params) override;
};
