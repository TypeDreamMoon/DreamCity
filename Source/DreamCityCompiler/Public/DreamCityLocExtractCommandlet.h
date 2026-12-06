// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityLocExtractCommandlet.generated.h"

/**
 * Writes the extraction list of every .dcg of the project's DCity and the plugin's Library that holds a brands, adverts or
 * names table, for a localization to take up (DreamCity::Loc; City.md, Localization) -- what baking a city writes of the files it
 * imports, for all of them at once. It only writes the lists.
 *
 *   -run=DreamCityLocExtract
 */
UCLASS()
class UDreamCityLocExtractCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityLocExtractCommandlet();

	virtual int32 Main(const FString& Params) override;
};
