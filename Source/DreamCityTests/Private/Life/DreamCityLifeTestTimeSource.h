// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTimeSource.h"
#include "UObject/Object.h"
#include "DreamCityLifeTestTimeSource.generated.h"

/** A game's clock, for the tests: the hour, the day, the jump serial and the rain it is set to. */
UCLASS(NotBlueprintable)
class UDreamCityLifeTestTimeSource : public UObject, public IDreamCityTimeSource
{
	GENERATED_BODY()

public:
	double Hour = 12.0;
	int32 Serial = 0;
	float Rain = -1.0f;

protected:
	virtual double GetHourOfDay_Implementation() const override
	{
		return Hour;
	}

	virtual int32 GetJumpSerial_Implementation() const override
	{
		return Serial;
	}

	virtual float GetRain_Implementation() const override
	{
		return Rain;
	}
};
