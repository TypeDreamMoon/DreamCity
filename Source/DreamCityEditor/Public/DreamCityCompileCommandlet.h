// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityCompileCommandlet.generated.h"

/**
 * Compiles a city and everything it names, builds it and bakes it into an asset, and draws it in a map:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityCompile -City=<file> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap]
 *
 * City is a .dct file, relative to the project, or a package ("@dreamcity/cities/Island"). The asset defaults to
 * /Game/DreamCity/<file name>, the map to the asset's path and _Map. A map that is already there is where the city's
 * splines are read from, and the actor drawing the city there is set to the new asset, or one is added; a new map gets
 * a sun, a sky and that actor. Fails when the city does not compile or nothing can be saved; a lot whose grammar
 * fails is reported and left empty.
 */
UCLASS()
class UDreamCityCompileCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityCompileCommandlet();

	virtual int32 Main(const FString& Params) override;
};
