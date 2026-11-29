// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityStimuli.h"
#include "Engine/DeveloperSettings.h"
#include "DreamCityAgentsSettings.generated.h"

/** How the city's clock starts in every world (Project Settings, Plugins, Dream City Agents); a game sets it as it goes
 *  through the world's Dream City Agents subsystem. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Agents"))
class DREAMCITYAGENTS_API UDreamCityAgentsSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** The hour a round begins at. */
	UPROPERTY(Config, EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24"))
	float StartHour = 8.0f;

	/** How long a day lasts on the city's clock: 24 hours is the world's own time. */
	UPROPERTY(Config, EditAnywhere, Category = "Clock", meta = (Units = "min", ClampMin = "1"))
	float DayLength = 1440.0f;

	/** Whether the day stands at HeldHour from the start: the agents move on, the hour does not. */
	UPROPERTY(Config, EditAnywhere, Category = "Clock")
	bool bHoldHour = false;

	UPROPERTY(Config, EditAnywhere, Category = "Clock", meta = (ClampMin = "0", ClampMax = "24", EditCondition = "bHoldHour"))
	float HeldHour = 12.0f;

	/** How fast the city's clock runs against the world's. */
	UPROPERTY(Config, EditAnywhere, Category = "Clock", meta = (ClampMin = "0"))
	float TimeScale = 1.0f;

	/** How far the time has to jump for the city to catch up: every traffic's vehicles and every crowd's people no player
	 *  sees dealt again for the new hour, a little a step. Those the players see go on as they were. */
	UPROPERTY(Config, EditAnywhere, Category = "Clock", meta = (Units = "Hours", ClampMin = "0.25"))
	float CatchUpHours = 0.5f;

	/** The kinds of stimulus the city's people react to (Life.md, Reactions), each over the library's of its tag; and the
	 *  events of the agents that are stimuli, each over the library's row for its event. Empty, the library's alone. */
	UPROPERTY(Config, EditAnywhere, Category = "Reactions")
	TArray<FDreamCityStimulusKind> Stimuli;

	UPROPERTY(Config, EditAnywhere, Category = "Reactions")
	TArray<FDreamCityStimulusSource> StimulusSources;

	virtual FName GetCategoryName() const override
	{
		return TEXT("Plugins");
	}
};
