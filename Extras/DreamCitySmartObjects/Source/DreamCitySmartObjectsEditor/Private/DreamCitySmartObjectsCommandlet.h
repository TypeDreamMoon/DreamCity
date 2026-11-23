// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "DreamCitySmartObjectsCommandlet.generated.h"

/**
 * -run=DreamCitySmartObjects -City=/Game/DreamCity/Town [-Out=/Game/DreamCity/SmartObjects]: a Smart Object definition for
 * each point of each kind of piece of a baked city's -- SOD_<Kit>_<Slot>_<Point> -- and their list, DA_DreamCitySmartObjects,
 * which keeps another city's as they were. Made again as the city's kits change: the kits are the truth, not these.
 */
UCLASS()
class UDreamCitySmartObjectsCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UDreamCitySmartObjectsCommandlet();

	virtual int32 Main(const FString& Params) override;
};
