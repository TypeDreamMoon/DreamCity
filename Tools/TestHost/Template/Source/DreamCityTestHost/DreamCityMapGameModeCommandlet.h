// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityMapGameModeCommandlet.generated.h"

/**
 * Sets the game mode a map overrides the project's with, in its World Settings, and saves the map:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityMapGameMode -Map=/Game/... [-GameMode=/Game/.../BP_X.BP_X_C]
 *
 * Without -GameMode, or with -GameMode=None, the override is cleared and the map plays with the project's. Fails when
 * the map or the game mode cannot be loaded, or the map cannot be saved. Only in an editor build.
 */
UCLASS()
class UDreamCityMapGameModeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityMapGameModeCommandlet();

	virtual int32 Main(const FString& Params) override;
};
