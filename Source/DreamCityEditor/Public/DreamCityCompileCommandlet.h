// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityCompileCommandlet.generated.h"

/**
 * Compiles a city and everything it names, builds it and bakes it into an asset, and gives it a map to be seen in:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityCompile -City=<file> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap]
 *
 * City is a .dct file, relative to the project or a package ("@dreamcity/cities/Island"). The asset defaults to
 * /Game/DreamCity/<city>, the map to /Game/DreamCity/<city>_Map. A map that is already there is left alone; a new one
 * gets a sun, a sky and an actor that draws the city. Fails when the city does not compile or nothing can be saved;
 * a lot whose grammar fails is reported and left empty.
 */
UCLASS()
class UDreamCityCompileCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityCompileCommandlet();

	virtual int32 Main(const FString& Params) override;
};
