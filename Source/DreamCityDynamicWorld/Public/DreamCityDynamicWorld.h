// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTimeSource.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityDynamicWorld.generated.h"

class UDDWInterfaceSubsystem;
class UDreamCityAgentsSubsystem;
struct FDreamCityAmbience;

// The city in DreamDynamicWorld's world, where the project has it (Environment.md, With DreamDynamicWorld): its clock follows
// DreamDynamicWorld's, its season, weather and wind are DreamDynamicWorld's, and its leaves DreamDynamicWorld draws. What a
// game asks of the city -- its hour set or held, the ambience's parts kept still -- goes on to DreamDynamicWorld as far as
// its interface takes it, the game's calls the same with it or without. Without DreamDynamicWorld none of it is made, and the
// city keeps its own.

/** What of the city DreamDynamicWorld has, where the project has it: all of it unless said. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Dynamic World"))
class DREAMCITYDYNAMICWORLD_API UDreamCityDynamicWorldSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Off, none of it: the city keeps its own as without DreamDynamicWorld. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bBridge = true;

	/** The city's clock follows DreamDynamicWorld's, and what the game asks of the city's hour goes to DreamDynamicWorld's
	 *  clock: but where a game gives the city a time source of its own. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bTime = true;

	/** The season the city's plants are drawn in, DreamDynamicWorld's (the same 0 to 4). */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bSeason = true;

	/** How wet, snowy and flooded the city is drawn, and the rain its people feel, DreamDynamicWorld's at the view. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bWeather = true;

	/** The wind the city's leaves and plants move in, DreamDynamicWorld's: by place for the leaves, the global one for the
	 *  collection's. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bWind = true;

	/** DreamDynamicWorld draws the leaves blown round the view, and the city's own fall, stir and whirl none; off, the city
	 *  draws its own and DreamDynamicWorld's are kept away. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bDynamicWorldDrawsLeaves = true;
};

/**
 * The bridge in a world DreamDynamicWorld runs in: made only where the project has it and the settings say so. The city's
 * time source while DreamDynamicWorld's clock runs the world (IDreamCityTimeSource), and what passes the rest across each
 * frame. Game thread.
 */
UCLASS()
class DREAMCITYDYNAMICWORLD_API UDreamCityDynamicWorldBridge : public UTickableWorldSubsystem, public IDreamCityTimeSource
{
	GENERATED_BODY()

public:
	/** The bridge of the world Context is in; null where there is none. */
	static UDreamCityDynamicWorldBridge* Get(const UObject* Context);

	/** Whether the project was built with DreamDynamicWorld. */
	static bool IsBuiltWithDynamicWorld();

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Whether the city's clock follows DreamDynamicWorld's now. */
	bool IsTimeSource() const
	{
		return bTimeSource;
	}

	/** Passes across now what each frame passes: the clock taken up or let go, the season, weather and wind. */
	void Pass();

protected:
	virtual double GetHourOfDay_Implementation() const override;
	virtual int32 GetDay_Implementation() const override;
	virtual int32 GetJumpSerial_Implementation() const override;
	virtual bool IsRunning_Implementation() const override;
	virtual float GetRain_Implementation() const override;

private:
	/** Takes up the city's clock as its time source where DreamDynamicWorld's runs the world, or lets it go where it no longer
	 *  does. */
	void TakeClock();
	/** Takes up the city's hour asked for as DreamDynamicWorld's clock's: set, held (its clock paused), let run on. */
	void TakeHourAsked(int32 Ask, double Hour);
	/** Gives DreamDynamicWorld what the city's ambience keeps still, and who draws the leaves. */
	void PassAmbience(const FDreamCityAmbience& Ambience);
	/** Sets DreamDynamicWorld's clock to Hour, a jump the city made already. */
	void SetDynamicWorldHour(double Hour);

	TWeakObjectPtr<UDDWInterfaceSubsystem> DynamicWorld;
	TWeakObjectPtr<UDreamCityAgentsSubsystem> Agents;
	bool bTimeSource = false;
	bool bHeld = false;
	int32 JumpSerial = 0;
	/** DreamDynamicWorld's day and hour as last passed: a day jumped to at much the same hour -- a night slept through -- is a
	 *  jump the city's hour does not show. */
	int32 PassedDay = INDEX_NONE;
	double PassedHour = 0.0;
	TOptional<float> PassedSeason;
	FVector3f PassedWeather = FVector3f(-1.0f);
	FVector3f PassedWind = FVector3f(TNumericLimits<float>::Max());
};
