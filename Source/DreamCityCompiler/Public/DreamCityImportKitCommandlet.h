// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityImportKitCommandlet.generated.h"

/**
 * Starts a kit from a folder of static meshes:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityImportKit -Folder=/Game/... -Kit=<package> [-Recursive] [-Force] [-Rules=<file.ini>] [-Preset=CitySample]
 *
 * writes the .dck file the kit's package names ("@game/kits/Fence" is <project>/DCity/kits/Fence.dck) with a slot per
 * mesh in the folder, its name guessed from the mesh's and marked so, its size and pivot left to the mesh's bounds, and
 * what the import rules guess of it -- -Rules, else the project's DCity/kits/_import-rules.ini, else the plugin's own --
 * with the modulus the pieces share. -Preset=CitySample writes a kit per city and variant of City Sample's building
 * meshes instead, the package a prefix. A file is compiled with the meshes before it is written. Refuses to replace a
 * file already there unless -Force.
 */
UCLASS()
class UDreamCityImportKitCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityImportKitCommandlet();

	virtual int32 Main(const FString& Params) override;
};
