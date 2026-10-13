// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityGraphsCommandlet.generated.h"

/**
 * Makes the library's PCG graphs again, into the plugin's own content:
 *
 *   UnrealEditor-Cmd <project> -run=DreamCityGraphs
 *
 * writes /DreamCity/PCG/PCG_DreamCityBuildings: a city's buildings grown in a PCG graph -- its graph parameter City, the
 * City Lots in the bounds it runs in, Expand Building, City Street Pieces, and a Static Mesh Spawner that takes each
 * piece's mesh from DC/Mesh, its materials from DC/Material0 to DC/Material3 and its tint, DC/Tint, as custom data. What is there
 * already is replaced. Fails when it cannot be saved.
 */
UCLASS()
class UDreamCityGraphsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityGraphsCommandlet();

	virtual int32 Main(const FString& Params) override;
};
