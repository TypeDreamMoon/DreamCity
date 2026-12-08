// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"
#include "DreamCityNightLight.h"
#include "Engine/EngineTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityNight.generated.h"

class ADirectionalLight;
class UDreamCityData;
class UMaterialParameterCollection;
class UPostProcessComponent;
class UPointLightComponent;
class USpotLightComponent;
class UPrimitiveComponent;

/** Whether a city's night lights its street lamps with MegaLights: asked not to; asked to and the renderer can; asked to and it
 *  cannot here, lit as it is without; asked to and it can, but the level's own post-process turns MegaLights off where the
 *  view is, lit as without too. */
UENUM()
enum class EDreamCityMegaLights : uint8
{
	Off,
	On,
	Unsupported,
	Overruled,
};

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

	/** Whether the clock follows a game's time source: then the night goes by the clock, not by the level's sun. */
	virtual bool IsClockDriven() const
	{
		return false;
	}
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

	/** The collection's factors of the light the shops, the windows and the street lamps give at night: a city's
	 *  FDreamCityNightLight, 1 where none says. */
	inline const FName ShopGlowParameter(TEXT("ShopGlow"));
	inline const FName WindowGlowParameter(TEXT("WindowGlow"));
	inline const FName LampGlowParameter(TEXT("LampGlow"));

	/** What a library material's NightGroup says what it lights at night is: a window -- a shop's front where its window light
	 *  says so (FDreamCityGrammarInstance::Light) -- a street lamp, or a shop's sign, screen or lightbox. */
	inline constexpr float WindowGroup = 0.0f;
	inline constexpr float LampGroup = 1.0f;
	inline constexpr float ShopGroup = 2.0f;

	/** The factor of Light a piece lit at night gives its light by: Lamps for a lamp, Shops for a shop's sign and a shop's front,
	 *  Windows for any other window. */
	DREAMCITYELEMENTS_API float GlowOf(const FDreamCityNightLight& Light, float Group, const FVector3f& WindowLight);

	/** The same as material code: with inputs Group, Light (float3), ShopGlow, WindowGlow and LampGlow it returns the factor. */
	DREAMCITYELEMENTS_API FString GlowCode();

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

	/**
	 * Whether a window of Light (FDreamCityGrammarInstance::Light), Rise cm over its building's foot, is lit at Hour, as the
	 * materials light it (Life.md, Windows and signs); false for no window.
	 * - A home's by its household, Light.Z (DreamCity::Windows::HouseholdOf): the routine it keeps drawn from it by the library's
	 *   shares, and lit while that routine has it at home with its lights on (RoutineHomeShare), every window of it at once.
	 * - A shop's front whose Light.Z is its shop's hours (DreamCity::Life::HoursCode, 1 and up): all of it while the shop is open,
	 *   and a tenth of the shut ones', by its building's random; one whose Light.Z is under 1, a city baked before, as the table.
	 * - A shop's sign that keeps its shop's hours (Light.X 0, Light.Z its hours): lit while the shop is open, and half of them
	 *   all night, by Light.Y.
	 * - Any other window as the table has it.
	 * With bShopsAlwaysOpen, every shop's sign and front that keeps its shop's hours as while it is open (Life.md, Ambience).
	 */
	DREAMCITYELEMENTS_API bool WindowLit(const FVector3f& Light, float Rise, double Hour, bool bShopsAlwaysOpen = false);

	/** The library's routines' shares, Worker, Student, Idler, Staff, Nightowl, NightShift, as a home's windows go by them; and
	 *  the share of the homes of each whose lights are on at Hour. */
	DREAMCITYELEMENTS_API TConstArrayView<float> RoutineShares();
	DREAMCITYELEMENTS_API float RoutineHomeShare(int32 Routine, double Hour);

	/** The colour it is lit in, linear: warm in a home, nearly white in a shop, cool in an office, as its building's random
	 *  leans; white for no window. */
	DREAMCITYELEMENTS_API FLinearColor WindowColour(const FVector3f& Light);

	/** The same as material code, for a Custom node: WindowLitCode with inputs Light (float3), Rise and Hour returns 1 where the
	 *  window is lit, else 0, and -1 for no window; WindowColourCode with inputs Light and NightColour returns its colour, and
	 *  NightColour for no window. With bAlwaysOpenInput, WindowLitCode takes an input ShopsAlwaysOpen too -- the collection's
	 *  DreamCity::Ambience::ShopsAlwaysOpenParameter -- and above 0.5 lights the shops' signs and fronts as WindowLit does with
	 *  bShopsAlwaysOpen. */
	DREAMCITYELEMENTS_API FString WindowLitCode(bool bAlwaysOpenInput = false);
	DREAMCITYELEMENTS_API FString WindowColourCode();

	/** A home's household's random as material code, for a Custom node (DreamCity::Windows::HouseholdRandom, the formula there):
	 *  inputs BuildingRandom, Rise and Location (float3, the city's, cm); returns it. In floats where the CPU's divides in
	 *  doubles: the same but a window on the very line between two floors or two 8 m of the plan. */
	DREAMCITYELEMENTS_API FString HouseholdCode();

	/** The light a spot light of Candelas sends out, lumens: full within InnerDegrees of its axis, fading as the engine fades
	 *  it -- the square of how far between the two cones' cosines -- to none at OuterDegrees: 2 pi (1 - cos inner + (cos inner
	 *  - cos outer) / 3) times its candelas. */
	DREAMCITYELEMENTS_API double SpotFlux(double Candelas, double InnerDegrees, double OuterDegrees);

	/** The indices of the Count points nearest From, no farther than Reach, nearest first: how far across the ground, X and Y,
	 *  so that From high over the points is as near them as From among them. Looking along Facing, where it is given: those
	 *  before From, or no farther behind it than Behind, first, nearest first; then the rest, nearest first. Within, where
	 *  given, is set to how many are within Reach, those left out by Count with them. */
	DREAMCITYELEMENTS_API TArray<int32> Nearest(TConstArrayView<FVector> Points, const FVector& From, int32 Count, double Reach,
		const FVector& Facing = FVector::ZeroVector, double Behind = 0.0, int32* Within = nullptr);

	/** What each city's night in World stands now, a line each: how many street lights and shops' fronts it marks, how many
	 *  lights stand, of them how many over the shops' fronts and how many casting shadows, how many of the street lights and
	 *  of the shops' fronts within reach no light stands at -- left dark by MaxLights, and the shops' by the city's ShopLights
	 *  -- and the MaxLights, Reach and ShadowedLights it stands them by, the console's where it says
	 *  (DreamCity.NightLight.*). DreamCity.NightLight.Report logs it. */
	DREAMCITYELEMENTS_API FString Report(UWorld& World);

	/**
	 * Whether the renderer can light with MegaLights here, as it asks itself for a view (MegaLights::IsEnabled,
	 * Renderer/Private/MegaLights/MegaLights.cpp:531-549), but for what only a view knows -- its post-process settings and
	 * show flags, and whether ray tracing is allowed in it: MegaLights allowed (r.MegaLights.Allowed) and its shaders made for
	 * this platform (ShouldCompileMegaLightsShaders); and rays to trace -- hardware ray tracing on, MegaLights tracing with it
	 * (r.MegaLights.HardwareRayTracing) and the RHI tracing by shaders or, r.MegaLights.HardwareRayTracing.Inline on, inline;
	 * or the project's distance fields, with r.MegaLights.SoftwareRayTracing.Allow on
	 * (MegaLightsRayTracing.cpp:361-382). The console's DreamCity.NightLight.MegaLightsSupported, 0 or 1, says over it.
	 */
	DREAMCITYELEMENTS_API bool CanUseMegaLights();
}

/**
 * What a city sets out by day and packs away by night: every instanced mesh in the world whose pieces are drawn by day
 * alone or by night alone (EDreamCityShown), each shown -- and colliding as it did -- while its time is, hidden and colliding
 * with nothing while it is not. Night falls once the city's Night reaches NightFrom, and lifts once it is down to DayFrom,
 * so a dusk lingering between switches nothing back and forth. A world with no night component in it stays day. Meshes are
 * added as they are drawn (DreamCity::ApplyShown) and taken off as they go.
 *
 * And what a city shows in some of a game's rounds alone (DreamCity::Rounds; Runtime.md, Rounds): shown while the round is
 * one of them, as well as while its time of day is; the first round till a game says another (SetRound).
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityShownSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr double NightFrom = 0.6;
	static constexpr double DayFrom = 0.4;

	/** Shows or hides Component as Shown and the time of day say, and Rounds and the round, now and as they change. */
	void Add(UPrimitiveComponent& Component, EDreamCityShown Shown, uint8 Rounds = 0);
	void Remove(const UPrimitiveComponent* Component);

	/** Has Component collide so: now if it is shown, once it is shown again if it is hidden. */
	void SetCollision(UPrimitiveComponent& Component, ECollisionEnabled::Type Collision);

	/** How dark it is, 0 by day to 1 at night (UDreamCityNightComponent): switches what is shown when night falls or lifts. */
	void SetNight(double Night);

	bool IsNight() const { return bNight; }

	/** The game's round: switches what is shown in some rounds alone. */
	void SetRound(EDreamCityRound Round);

	EDreamCityRound GetRound() const { return Round; }

	/** How many components the last round's switch showed or hid. */
	int32 SwitchedLast() const { return Switched; }

	/** Changes whenever what is shown in some rounds alone does: one such added or taken off, or the round switched. */
	uint32 RoundsRevision() const { return Revision; }

	/** Each component shown in some rounds alone, and whether it is shown now. */
	void ForEachInRounds(TFunctionRef<void(UPrimitiveComponent& Component, uint8 Rounds, bool bShown)> Visit) const;

private:
	struct FShownComponent
	{
		TWeakObjectPtr<UPrimitiveComponent> Component;
		EDreamCityShown Shown = EDreamCityShown::Always;
		uint8 Rounds = 0;
		/** What it collided with while it was shown, to collide with again. */
		ECollisionEnabled::Type Collision = ECollisionEnabled::NoCollision;
		bool bHidden = false;
	};

	/** Shows or hides it as its time and round say; whether that changed it. */
	bool Show(FShownComponent& Entry) const;

	TArray<FShownComponent> Components;
	bool bNight = false;
	EDreamCityRound Round = EDreamCityRound::R1;
	int32 Switched = 0;
	uint32 Revision = 0;
};

/**
 * Lights a city at night: sets the library materials' Hour and Night -- the hour from the sun, from the world's city clock,
 * or as Hour says, and Night from the hour -- and how brightly its shops, windows and street lamps are lit, as the city says
 * (UDreamCityData::NightLight); and, while it is dark, stands a light at each of the street lights and the shops' fronts
 * nearest the view. A city's actor has one; a level whose own day and night sets the collection turns bSetMaterials off and
 * leaves it be.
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
	 *  it; else as set. Where the hour is not the clock's, the clock is set to it. The console's DreamCity.Hour, 0 or more,
	 *  is the hour over all of these; and DreamCity.NightLight.Shops, .Windows and .Lamps scale the city's light of each. */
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

	/** How many lights near the view shed light at once -- the street lamps', and of them as many over the shops' fronts as
	 *  the city says (FDreamCityNightLight::ShopLights) -- 0 for none, the lamps still lit. Those before the view first, and
	 *  those so little behind it their light still falls before it: the rest only while there are lights to spare. 256 with
	 *  Reach's 500 m light every lamp of a town of a few hundred, some 300 m across, from anywhere over it; a city of
	 *  thousands its nearest 256. The console's DreamCity.NightLight.MaxLights, .Shadowed and .Reach, 0 or more, stand over
	 *  this, ShadowedLights and Reach in every city, to weigh what its lights cost; DreamCity.NightLight.Report says what
	 *  each stands, and how many within reach it leaves dark. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 1024))
	int32 MaxLights = 256;

	/** How many of the street lights, the nearest the view, cast shadows; 0 for none. Each that does costs a shadow of its own. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 64))
	int32 ShadowedLights = 0;

	/**
	 * Light the street lamps with MegaLights where the renderer can (DreamCity::Night::CanUseMegaLights): the world's MegaLights
	 * turned on, whatever the project says, by a post-process of the city's own, unbound and below every other, and then as
	 * many lights as MegaLightsMaxLights, every street lamp's casting a traced shadow, at a cost much the same however many
	 * there are; the shops' cast none. The level's own post-process volumes have their say: where the one the renderer heeds
	 * last at the view turns MegaLights off, the city follows it. Where the renderer cannot, or the level turns them off, the
	 * lamps are lit as they are without: MaxLights, ShadowedLights. The console's DreamCity.NightLight.MegaLights, 0 or 1, says
	 * over it in every city.
	 */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night")
	bool bMegaLights = true;

	/** How many lights near the view shed light at once with MegaLights, over MaxLights: what they cost the game thread grows
	 *  with them, what they cost the GPU much less. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 4096))
	int32 MegaLightsMaxLights = 1024;

	/** How far from the view a street light or a shop's front's sheds light, cm, across the ground: a view high over the city
	 *  as near its lamps as one on its streets. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 50000.0f;

	/** Each light shines straight down from its lamp in a cone, as a street lamp's head does: full within InnerConeAngle of
	 *  straight down, fading to none at OuterConeAngle, so the ground under each lamp has a pool of light of its own. A light
	 *  whose point said how it shines (FDreamCityLampLight) shines so instead: in its own cone, or all round from a light that
	 *  is no spot, as far and as bright as it said; what it did not say, as these say. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, ClampMax = 80, Units = "Degrees"))
	float InnerConeAngle = 20.0f;

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 1, ClampMax = 89, Units = "Degrees"))
	float OuterConeAngle = 45.0f;

	/** Each street light's light at night: its colour, its brightness down its cone -- times the city's Lamps -- and how far
	 *  it reaches. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night")
	FLinearColor LightColour = FLinearColor(1.0f, 0.78f, 0.55f);

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "Candela"))
	float Intensity = 2700.0f;

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "cm"))
	float Radius = 2600.0f;

	/** Each light over a shop's front at night (a building's point("light")): warmer, dimmer and nearer than a street light's,
	 *  its brightness times the city's Shops. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Night")
	FLinearColor ShopLightColour = FLinearColor(1.0f, 0.70f, 0.42f);

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "Candela"))
	float ShopIntensity = 1500.0f;

	UPROPERTY(EditAnywhere, Category = "Dream City|Night", meta = (ClampMin = 0, Units = "cm"))
	float ShopRadius = 1000.0f;

	/** How often the lights are moved to the street lights nearest the view, seconds. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Night", meta = (ClampMin = 0.05))
	float Interval = 0.25f;

	/** The street lights -- a street profile's point("light") -- and the lights over the shops' fronts -- a building's -- in the
	 *  city's space, as the city's data marks them; read again when the data changes. */
	const TArray<FVector>& StreetLights() const { return Lights; }
	const TArray<FVector>& ShopLights() const { return ShopFronts; }

	/** How each of StreetLights and ShopLights shines, by the same index, as its point said. */
	const TArray<FDreamCityLampLight>& StreetLightLooks() const { return LightLooks; }
	const TArray<FDreamCityLampLight>& ShopLightLooks() const { return ShopLooks; }

	/** Puts a light point of the city's off -- its lamp knocked over -- or on again, by its identity: no light stands at it while
	 *  it is off, from the lights' next move on. */
	void SetPointOff(const FDreamCityId& Point, bool bOff);
	bool IsPointOff(const FDreamCityId& Point) const
	{
		return OffPoints.Contains(Point);
	}

	/** Whether the lights were last moved lit with MegaLights, asked not to, asked to where the renderer could not, or turned
	 *  off by the level; and the level's volume that turned them off, by its actor's name and its own. */
	EDreamCityMegaLights MegaLightsLit() const { return MegaLit; }
	const FString& MegaLightsOverruledBy() const { return OverruledBy; }

	/** The spot light standing at a street light or a shop's front, by its index among StreetLights or ShopLights; null where
	 *  none does, or the light there shines all round. A lamp keeps its light for as long as it is among those lit: a light
	 *  never moves from one lamp to another. */
	const USpotLightComponent* LightAtStreetLight(int32 Index) const;
	const USpotLightComponent* LightAtShopLight(int32 Index) const;

	/** The light standing at a street light or a shop's front, of either kind: a spot where it shines down, a light all round
	 *  where it shines Round. */
	const UPointLightComponent* LampLightAtStreetLight(int32 Index) const;
	const UPointLightComponent* LampLightAtShopLight(int32 Index) const;

	/** The lights standing now, and how many of them are over the shops' fronts. */
	int32 LightsShown() const { return Shown; }
	int32 ShopLightsShown() const { return ShopsShown; }
	int32 ShadowedLightsShown() const { return ShadowsShown; }

	/** How many of the street lights and of the shops' fronts were within Reach when the lights were last moved, those no light
	 *  stood at with them; none by day. */
	int32 StreetLightsWithin() const { return StreetsWithin; }
	int32 ShopLightsWithin() const { return ShopsWithin; }

	/** Reads Night and moves the lights, as a tick does when Interval has passed; View in the world, and the way it looks
	 *  (Facing, in the world; none, every way alike). Sets out or packs away what the city shows by day or by night alone
	 *  (UDreamCityShownSubsystem), as dark as it is: the collection's Night where something else sets it. */
	void Refresh(const FVector& View, const FVector& Facing = FVector::ZeroVector);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnUnregister() override;

private:
	/** The lights made: spots, for the lamps that shine down, and lights all round, for those that shine Round. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPointLightComponent>> Pool;

	/** Which light of Pool stands at each lamp lit -- a street light by its index, a shop's front by StreetLights' count and
	 *  its index -- and the lights of Pool standing at none, the spots and the lights all round apart. */
	TMap<int32, int32> StandingAt;
	TArray<int32> Free;
	TArray<int32> FreeRound;

	/** The post-process turning the world's MegaLights on while the city lights with them. */
	UPROPERTY(Transient)
	TObjectPtr<UPostProcessComponent> MegaLightsVolume;

	EDreamCityMegaLights MegaLit = EDreamCityMegaLights::Off;
	FString OverruledBy;

	/** Takes every light off its lamp. */
	void LetGo();

	UPROPERTY(Transient)
	TObjectPtr<UMaterialParameterCollection> Collection;

	TWeakObjectPtr<const UDreamCityData> LightsOf;
	int32 PointsRead = 0;
	TArray<FVector> Lights;
	TArray<FVector> ShopFronts;
	TArray<FDreamCityLampLight> LightLooks;
	TArray<FDreamCityLampLight> ShopLooks;

	/** The points each of Lights and ShopFronts is, by the same index; and those off. */
	TArray<FDreamCityId> LightIds;
	TArray<FDreamCityId> ShopIds;
	TSet<FDreamCityId> OffPoints;

	/** The lot each of ShopFronts lights the front of: its shop gives it light only while open (DreamCity::Life::IsOpen). */
	TArray<FDreamCityId> ShopLots;
	int32 Shown = 0;
	int32 ShopsShown = 0;
	int32 ShadowsShown = 0;
	int32 StreetsWithin = 0;
	int32 ShopsWithin = 0;

	/** How brightly the collection was last set to light the shops, the windows and the lamps; none before. */
	TOptional<FDreamCityNightLight> GlowSet;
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
