// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCityNamesCommandlet.generated.h"

/**
 * A city's streets and their names (City.md, Streets and names): each street's identity, its class, its name and where the
 * name comes from, one line each. With -Freeze, writes every street a names table named from a stem into the city's streets
 * block, with that stem, so that no street laid later takes it from it -- the only thing it writes, and only into the .dct.
 *
 *   -run=DreamCityNames -City=@game/cities/Harbour [-Freeze]
 */
UCLASS()
class UDreamCityNamesCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCityNamesCommandlet();

	virtual int32 Main(const FString& Params) override;
};
