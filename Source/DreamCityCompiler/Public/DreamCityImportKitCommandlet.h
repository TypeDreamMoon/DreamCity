// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityImportKitCommandlet.generated.h"

/**
 * Starts a kit from a folder of static meshes:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityImportKit -Folder=/Game/... -Kit=<package> [-Recursive] [-Force]
 *
 * writes the .dck file the kit's package names ("@game/kits/Fence" is <project>/DCity/kits/Fence.dck) with a slot per
 * mesh in the folder, its name guessed from the mesh's and marked so, its size and pivot left to the mesh's bounds. The
 * file is compiled with the meshes before it is written. Refuses to replace a file already there unless -Force.
 */
UCLASS()
class UDreamCityImportKitCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityImportKitCommandlet();

	virtual int32 Main(const FString& Params) override;
};
