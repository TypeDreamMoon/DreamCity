// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityNight.generated.h"

class ADirectionalLight;
class UDreamCityData;
class UMaterialParameterCollection;
class UPointLightComponent;

// A city by night. The library's materials read the time of day from one collection of parameters: Hour, the hour of the
// day, and Night, how dark that hour is: 0 by day, 1 at night, between at dusk and dawn. There is one time: the hour, from
// the level's sun, the world's city clock or as it is set, and Night is always worked out from it, so a window lit, a shop
// shut and a stall packed up go by the same hour. What gives light at night gives it then -- a street lamp's lens, a lit
// window, a neon letter (Kits.md) -- and the city's street lights shed light where it is dark: the lamps a street profile
// marks with point("light"), the nearest of them to the view each with a light of its own.

class UWorld;

/** A world's city clock as the night reads it: the agents' clock (UDreamCityAgentsSubsystem) where the world has one. */
class IDreamCityClock
{
public:
	virtual ~IDreamCityClock() = default;

	/** The hour of the day, 0 to 24. */
	virtual double GetClockHour() const = 0;

	/** Sets the hour, the clock running on from it: where the level's sun or the city's night says what time it is. */
	virtual void SetClockHour(double Hour) = 0;
};

namespace DreamCity::Night
{
	/** The collection the library's materials read, and its parameter. */
	inline constexpr const TCHAR* CollectionPath = TEXT("/DreamCity/Materials/MPC_DreamCity.MPC_DreamCity");
	inline const FName Parameter(TEXT("Night"));

	/** How dark it is with the sun Elevation degrees above the horizon: 0 from SunsetBegins up, 1 from NightFalls down,
	 *  smoothly between. */
	inline constexpr double SunsetBegins = 4.0;
	inline constexpr double NightFalls = -6.0;
	DREAMCITYELEMENTS_API double FromSunElevation(double Elevation);

	/** The collection's hour of the day, 0 to 24. */
	inline const FName HourParameter(TEXT("Hour"));

	/** How high the sun stands at Hour, degrees: its day's path, 90 at noon and 15 an hour lower either side, on the horizon at
	 *  6 and at 18. */
	DREAMCITYELEMENTS_API double ElevationAt(double Hour);

	/** How dark it is at Hour: FromSunElevation(ElevationAt(Hour)) -- light from 6:16 to 17:44, dark from 18:24 to 5:36. */
	DREAMCITYELEMENTS_API double FromHour(double Hour);

	/** The hour the sun stands Elevation degrees up on its day's path: before noon, or after. */
	DREAMCITYELEMENTS_API double HourFromSun(double Elevation, bool bAfternoon);

	/** The clock World has, if any; set and cleared by the clock itself. */
	DREAMCITYELEMENTS_API IDreamCityClock* ClockOf(const UWorld* World);
	DREAMCITYELEMENTS_API void SetClock(const UWorld* World, IDreamCityClock* Clock);

	/**
	 * How the library's materials light a building's window (Kits.md, Lit windows), as their code does it: the share of the
	 * windows of a use lit at Hour, from a table an hour apart between which it runs straight -- homes from dusk, most at eight and nine,
	 * fewer through the night; offices through the working day, few after; shops' fronts while they are open, ten to ten; other
	 * buildings as homes, fewer -- and a window lit where its own random is under it. An office keeps some of its floors lit
	 * whole into the night, the floor's random -- of its building's random and the floor, StoreyHeight to a floor -- under the
	 * share of OvertimeShare.
	 */
	inline constexpr double StoreyHeight = 320.0;
	DREAMCITYELEMENTS_API float WindowShare(float Use, double Hour);
	DREAMCITYELEMENTS_API float OvertimeShare(double Hour);

	/** Whether a window of Light (FDreamCityGrammarInstance::Light), Rise cm over its building's foot, is lit at Hour, as the
	 *  materials light it; false for no window. */
	DREAMCITYELEMENTS_API bool WindowLit(const FVector3f& Light, float Rise, double Hour);

	/** The colour it is lit in, linear: warm in a home, nearly white in a shop, cool in an office, as its building's random
	 *  leans; white for no window. */
	DREAMCITYELEMENTS_API FLinearColor WindowColour(const FVector3f& Light);

	/** The same as material code, for a Custom node: WindowLitCode with inputs Light (float3), Rise and Hour returns 1 where the
	 *  window is lit, else 0, and -1 for no window; WindowColourCode with inputs Light and NightColour returns its colour, and
	 *  NightColour for no window. */
	DREAMCITYELEMENTS_API FString WindowLitCode();
	DREAMCITYELEMENTS_API FString WindowColourCode();

	/** The indices of the Count points nearest From, no farther than Reach, nearest first. */
	DREAMCITYELEMENTS_API TArray<int32> Nearest(TConstArrayView<FVector> Points, const FVector& From, int32 Count, double Reach);
}

/**
 * Lights a city at night: sets the library materials' Hour and Night -- the hour from the sun, from the world's city clock,
 * or as Hour says, and Night from the hour -- and, while it is dark, stands a light at each of the street lights nearest the
 * view. A city's actor has one; a level whose own day and night sets the collection turns bSetMaterials off and leaves it be.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent))
class DREAMCITYELEMENTS_API UDreamCityNightComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityNightComponent();

	/** The hour of the day, 0 to 24: the one time the city's night and its agents go by. The level's sun's while bFollowSun
	 *  and it has one -- when it is first seen and whenever it moves, and all the while where no clock is followed; else the
	 *  world's city clock's while bFollowClock and the world has one, the clock running the hour on from where the sun left
	 *  it; else as set. Where the hour is not the clock's, the clock is set to it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 24))
	float Hour = 12.0f;

	/** How dark it is, 0 by day to 1 at night: how dark Hour is (DreamCity::Night::FromHour), worked out each time the lights
	 *  are moved. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City|Night")
	float Night = 0.0f;

	/** The hour from the level's sun -- its directional light that is the atmosphere's sun, else its first -- by how high it
	 *  stands on its day's path (DreamCity::Night::HourFromSun): after noon while it sinks, before while it climbs, and when
	 *  first seen on the side of noon Hour is on. Dark from 6 degrees below the horizon, light from 4 above. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night")
	bool bFollowSun = true;

	/** The hour from the world's city clock (IDreamCityClock: the agents'), where it has one, while the sun does not set it;
	 *  off, the clock is set to Hour instead. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night")
	bool bFollowClock = true;

	/** Whether to set the library materials' Hour and Night; off where something else sets them. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night")
	bool bSetMaterials = true;

	/** How many street lights near the view shed light at once; 0 for none, the lamps still lit. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 256))
	int32 MaxLights = 32;

	/** How many of those, the nearest the view, cast shadows; 0 for none. Each that does costs a shadow of its own. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 64))
	int32 ShadowedLights = 0;

	/** How far from the view a street light sheds light, cm. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 12000.0f;

	/** Each street light's light at night: its colour, its brightness and how far it reaches. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night")
	FLinearColor LightColour = FLinearColor(1.0f, 0.78f, 0.55f);

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "Candela"))
	float Intensity = 400.0f;

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "cm"))
	float Radius = 1800.0f;

	/** How often the lights are moved to the street lights nearest the view, seconds. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Night", meta = (ClampMin = 0.05))
	float Interval = 0.25f;

	/** The street lights, in the city's space, as the city's data marks them; read again when the data changes. */
	const TArray<FVector>& StreetLights() const { return Lights; }

	/** The lights standing now. */
	int32 LightsShown() const { return Shown; }

	/** Reads Night and moves the lights, as a tick does when Interval has passed; View in the world. */
	void Refresh(const FVector& View);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnUnregister() override;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Pool;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> Collection;

	TWeakObjectPtr<const UDreamCityData> LightsOf;
	int32 PointsRead = 0;
	TArray<FVector> Lights;
	int32 Shown = 0;
	float SinceRefresh = 0.0f;
	float NightSet = -1.0f;
	float HourSet = -1.0f;

	/** How high the sun stood when last followed, to tell whether it climbs or sinks, once it has been. */
	double SunWas = 0.0;
	bool bSunSeen = false;

	void ReadLights();
	/** Hour from the level's sun; false where it has none, or, bOnlyMoved, it stands where it last stood. */
	bool FollowSun(bool bOnlyMoved);
};
