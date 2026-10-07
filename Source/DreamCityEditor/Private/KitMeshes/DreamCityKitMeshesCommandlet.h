// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityKitMeshesCommandlet.generated.h"

/**
 * Makes the library's kit meshes and materials again, into the plugin's own content:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityKitMeshes
 *
 * writes a master material (/DreamCity/Materials/M_Surface), an instance of it per surface the kits are made of
 * (/DreamCity/Kits/Materials/MI_<surface>) and per kind of street surface (/DreamCity/Materials/Streets/MI_<kind>), and
 * a static mesh per slot of @dreamcity/kits/Tower and @dreamcity/kits/Kyoto_A (/DreamCity/Kits/<kit>/SM_<slot>), each
 * modelled in code to fill exactly the box its .dck slot gives. What is there already is replaced. Fails when anything
 * cannot be saved.
 */
UCLASS()
class UDreamCityKitMeshesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityKitMeshesCommandlet();

	virtual int32 Main(const FString& Params) override;
};
