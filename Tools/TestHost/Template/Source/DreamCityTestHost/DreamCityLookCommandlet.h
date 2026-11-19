// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "Commandlets/Commandlet.h"
#include "DreamCityLookCommandlet.generated.h"

/**
 * Gives a city's map the host's look, closer to the stylized street scenes the cities are measured against: the height fog
 * thinned and started further off, a layer of volumetric clouds, and one unbound post-process volume grading it a little
 * more saturated and contrasted, with ambient occlusion and a light vignette. Exposure stays automatic, so night shots
 * still adapt. Run again, it changes what it made, nothing more.
 *
 *   UnrealEditor-Cmd <host> -run=DreamCityLook -Map=/Game/DreamCityShots/XinduStyles_Map
 */
UCLASS()
class UDreamCityLookCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityLookCommandlet();
	virtual int32 Main(const FString& Params) override;
};
