// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DreamCityTimeSource.generated.h"

UINTERFACE(BlueprintType, MinimalAPI)
class UDreamCityTimeSource : public UInterface
{
	GENERATED_BODY()
};

/**
 * What tells a world's city what time it is, where a game keeps a clock of its own (a sky and weather, a story's day): set
 * on the world's agents (UDreamCityAgentsSubsystem::SetTimeSource), the city's clock follows its hour every frame -- the
 * hour alone: how fast the city's agents move is the city clock's TimeScale still -- and the city's night goes by it, not by
 * the level's sun. C++ and Blueprints alike can be one.
 */
class DREAMCITYAGENTS_API IDreamCityTimeSource
{
	GENERATED_BODY()

public:
	/** The hour of the day, 0 up to 24. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Dream City|Time")
	double GetHourOfDay() const;

	/** Which day it is; -1 where it does not say. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Dream City|Time")
	int32 GetDay() const;

	/** Changed each time its time jumps -- set, a save taken back, a night slept through: what the city catches up by. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Dream City|Time")
	int32 GetJumpSerial() const;

	/** Whether its clock runs: not while it is paused or a scene plays. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Dream City|Time")
	bool IsRunning() const;

	/** How hard it rains, 0 to 1; -1 where it does not say. */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Dream City|Time")
	float GetRain() const;

protected:
	virtual double GetHourOfDay_Implementation() const
	{
		return 12.0;
	}

	virtual int32 GetDay_Implementation() const
	{
		return -1;
	}

	virtual int32 GetJumpSerial_Implementation() const
	{
		return 0;
	}

	virtual bool IsRunning_Implementation() const
	{
		return true;
	}

	virtual float GetRain_Implementation() const
	{
		return -1.0f;
	}
};

/** How the city's time last jumped: a time source's jump, the hour set a quarter of an hour or more off, or the city dealt
 *  again (UDreamCityAgentsSubsystem::RedealCity). Serial counts them; Hours is how far the last went, either way round the
 *  clock. */
struct FDreamCityTimeJump
{
	int32 Serial = 0;
	double Hours = 0.0;

	/** Dealt again as asked, whatever the jump: every agent no player sees -- and those they see too, bEvenSeen. */
	bool bRedeal = false;
	bool bEvenSeen = false;
};
