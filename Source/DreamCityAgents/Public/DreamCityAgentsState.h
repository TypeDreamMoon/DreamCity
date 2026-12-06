// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "StructUtils/InstancedStruct.h"
#include "UObject/Interface.h"
#include "DreamCityAgentsState.generated.h"

/** What one of a world's traffic, crowd or trains keeps over a save: by the component's path in its world. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityAgentsPart
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FString Key;

	UPROPERTY(SaveGame)
	FInstancedStruct State;
};

/**
 * What a world's city agents keep over a save, for a game to keep in a save game of its own: the city's clock -- its time, how
 * fast it runs, whether it stands or holds the hour -- and the round; and what each traffic, crowd and trains keeps of its own
 * (IDreamCityAgentsSaved): the parked cars taken or parked, where the cast are, how late the trains run.
 */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityAgentsState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	double Time = 0.0;

	UPROPERTY(SaveGame)
	double TimeScale = 1.0;

	UPROPERTY(SaveGame)
	bool bPaused = false;

	UPROPERTY(SaveGame)
	double StartHour = 8.0;

	UPROPERTY(SaveGame)
	bool bHourHeld = false;

	UPROPERTY(SaveGame)
	double HeldHour = 12.0;

	UPROPERTY(SaveGame)
	int32 Round = 0;

	UPROPERTY(SaveGame)
	TArray<FDreamCityAgentsPart> Parts;
};

UINTERFACE(MinimalAPI)
class UDreamCityAgentsSaved : public UInterface
{
	GENERATED_BODY()
};

/** One of the city's agents that keeps something over a save. */
class DREAMCITYAGENTS_API IDreamCityAgentsSaved
{
	GENERATED_BODY()

public:
	/** What it keeps, as it is now. */
	virtual FInstancedStruct CaptureAgents() const = 0;

	/** Takes back what it kept: made again for it as it next ticks. */
	virtual void RestoreAgents(const FInstancedStruct& State) = 0;

	/** What a save calls it, where it says: a key a game gives what it makes as it runs, the same every run. Empty for its path
	 *  in the world, what one put in a level is called by. */
	virtual FString GetAgentsKey() const
	{
		return FString();
	}
};
