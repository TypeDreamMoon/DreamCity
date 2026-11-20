// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityLandscapeCommandlet.generated.h"

/**
 * Lays a landscape of hills under a baked city's map, and writes the city into it as the editor's Write To Landscape does:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityLandscape -Map=/Game/... [-Hills[=<m>]] [-Write] -AllowCommandletRendering
 *
 * -Hills lays the landscape, where the city actor has none: 504 m square round the actor, a vertex a metre, its hills up
 * to that many metres over and under the actor (8 without a number), the engine's default material on it, and makes it
 * the actor's Landscape. -Write writes the city into the actor's landscape, as its LandscapeWrite says. Either way the
 * landscape's edit layers are then put together, on the GPU as in the editor, and the commandlet waits for it; then it
 * says the landscape's height every 15 m along two lines through the actor -- along its Y, and along its X 30 m off --
 * as the landscape's collision has it once put together, and saves the map's packages. Fails when the map does not load
 * or has no city actor, when there is nothing to write into or the write leaves no layer of the city's, when the layers
 * are not put together within two minutes, when a package does not save, and without rendering: the layers are put
 * together only by rendering them, and a commandlet renders only with -AllowCommandletRendering.
 */
UCLASS()
class UDreamCityLandscapeCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityLandscapeCommandlet();

	virtual int32 Main(const FString& Params) override;
};
