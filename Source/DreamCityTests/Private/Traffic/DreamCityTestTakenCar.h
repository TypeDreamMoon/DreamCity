// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityVehicle.h"
#include "DreamCityTestTakenCar.generated.h"

/** The traffic's own vehicle, for the tests, minding what it is told of players taking it and giving it back. */
UCLASS(NotBlueprintable)
class ADreamCityTestTakenCar : public ADreamCityVehicle
{
	GENERATED_BODY()

public:
	virtual void SetTaken(const bool bInTaken) override
	{
		bTaken = bInTaken;
		++Told;
	}

	/** Whether a player has it, as it was last told; and how many times it has been told. */
	bool bTaken = false;
	int32 Told = 0;
};
