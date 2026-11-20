// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityScrubPathsCommandlet.generated.h"

/**
 * Takes a key of package metadata that holds a path of this machine out of every asset under a folder, and saves those
 * that had it -- what DreamFX stamps its generated assets with besides the source's path within its root, which is all its
 * checks read:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityScrubPaths -Path=/DreamCity/FX [-Key=DreamFX.SourceFullPath]
 *
 * Says how many assets it looked at and how many it saved; fails when one cannot be loaded or saved. Only in an editor build.
 */
UCLASS()
class UDreamCityScrubPathsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityScrubPathsCommandlet();

	virtual int32 Main(const FString& Params) override;
};
