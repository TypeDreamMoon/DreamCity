// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityWeather.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityAmbience.generated.h"

class UWorld;

// What of the city's own ambience a game keeps (Life.md, Ambience): whose its clock is, and whether the city's night, seasons,
// weather, wind, leaves and trodden ground go on as they do or stand still, and whether its shops keep their hours. Each part
// turned off is the city's own part standing: the city neither reads nor writes it, nor makes the game's sky anything. As v3
// unless said: the city's clock, everything on, the shops by their hours.

/** Whose the city's clock is. */
UENUM(BlueprintType)
enum class EDreamCityClockOwner : uint8
{
	/** The city's own: it runs on, the night follows the level's sun where it says (as v3). */
	City,
	/** The game's: it stands at the game's hour (GameClockHour) until the game moves it -- SetHourOfDay, ReleaseHourOfDay, a
	 *  time source -- and nothing of the city's sets it, nor the level's sun. */
	Game,
};

/** The city's ambience, each part on as v3 has it unless turned off. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityAmbience
{
	GENERATED_BODY()

	/** Whose the clock is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	EDreamCityClockOwner Clock = EDreamCityClockOwner::City;

	/** Day and night by the hour; off, it is day at every hour: the collection's Night 0, no lights of the city's own lit near
	 *  the view, nothing packed away for the night and no MegaLights post-process of the city's. The hour is still the clock's
	 *  (routines, the far traffic go by it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bDayNight = true;

	/** The season as the game sets it; off, it stands at FixedSeason with no fallen leaves, whatever sets it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bSeasons = true;

	/** The season it stands at while seasons are off, 0 to 4 (DreamCity::Weather::Season): summer unless said. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience", meta = (ClampMin = "0", ClampMax = "4"))
	float FixedSeason = 1.0f;

	/** Rain, wetness, snow and puddles as the game sets them; off, none: no rain for the city's people, dry and clear. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bWeather = true;

	/** The wind as the game or a source sets it; off, still air everywhere (DreamCity::Wind::At). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bWind = true;

	/** Leaves falling from the trees, stirred up and whirled; off, none, and those in the air put away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bLeaves = true;

	/** The ground trodden by people and wheels; off, nothing stamped and the trails drawn none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bTrails = true;

	/** Every shop open at every hour, but those a game set shut (UDreamCityShopsSubsystem::SetShopState). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ambience")
	bool bShopsAlwaysOpen = false;

	bool operator==(const FDreamCityAmbience& Other) const = default;
};

/** The project's ambience (Life.md, Ambience): what every world's city starts with, until a game sets another. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Ambience"))
class DREAMCITYELEMENTS_API UDreamCityAmbienceDefaults : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category = "Ambience")
	FDreamCityAmbience Default;

	/** The hour the clock stands at as the game takes it (Clock = Game): 9:17 unless said. */
	UPROPERTY(Config, EditAnywhere, Category = "Ambience", meta = (ClampMin = "0", ClampMax = "24"))
	float GameClockHour = 9.2833f;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnDreamCityAmbienceChanged, const FDreamCityAmbience&, Now, const FDreamCityAmbience&, Was);

/**
 * A world's ambience, as the project's defaults have it until a game sets another. The city's parts read it as they go; the
 * clock and whatever must turn at once are told (OnChanged). What a game asks of a part turned off -- a season, the weather,
 * the wind -- is kept, and given it as the part is turned on again.
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityAmbienceSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The subsystem of the world Context is in; null for none. */
	static UDreamCityAmbienceSubsystem* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void PostInitialize() override;

	/** Makes Ambience the world's, at once. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Ambience")
	void SetAmbience(const FDreamCityAmbience& Ambience);

	UFUNCTION(BlueprintCallable, Category = "Dream City|Ambience")
	const FDreamCityAmbience& GetAmbience() const
	{
		return Current;
	}

	/** The hour the clock stands at as the game takes it. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Ambience")
	float GetGameClockHour() const
	{
		return GameClockHour;
	}

	UFUNCTION(BlueprintCallable, Category = "Dream City|Ambience")
	void SetGameClockHour(float Hour);

	/** Told as the ambience changes, after the city's own parts took it. */
	UPROPERTY(BlueprintAssignable, Category = "Dream City|Ambience")
	FOnDreamCityAmbienceChanged OnChanged;

	/** The same for C++, before OnChanged. */
	TMulticastDelegate<void(const FDreamCityAmbience& Now, const FDreamCityAmbience& Was)> OnChangedNative;

	/** What a game asked of the parts turned off, kept for them as they turn on again (UDreamCityWeatherLibrary). */
	struct FAsked
	{
		TOptional<float> Season;
		TOptional<float> Litter;
		TOptional<FDreamCityWeather> Weather;
		/** X, Y the wind's way and speed, m/s; Z how gusty. */
		TOptional<FVector> Wind;
		/** Which of them were said to be kept, once each. */
		uint8 Said = 0;
	};
	FAsked Asked;

private:
	/** Sets what the parts turned off stand at, and gives those turned on again what was asked of them. */
	void Apply(const FDreamCityAmbience& Was, bool bFirst);

	FDreamCityAmbience Current;
	float GameClockHour = 9.2833f;
};

namespace DreamCity::Ambience
{
	/** World's ambience; as v3 for no world or one with none. */
	DREAMCITYELEMENTS_API const FDreamCityAmbience& Of(const UWorld* World);

	/** The collection's parameter that has every shop's sign and front drawn as open (bShopsAlwaysOpen), 1 or 0: read by the
	 *  materials made with it (DreamCity::Night::WindowLitCode, DreamCity::Life::ShownCode, with bAlwaysOpenInput). */
	inline const FName ShopsAlwaysOpenParameter(TEXT("ShopsAlwaysOpen"));

	/** Whether the collection has ShopsAlwaysOpenParameter, its materials made with it: where it has not, the city draws its
	 *  shops open over what their materials draw by the hours (UDreamCityShopsSubsystem's shutters). */
	DREAMCITYELEMENTS_API bool MaterialsKnowShopsAlwaysOpen();

	/** Whether the city has its shops open at every hour in World. */
	inline bool ShopsAlwaysOpen(const UWorld* World)
	{
		return Of(World).bShopsAlwaysOpen;
	}
}
