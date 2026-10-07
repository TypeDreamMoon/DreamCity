// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityImportSgdCommandlet.generated.h"

/**
 * Imports a shape grammar definition -- one of City Sample's buildings -- as a kit and a building grammar:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityImportSgd -Sgd=<object path> -Kit=<package> -Grammar=<package> [-Force]
 *
 * writes the .dck file the kit's package names and the .dcg file the grammar's names ("@game/grammars/CHA_A" is
 * <project>/DCity/grammars/CHA_A.dcg, the grammar in it CHA_A), as DreamCity::Sgd::Write writes them. Both are compiled
 * before either is written, the kit with the meshes and the grammar against the kit; a mesh that is not in the project
 * is reported and its slot kept, sized from the rules. Refuses to replace a file already there unless -Force, and a
 * horizontal definition -- a road's cross-section -- which is not imported yet.
 */
UCLASS()
class UDreamCityImportSgdCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityImportSgdCommandlet();

	virtual int32 Main(const FString& Params) override;
};
