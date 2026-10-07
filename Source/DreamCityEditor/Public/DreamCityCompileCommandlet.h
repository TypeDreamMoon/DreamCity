// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityCompileCommandlet.generated.h"

/**
 * Compiles a city and everything it names, builds it, bakes it into an asset and bakes that into a map:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityCompile -City=<file> [-Asset=/Game/...] [-Map=/Game/...]
 *       [-NoMap | -Preview] [-CellSize=<cm>] [-DiscardHandEdits]
 *
 * City is a .dct file, relative to the project, or a package ("@dreamcity/cities/Island"). The asset defaults to
 * /Game/DreamCity/<file name>, the map to the asset's path and _Map. A map that is already there is where the city's
 * splines are read from; a new one is partitioned, with a sun and a sky. The city actor there is set to the new asset
 * (or one is added) and the city baked into cell actors (CellSize, 128 m by default), which take their HLODs from the
 * world's HLOD setup; -Preview only lets the city actor draw it. The city actor's overrides (else <asset>_Overrides)
 * are applied. Cells edited by hand are not baked over unless -DiscardHandEdits. Fails when the city does not compile,
 * its cells hold hand edits, or nothing can be saved; a lot whose grammar fails is reported and left empty.
 */
UCLASS()
class UDreamCityCompileCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityCompileCommandlet();

	virtual int32 Main(const FString& Params) override;
};
