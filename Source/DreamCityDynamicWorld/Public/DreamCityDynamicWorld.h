// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityTimeSource.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityDynamicWorld.generated.h"

class UDDWInterfaceSubsystem;
class UDreamCityAgentsSubsystem;
class UDreamCityData;
struct FDreamCityAgentEvent;
struct FDreamCityAmbience;

// The city in DreamDynamicWorld's world, where the project has it (Environment.md, With DreamDynamicWorld): its clock follows
// DreamDynamicWorld's, its season, weather and wind are DreamDynamicWorld's, and its leaves DreamDynamicWorld draws. What a
// game asks of the city -- its hour set or held, the ambience's parts kept still -- goes on to DreamDynamicWorld as far as
// its interface takes it, the game's calls the same with it or without. DreamDynamicWorld is told of the roofs over the city's
// roads, its shops' rooms, its people and vehicles moving, what treads its ground, its pieces knocked down and its lights on
// the night sky; its thunder startles the city's people. Without DreamDynamicWorld none of it is made, and the city keeps its
// own.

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

	/** The roofs over the city's roads near the view -- under a raised road, through a tunnel -- keep DreamDynamicWorld's rain
	 *  and snow off what is under them, and its wind out of the tunnels. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bShelters = true;

	/** The city's shops' rooms near the view are DreamDynamicWorld's rooms: nothing falls in them, their air is still, and the
	 *  weather is heard and felt in them through their doors and, shut, their windows. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bRooms = true;

	/** The city's people and vehicles near the view stir DreamDynamicWorld's wind as they go. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bMovers = true;

	/** What treads the city's ground near the view -- its people's feet, its vehicles' wheels -- packs DreamDynamicWorld's
	 *  snow and dust and stirs its puddles. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bFootprints = true;

	/** A piece of the city knocked over, broken, bent or kicked: DreamDynamicWorld's wind sees the walls round it again. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bObstacles = true;

	/** How strongly the city's lights glow on DreamDynamicWorld's night sky, at night and as lit as the city is (1 the
	 *  strongest glow its sky draws); 0, the sky's own glow. */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World", meta = (ClampMin = 0, ClampMax = 1))
	float SkyGlow = 0.6f;

	/** Thunder heard at the view startles the city's people near it, as loud as it is (DreamCity.Stimulus.Thunder). */
	UPROPERTY(Config, EditAnywhere, Category = "Dynamic World")
	bool bThunder = true;
};

/** Thunder heard at the view, as DreamDynamicWorld tells it: where it struck, how loud at the view (0 to 1) and how far off, cm. */
USTRUCT()
struct DREAMCITYDYNAMICWORLD_API FDreamCityThunderHeard
{
	GENERATED_BODY()

	UPROPERTY()
	FVector Location = FVector::ZeroVector;

	UPROPERTY()
	float Loudness = 0.0f;

	UPROPERTY()
	float Distance = 0.0f;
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

	/** Passes across now what each frame passes: the clock taken up or let go, the season, weather and wind; the city's roofs
	 *  and rooms near the view, what treads its ground, and the glow of its lights on the night sky. */
	void Pass();

	/** Tells DreamDynamicWorld of the roofs over Cities' roads and their shops' rooms near View, in place of those it was told
	 *  of before: what Pass does with the cities of the world's city actors and the view, each time the view has moved
	 *  20 m or a city changed. None where the settings say none. */
	void PassPlaces(TConstArrayView<const UDreamCityData*> Cities, const FVector& View);

	/** Tells DreamDynamicWorld how the city's lights glow on the night sky, 0 to 1: what Pass does with the city actors' night
	 *  and light by the settings' SkyGlow. */
	void PassSkyGlow(float Glow);

	/** How many roofs and rooms, and doors and windows of them, DreamDynamicWorld was last told of; the sky's glow last passed,
	 *  below 0 none. */
	int32 NumShelters() const
	{
		return PlacedShelters;
	}

	int32 NumRooms() const
	{
		return PlacedRooms;
	}

	int32 NumOpenings() const
	{
		return PlacedOpenings;
	}

	float GetPassedSkyGlow() const
	{
		return PassedGlow;
	}

	/** How many footprints and wheel tracks went across last frame. */
	int32 NumFootprintsPassed() const
	{
		return PassedFootprints;
	}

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
	/** Where the view is: the city's first viewer, else where the first player sees from; false where there is none. */
	bool FindView(FVector& OutView) const;
	/** The roofs and rooms near the view, again where it moved or a city changed; the glow on the sky; what trod the ground. */
	void PassCity();
	void PassFootprints(const FVector& View);
	/** Takes back from DreamDynamicWorld the roofs and rooms it was told of. */
	void ClearPlaces();
	/** A piece of the city knocked over or broken: the wind sees the walls round it again. */
	void TakeAgentEvent(const FDreamCityAgentEvent& Event);

	/** DreamDynamicWorld's thunder at the view: a stimulus for the city's people near it. */
	UFUNCTION()
	void HearThunder(const FDreamCityThunderHeard& Thunder);

	/** DreamDynamicWorld's weather changed: what the city draws of it passed at once. */
	UFUNCTION()
	void TakeWeatherChanged(FName Previous, FName Current);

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
	/** What DreamDynamicWorld was told of, by its handles (0 none): the roofs, the rooms, the city's movers. */
	int64 SheltersHandle = 0;
	int64 RoomsHandle = 0;
	int64 MoversHandle = 0;
	/** Where the view was and what the cities were -- each and its bake -- when the roofs and rooms were last passed. */
	FVector PlacedAt = FVector::ZeroVector;
	uint32 PlacedCities = 0;
	bool bPlaced = false;
	int32 PlacedShelters = 0;
	int32 PlacedRooms = 0;
	int32 PlacedOpenings = 0;
	float PassedGlow = -1.0f;
	int32 PassedFootprints = 0;
	FDelegateHandle AgentEvents;
};
