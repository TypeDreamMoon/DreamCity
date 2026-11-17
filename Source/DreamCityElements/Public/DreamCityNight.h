// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityKit.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityNight.generated.h"

class ADirectionalLight;
class UDreamCityData;
class UMaterialParameterCollection;
class UPointLightComponent;
class UPrimitiveComponent;

// A city by night. The library's materials read the time of day from one collection of parameters, Night: 0 by day, 1 at
// night, between at dusk and dawn. What gives light at night gives it then -- a street lamp's lens, a lit window, a neon
// letter (Kits.md) -- and the city's street lights shed light where it is dark: the lamps a street profile marks with
// point("light"), the nearest of them to the view each with a light of its own.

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

	/** The indices of the Count points nearest From, no farther than Reach, nearest first. */
	DREAMCITYELEMENTS_API TArray<int32> Nearest(TConstArrayView<FVector> Points, const FVector& From, int32 Count, double Reach);
}

/**
 * What a city sets out by day and packs away by night: every instanced mesh in the world whose pieces are drawn by day
 * alone or by night alone (EDreamCityShown), each shown -- and colliding as it did -- while its time is, hidden and colliding
 * with nothing while it is not. Night falls once the city's Night reaches NightFrom, and lifts once it is down to DayFrom,
 * so a dusk lingering between switches nothing back and forth. A world with no night component in it stays day. Meshes are
 * added as they are drawn (DreamCity::ApplyShown) and taken off as they go.
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityShownSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr double NightFrom = 0.6;
	static constexpr double DayFrom = 0.4;

	/** Shows or hides Component as Shown and the time of day say, now and as the night falls and lifts. */
	void Add(UPrimitiveComponent& Component, EDreamCityShown Shown);
	void Remove(const UPrimitiveComponent* Component);

	/** How dark it is, 0 by day to 1 at night (UDreamCityNightComponent): switches what is shown when night falls or lifts. */
	void SetNight(double Night);

	bool IsNight() const { return bNight; }

private:
	struct FShownComponent
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		EDreamCityShown Shown = EDreamCityShown::Always;
		/** What it collided with while it was shown, to collide with again. */
		ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
		bool bHidden = false;
	};

	void Show(FShownComponent& Entry) const;

	TArray<FShownComponent> Components;
	bool bNight = false;
};

/**
 * Lights a city at night: sets the library materials' Night -- from the sun, or as Night says -- and, while it is dark,
 * stands a light at each of the street lights nearest the view. A city's actor has one; a level whose own day and night
 * sets the collection's Night turns bFollowSun off and leaves it be, or sets Night here.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent))
class DREAMCITYELEMENTS_API UDreamCityNightComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityNightComponent();

	/** How dark it is, 0 by day to 1 at night; set from the sun while bFollowSun. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 1))
	float Night = 0.0f;

	/** Night from the level's sun -- its directional light that is the atmosphere's sun, else its first -- by how high it
	 *  stands: dark from 6 degrees below the horizon, light from 4 above. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Night")
	bool bFollowSun = true;

	/** Whether to set the library materials' Night; off where something else sets it. */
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

	/** Reads Night and moves the lights, as a tick does when Interval has passed; View in the world. Sets out or packs away
	 *  what the city shows by day or by night alone (UDreamCityShownSubsystem), as dark as it is: the collection's Night
	 *  where something else sets it. */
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

	void ReadLights();
	void FollowSun();
};
