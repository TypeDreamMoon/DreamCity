// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNight.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SpotLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Interfaces/Interface_PostProcessVolume.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "RenderUtils.h"
#include "RHIGlobals.h"
#include "SceneManagement.h"

namespace DreamCityNightPrivate
{
	/** The hour every city's night is at where 0 or more, whatever its sun and clock say, the clock held to it: to look at a city
	 *  by an hour of its night. */
	TAutoConsoleVariable<float> CVarHour(TEXT("DreamCity.Hour"), -1.0f,
		TEXT("The hour, 0 to 24, every city's night is at, its clock held to it, whatever its sun says; -1, as its sun and clock say."));

	/** Factors of each city's own of its shops', windows' and street lamps' light at night: 0 to look at the others alone. */
	TAutoConsoleVariable<float> CVarShops(TEXT("DreamCity.NightLight.Shops"), 1.0f,
		TEXT("A factor of each city's shops' light at night -- their fronts, signs, screens and lights -- over its own: 0 for none."));
	TAutoConsoleVariable<float> CVarWindows(TEXT("DreamCity.NightLight.Windows"), 1.0f,
		TEXT("A factor of each city's windows' light at night over its own: 0 for none."));
	TAutoConsoleVariable<float> CVarLamps(TEXT("DreamCity.NightLight.Lamps"), 1.0f,
		TEXT("A factor of each city's street lamps' light at night -- their lenses, columns and lights -- over its own: 0 for none."));

	/** Over each city's own, to weigh what its lights cost: how many near the view shed light, how far from it, and how many
	 *  of the street lights cast shadows; -1, as each city's night says. */
	TAutoConsoleVariable<int32> CVarMaxLights(TEXT("DreamCity.NightLight.MaxLights"), -1,
		TEXT("How many lights near the view shed light at once in every city, over its own MaxLights, up to 4096; -1, as each city's says."));
	TAutoConsoleVariable<float> CVarReach(TEXT("DreamCity.NightLight.Reach"), -1.0f,
		TEXT("How far from the view across the ground a street light sheds light in every city, cm, over its own Reach; -1, as each city's says."));
	TAutoConsoleVariable<int32> CVarShadowed(TEXT("DreamCity.NightLight.Shadowed"), -1,
		TEXT("How many of the street lights nearest the view cast shadows in every city, over its own ShadowedLights; -1, as each city's says."));

	/** Over each city's own: whether its street lamps are lit with MegaLights; and whether the renderer can, over what it says. */
	TAutoConsoleVariable<int32> CVarMegaLights(TEXT("DreamCity.NightLight.MegaLights"), -1,
		TEXT("Whether every city lights its street lamps with MegaLights where the renderer can, over its own bMegaLights: 0 no, 1 yes; -1, as each city's says."));
	TAutoConsoleVariable<int32> CVarMegaLightsSupported(TEXT("DreamCity.NightLight.MegaLightsSupported"), -1,
		TEXT("Whether the renderer can light with MegaLights, over what it says of itself: 0 no, 1 yes; -1, as it says."));

	/** What each city's night stands now, into the log. */
	FAutoConsoleCommandWithWorld CommandReport(TEXT("DreamCity.NightLight.Report"),
		TEXT("Says, of each city in the world, how many street lights and shops' fronts it marks, and how many lights stand now: how many over the shops' fronts, how many casting shadows, and how many within reach it leaves dark."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			if (World)
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s"), *DreamCity::Night::Report(*World));
			}
		}));

	int32 MaxLightsOf(const UDreamCityNightComponent& Night, const bool bMegaLit)
	{
		const int32 Said = CVarMaxLights.GetValueOnGameThread();
		return Said >= 0 ? FMath::Min(Said, 4096) : bMegaLit ? Night.MegaLightsMaxLights : Night.MaxLights;
	}

	bool MegaLightsAskedOf(const UDreamCityNightComponent& Night)
	{
		const int32 Said = CVarMegaLights.GetValueOnGameThread();
		return Said >= 0 ? Said != 0 : Night.bMegaLights;
	}

	/**
	 * Whether the level's own post-process volumes turn MegaLights off at View, as the renderer heeds them for a view there
	 * (DoPostProcessVolume, Engine/Private/World.cpp:10697-10752; SET_PP(bMegaLights), Engine/Private/SceneView.cpp:1717):
	 * in the order it blends them, lowest priority first, each enabled one that says -- an unbound one by its blend weight, a
	 * bound one by that weighed down by how far View is from it within its blend radius, none beyond -- says over the one
	 * before, and the last to say has its way; Ours left out. OutBy names that one, by its actor's name and its own.
	 */
	bool LevelTurnsOffMegaLights(UWorld& World, const FVector& View, const UPostProcessComponent* Ours, FString& OutBy)
	{
		const IInterface_PostProcessVolume* Own = Ours;
		const IInterface_PostProcessVolume* Last = nullptr;
		bool bOn = true;
		for (IInterface_PostProcessVolume& Volume : World.GetPostProcessVolumeIterator())
		{
			const FPostProcessVolumeProperties Properties = Volume.GetProperties();
			if (&Volume == Own || !Properties.bIsEnabled || !Properties.Settings || !Properties.Settings->bOverride_bMegaLights)
			{
				continue;
			}
			float Weight = FMath::Clamp(Properties.BlendWeight, 0.0f, 1.0f);
			if (!Properties.bIsUnbound)
			{
				float Distance = 0.0f;
				Volume.EncompassesPoint(View, 0.0f, &Distance);
				if (Distance < 0.0f || Distance > Properties.BlendRadius)
				{
					Weight = 0.0f;
				}
				else if (Properties.BlendRadius >= 1.0f)
				{
					Weight *= 1.0f - Distance / Properties.BlendRadius;
				}
			}
			if (Weight > 0.0f)
			{
				Last = &Volume;
				bOn = Properties.Settings->bMegaLights;
			}
		}
		if (!Last || bOn)
		{
			return false;
		}
		const UObject* Object = Cast<const UObject>(Last);
		const UActorComponent* Component = Cast<UActorComponent>(Object);
		const AActor* Actor = Component ? Component->GetOwner() : Cast<AActor>(Object);
		OutBy = Actor && Component ? FString::Printf(TEXT("%s.%s"), *Actor->GetActorNameOrLabel(), *Component->GetName())
			: Actor ? Actor->GetActorNameOrLabel() : GetNameSafe(Object);
		return true;
	}

	/** A console variable's whole value, or Otherwise where there is none of the name. */
	int32 ValueOf(const TCHAR* Name, const int32 Otherwise)
	{
		const IConsoleVariable* Variable = IConsoleManager::Get().FindConsoleVariable(Name);
		return Variable ? Variable->GetInt() : Otherwise;
	}

	double ReachOf(const UDreamCityNightComponent& Night)
	{
		const float Said = CVarReach.GetValueOnGameThread();
		return Said >= 0.0f ? Said : Night.Reach;
	}

	int32 ShadowedOf(const UDreamCityNightComponent& Night)
	{
		const int32 Said = CVarShadowed.GetValueOnGameThread();
		return Said >= 0 ? Said : Night.ShadowedLights;
	}

	/** The share of a use's windows lit at each hour, 0 to 24, an hour apart: what the materials' code is written from too. */
	constexpr float HomeShare[25] = { 0.30f, 0.18f, 0.11f, 0.08f, 0.07f, 0.09f, 0.20f, 0.35f, 0.20f, 0.10f, 0.08f, 0.08f, 0.10f, 0.08f, 0.08f, 0.10f,
		0.15f, 0.30f, 0.50f, 0.66f, 0.72f, 0.70f, 0.60f, 0.45f, 0.30f };
	constexpr float ShopShare[25] = { 0.04f, 0.04f, 0.04f, 0.04f, 0.04f, 0.04f, 0.04f, 0.04f, 0.10f, 0.30f, 0.97f, 0.97f, 0.97f, 0.97f, 0.97f, 0.97f,
		0.97f, 0.97f, 0.97f, 0.97f, 0.97f, 0.97f, 0.55f, 0.08f, 0.04f };
	constexpr float OfficeShare[25] = { 0.03f, 0.03f, 0.02f, 0.02f, 0.02f, 0.03f, 0.08f, 0.30f, 0.75f, 0.88f, 0.90f, 0.90f, 0.85f, 0.88f, 0.90f, 0.90f,
		0.88f, 0.75f, 0.45f, 0.20f, 0.10f, 0.07f, 0.05f, 0.04f, 0.03f };
	constexpr float OtherShare[25] = { 0.18f, 0.11f, 0.07f, 0.05f, 0.04f, 0.05f, 0.12f, 0.21f, 0.12f, 0.06f, 0.05f, 0.05f, 0.06f, 0.05f, 0.05f, 0.06f,
		0.09f, 0.18f, 0.30f, 0.40f, 0.43f, 0.42f, 0.36f, 0.27f, 0.18f };
	/** And of an office's floors lit whole after its day. */
	constexpr float Overtime[25] = { 0.04f, 0.03f, 0.02f, 0.01f, 0.01f, 0.01f, 0.01f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
		0.0f, 0.0f, 0.20f, 0.25f, 0.22f, 0.18f, 0.14f, 0.08f, 0.04f };

	/**
	 * A home's windows are lit by its household (DreamCity::Windows::HouseholdOf): its routine drawn from its random by the
	 * library's shares (DreamCity::Life::LibraryDefault) -- Worker, Student, Idler, Staff, Nightowl, NightShift -- and lit while
	 * its routine has it at home with its lights on, the share of each routine's homes so at each hour below. Each table is
	 * weighted so that all of them together, by their shares, light as many homes' windows as HomeShare does.
	 */
	constexpr int32 Routines = 6;
	constexpr float HomeRoutineShares[Routines] = { 0.45f, 0.10f, 0.20f, 0.10f, 0.10f, 0.05f };
	constexpr float RoutineHome[Routines][25] = {
		{ 0.1839f, 0.0681f, 0.034f, 0.0249f, 0.0314f, 0.0866f, 0.3022f, 0.503f, 0.2052f, 0.0353f, 0.0287f, 0.0271f, 0.0383f, 0.0244f, 0.0218f, 0.0296f,
			0.0477f, 0.1679f, 0.4889f, 0.7578f, 0.8503f, 0.8014f, 0.6399f, 0.3843f, 0.1839f },
		{ 0.122f, 0.045f, 0.022f, 0.025f, 0.031f, 0.069f, 0.302f, 0.458f, 0.103f, 0.023f, 0.028f, 0.027f, 0.025f, 0.024f, 0.022f, 0.049f,
			0.237f, 0.505f, 0.651f, 0.811f, 0.85f, 0.748f, 0.48f, 0.274f, 0.122f },
		{ 0.245f, 0.114f, 0.056f, 0.037f, 0.047f, 0.069f, 0.081f, 0.183f, 0.256f, 0.234f, 0.212f, 0.203f, 0.255f, 0.18f, 0.162f, 0.197f,
			0.285f, 0.505f, 0.651f, 0.757f, 0.797f, 0.748f, 0.587f, 0.439f, 0.245f },
		{ 0.612f, 0.454f, 0.224f, 0.124f, 0.079f, 0.087f, 0.101f, 0.229f, 0.154f, 0.058f, 0.042f, 0.041f, 0.038f, 0.036f, 0.032f, 0.03f,
			0.028f, 0.056f, 0.087f, 0.108f, 0.159f, 0.321f, 0.587f, 0.713f, 0.612f },
		{ 0.918f, 0.738f, 0.561f, 0.434f, 0.315f, 0.173f, 0.05f, 0.046f, 0.051f, 0.058f, 0.071f, 0.136f, 0.191f, 0.18f, 0.162f, 0.197f,
			0.237f, 0.393f, 0.543f, 0.649f, 0.744f, 0.802f, 0.853f, 0.878f, 0.918f },
		{ 0.061f, 0.057f, 0.056f, 0.062f, 0.079f, 0.087f, 0.05f, 0.275f, 0.513f, 0.468f, 0.212f, 0.136f, 0.127f, 0.18f, 0.324f, 0.394f,
			0.427f, 0.561f, 0.434f, 0.216f, 0.053f, 0.053f, 0.053f, 0.055f, 0.061f },
	};

	/** The routine a household of Random keeps: the first whose shares so far pass it. */
	int32 RoutineOf(const float Random)
	{
		float Passed = 0.0f;
		for (int32 Routine = 0; Routine < Routines - 1; ++Routine)
		{
			Passed += HomeRoutineShares[Routine];
			if (Random < Passed)
			{
				return Routine;
			}
		}
		return Routines - 1;
	}

	/** Of the shops whose hours a sign keeps (FDreamCityGrammarInstance::Light), the share whose signs stay lit while they are
	 *  shut, as their random says; and of their fronts, the share whose windows keep a light on. */
	constexpr float SignsLitShut = 0.5f;
	constexpr float FrontsLitShut = 0.1f;

	/** The colours a window is lit in, linear: about 2700 K, 3200 K, a warm white and about 5000 K. */
	const FLinearColor Warm(1.0f, 0.55f, 0.25f);
	const FLinearColor Soft(1.0f, 0.70f, 0.42f);
	const FLinearColor White(1.0f, 0.86f, 0.70f);
	const FLinearColor Cool(0.78f, 0.88f, 1.0f);

	/** Hour as the hour of a day, 0 up to 24. */
	double DayHour(const double Hour)
	{
		const double Day = FMath::Fmod(Hour, 24.0);
		return Day < 0.0 ? Day + 24.0 : Day;
	}

	float AtHour(const float (&Table)[25], const float Hour)
	{
		const int32 At = FMath::Min(FMath::FloorToInt32(Hour), 23);
		const float T = Hour - static_cast<float>(At);
		return Table[At] + (Table[At + 1] - Table[At]) * T;
	}

	/** A 32-bit integer hash (PCG's), as the materials' code has it. */
	uint32 Hash(const uint32 Value)
	{
		const uint32 State = Value * 747796405u + 2891336453u;
		const uint32 Word = ((State >> ((State >> 28u) + 4u)) ^ State) * 277803737u;
		return (Word >> 22u) ^ Word;
	}

	FString Table(const TCHAR* Name, const float (&Values)[25])
	{
		FString Out = FString::Printf(TEXT("    const float %s[25] = { "), Name);
		for (int32 Index = 0; Index < 25; ++Index)
		{
			Out += FString::Printf(TEXT("%s%.9g"), Index > 0 ? TEXT(", ") : TEXT(""), Values[Index]);
		}
		return Out + TEXT(" };\n");
	}

	FString Colour(const FLinearColor& Colour)
	{
		return FString::Printf(TEXT("float3(%.9g, %.9g, %.9g)"), Colour.R, Colour.G, Colour.B);
	}

	/** The worlds' clocks, by world: the game thread's alone. */
	TMap<const UWorld*, IDreamCityClock*>& Clocks()
	{
		static TMap<const UWorld*, IDreamCityClock*> Map;
		return Map;
	}
}

namespace DreamCity::Night
{
	double FromSunElevation(const double Elevation)
	{
		const double T = FMath::Clamp((SunsetBegins - Elevation) / (SunsetBegins - NightFalls), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double ElevationAt(const double Hour)
	{
		using namespace DreamCityNightPrivate;
		return 90.0 - FMath::Abs(DayHour(Hour) - 12.0) * 15.0;
	}

	double FromHour(const double Hour)
	{
		return FromSunElevation(ElevationAt(Hour));
	}

	double HourFromSun(const double Elevation, const bool bAfternoon)
	{
		const double FromNoon = (90.0 - FMath::Clamp(Elevation, -90.0, 90.0)) / 15.0;
		return bAfternoon ? 12.0 + FromNoon : 12.0 - FromNoon;
	}

	IDreamCityClock* ClockOf(const UWorld* World)
	{
		using namespace DreamCityNightPrivate;
		IDreamCityClock* const* Found = World ? Clocks().Find(World) : nullptr;
		return Found ? *Found : nullptr;
	}

	void SetClock(const UWorld* World, IDreamCityClock* Clock)
	{
		using namespace DreamCityNightPrivate;
		if (!World)
		{
			return;
		}
		if (Clock)
		{
			Clocks().Add(World, Clock);
		}
		else
		{
			Clocks().Remove(World);
		}
	}

	float WindowShare(const float Use, const double Hour)
	{
		using namespace DreamCityNightPrivate;
		const float At = static_cast<float>(DayHour(Hour));
		return Use < 1.5f ? AtHour(HomeShare, At) : Use < 2.5f ? AtHour(ShopShare, At) : Use < 3.5f ? AtHour(OfficeShare, At) : AtHour(OtherShare, At);
	}

	float OvertimeShare(const double Hour)
	{
		using namespace DreamCityNightPrivate;
		return AtHour(Overtime, static_cast<float>(DayHour(Hour)));
	}

	float RoutineHomeShare(const int32 Routine, const double Hour)
	{
		using namespace DreamCityNightPrivate;
		return AtHour(RoutineHome[FMath::Clamp(Routine, 0, Routines - 1)], static_cast<float>(DayHour(Hour)));
	}

	TConstArrayView<float> RoutineShares()
	{
		return DreamCityNightPrivate::HomeRoutineShares;
	}

	bool WindowLit(const FVector3f& Light, const float Rise, const double Hour, const bool bShopsAlwaysOpen)
	{
		using namespace DreamCityNightPrivate;
		// A shop's sign keeping its shop's hours: lit while it is open -- at every hour where every shop is -- and some all night.
		if (Light.X < 0.5f)
		{
			return Light.Z >= 1.0f && (bShopsAlwaysOpen || DreamCity::Life::IsOpenAt(static_cast<uint32>(Light.Z + 0.5f), Hour) || Light.Y < SignsLitShut);
		}
		// A piece shown by its shop's hours is no window (DreamCity::Life::ShownAt).
		if (Light.X >= 4.5f)
		{
			return false;
		}
		// A home's, by its household's routine: of those of the routine, the household's own random under the share at home.
		if (Light.X < 1.5f)
		{
			const float Random = static_cast<float>(static_cast<double>(Hash(static_cast<uint32>(Light.Z * 16777216.0f))) / 4294967296.0);
			return Random < AtHour(RoutineHome[RoutineOf(Light.Z)], static_cast<float>(DayHour(Hour)));
		}
		// A shop's front keeping its shop's hours: all of it while it is open, some of the shut ones' still.
		if (Light.X < 2.5f && Light.Z >= 1.0f)
		{
			return bShopsAlwaysOpen || DreamCity::Life::IsOpenAt(static_cast<uint32>(Light.Z + 0.5f), Hour) || FMath::Frac(Light.Y * 97.0f) < FrontsLitShut;
		}
		if (Light.Z < WindowShare(Light.X, Hour))
		{
			return true;
		}
		if (Light.X < 2.5f || Light.X >= 3.5f)
		{
			return false;
		}
		// An office's floor lit whole: its random of its building's and its floor's.
		const uint32 Building = static_cast<uint32>(Light.Y * 16777216.0f);
		const uint32 Floor = static_cast<uint32>(FMath::Max(FMath::FloorToFloat(Rise / static_cast<float>(StoreyHeight)), 0.0f));
		const float Random = static_cast<float>(static_cast<double>(Hash(Building ^ (Floor * 2654435769u))) / 4294967296.0);
		return Random < OvertimeShare(Hour);
	}

	FLinearColor WindowColour(const FVector3f& Light)
	{
		using namespace DreamCityNightPrivate;
		if (Light.X < 0.5f)
		{
			return FLinearColor::White;
		}
		const float Lean = Light.Y;
		return Light.X < 1.5f ? FMath::Lerp(Warm, Soft, Lean) : Light.X < 2.5f ? FMath::Lerp(Soft, White, Lean) : Light.X < 3.5f ? FMath::Lerp(White, Cool, Lean)
			: FMath::Lerp(Warm, White, Lean);
	}

	FString WindowLitCode(const bool bAlwaysOpenInput)
	{
		using namespace DreamCityNightPrivate;
		// As WindowLit: the same tables, the same hash, in floats and 32-bit integers; a shop open at every hour where every
		// shop is.
		FString Code = TEXT(
			"float WindowLit = -1.0;\n"
			"float wlHour = fmod(Hour, 24.0);\n"
			"wlHour = wlHour < 0.0 ? wlHour + 24.0 : wlHour;\n"
			"bool wlOpen = false;\n"
			"if (Light.z >= 1.0)\n"
			"{\n"
			"    uint wlCode = (uint)(Light.z + 0.5);\n"
			"    for (uint wlSpan = 0u; wlSpan < 2u; ++wlSpan)\n"
			"    {\n"
			"        uint wlPart = wlCode >> (wlSpan * 12u);\n"
			"        uint wlHalves = (wlPart >> 7u) & 31u;\n"
			"        if (wlHalves > 0u)\n"
			"        {\n"
			"            float wlFrom = (float)(wlPart & 127u) * 0.25;\n"
			"            float wlLength = wlHalves == 31u ? 24.0 : (float)wlHalves * 0.5;\n"
			"            float wlSince = wlHour - wlFrom;\n"
			"            wlSince -= floor(wlSince / 24.0) * 24.0;\n"
			"            wlOpen = wlSince < wlLength ? true : wlOpen;\n"
			"        }\n"
			"    }\n");
		if (bAlwaysOpenInput)
		{
			Code += TEXT("    wlOpen = wlOpen || ShopsAlwaysOpen > 0.5;\n");
		}
		Code += TEXT(
			"}\n"
			"if (Light.x < 0.5 && Light.z >= 1.0)\n"
			"{\n");
		Code += FString::Printf(TEXT("    WindowLit = wlOpen || Light.y < %.9g ? 1.0 : 0.0;\n"), SignsLitShut);
		Code += TEXT("}\nelse if (Light.x >= 0.5 && Light.x < 4.5)\n{\n");
		for (int32 Routine = 0; Routine < Routines; ++Routine)
		{
			Code += Table(*FString::Printf(TEXT("Routine%d"), Routine), RoutineHome[Routine]);
		}
		Code += Table(TEXT("Shop"), ShopShare);
		Code += Table(TEXT("Office"), OfficeShare);
		Code += Table(TEXT("Other"), OtherShare);
		Code += Table(TEXT("Overtime"), Overtime);
		Code += TEXT(
			"    int i = min((int)floor(wlHour), 23);\n"
			"    float t = wlHour - (float)i;\n"
			"    bool lit = false;\n"
			"    if (Light.x < 1.5)\n"
			"    {\n"
			"        uint home = (uint)(Light.z * 16777216.0);\n"
			"        uint homeState = home * 747796405u + 2891336453u;\n"
			"        uint homeWord = ((homeState >> ((homeState >> 28u) + 4u)) ^ homeState) * 277803737u;\n"
			"        float homeRandom = (float)((homeWord >> 22u) ^ homeWord) / 4294967296.0;\n");
		// The routine by the shares passed so far, as RoutineOf.
		float Passed = 0.0f;
		for (int32 Routine = 0; Routine < Routines; ++Routine)
		{
			Passed += HomeRoutineShares[Routine];
			const FString Share = FString::Printf(TEXT("lerp(Routine%d[i], Routine%d[i + 1], t)"), Routine, Routine);
			if (Routine == 0)
			{
				Code += FString::Printf(TEXT("        float homeShare = %s;\n"), *Share);
			}
			else
			{
				Code += FString::Printf(TEXT("        homeShare = Light.z >= %.9g ? %s : homeShare;\n"), Passed - HomeRoutineShares[Routine], *Share);
			}
		}
		Code += TEXT(
			"        lit = homeRandom < homeShare;\n"
			"    }\n"
			"    else if (Light.x < 2.5 && Light.z >= 1.0)\n"
			"    {\n");
		Code += FString::Printf(TEXT("        lit = wlOpen || frac(Light.y * 97.0) < %.9g;\n"), FrontsLitShut);
		Code += TEXT(
			"    }\n"
			"    else\n"
			"    {\n"
			"        float share = Light.x < 2.5 ? lerp(Shop[i], Shop[i + 1], t) : Light.x < 3.5 ? lerp(Office[i], Office[i + 1], t) : lerp(Other[i], Other[i + 1], t);\n"
			"        lit = Light.z < share;\n"
			"        if (!lit && Light.x >= 2.5 && Light.x < 3.5)\n"
			"        {\n"
			"            uint building = (uint)(Light.y * 16777216.0);\n"
			"            uint storey = (uint)max(floor(Rise / ");
		Code += FString::Printf(TEXT("%.9g"), static_cast<float>(StoreyHeight));
		Code += TEXT(
			"), 0.0);\n"
			"            uint state = (building ^ (storey * 2654435769u)) * 747796405u + 2891336453u;\n"
			"            uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;\n"
			"            uint hash = (word >> 22u) ^ word;\n"
			"            lit = (float)hash / 4294967296.0 < lerp(Overtime[i], Overtime[i + 1], t);\n"
			"        }\n"
			"    }\n"
			"    WindowLit = lit ? 0.75 + 0.5 * frac((Light.z >= 1.0 ? Light.y : Light.z) * 7.31) : 0.0;\n"
			"}\n");
		return Code;
	}

	FString HouseholdCode()
	{
		// As DreamCity::Windows::HouseholdRandom.
		return TEXT(
			"uint hhB = (uint)(BuildingRandom * 16777216.0);\n"
			"uint hhF = (uint)floor(max(Rise, 0.0) / 320.0);\n"
			"uint hhX = (uint)(int)floor(Location.x / 800.0);\n"
			"uint hhY = (uint)(int)floor(Location.y / 800.0);\n"
			"uint hhH = hhB ^ (hhF * 2654435769u);\n"
			"for (int hhStep = 0; hhStep < 3; ++hhStep)\n"
			"{\n"
			"    uint hhS = hhH * 747796405u + 2891336453u;\n"
			"    uint hhW = ((hhS >> ((hhS >> 28u) + 4u)) ^ hhS) * 277803737u;\n"
			"    hhH = (hhW >> 22u) ^ hhW;\n"
			"    hhH = hhStep == 0 ? hhH ^ (hhX * 2246822519u) : hhStep == 1 ? hhH ^ (hhY * 3266489917u) : hhH;\n"
			"}\n"
			"return (float)(hhH >> 8u) / 16777216.0;\n");
	}

	FString WindowColourCode()
	{
		using namespace DreamCityNightPrivate;
		FString Code = TEXT("float3 WindowColour = NightColour;\nif (Light.x >= 0.5)\n{\n");
		Code += FString::Printf(TEXT("    float3 warm = %s;\n    float3 soft = %s;\n    float3 white = %s;\n    float3 cool = %s;\n"),
			*Colour(Warm), *Colour(Soft), *Colour(White), *Colour(Cool));
		Code += TEXT(
			"    WindowColour = Light.x < 1.5 ? lerp(warm, soft, Light.y) : Light.x < 2.5 ? lerp(soft, white, Light.y)\n"
			"        : Light.x < 3.5 ? lerp(white, cool, Light.y) : lerp(warm, white, Light.y);\n"
			"}\n");
		return Code;
	}

	float GlowOf(const FDreamCityNightLight& Light, const float Group, const FVector3f& WindowLight)
	{
		if (Group >= 1.5f)
		{
			return Light.Shops;
		}
		if (Group >= 0.5f)
		{
			return Light.Lamps;
		}
		return WindowLight.X >= 1.5f && WindowLight.X < 2.5f ? Light.Shops : Light.Windows;
	}

	FString GlowCode()
	{
		// As GlowOf.
		return TEXT(
			"if (Group >= 1.5) { return ShopGlow; }\n"
			"if (Group >= 0.5) { return LampGlow; }\n"
			"return Light.x >= 1.5 && Light.x < 2.5 ? ShopGlow : WindowGlow;\n");
	}

	double SpotFlux(const double Candelas, const double InnerDegrees, const double OuterDegrees)
	{
		const double Outer = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(OuterDegrees, 0.0, 180.0)));
		const double Inner = FMath::Max(FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(InnerDegrees, 0.0, OuterDegrees))), Outer);
		return 2.0 * UE_DOUBLE_PI * ((1.0 - Inner) + (Inner - Outer) / 3.0) * Candelas;
	}

	TArray<int32> Nearest(const TConstArrayView<FVector> Points, const FVector& From, const int32 Count, const double Reach, const FVector& Facing, const double Behind,
		int32* Within)
	{
		struct FNear
		{
			bool bBehind = false;
			double Distance = 0.0;
			int32 Index = INDEX_NONE;
		};
		TArray<FNear> Near;
		const double ReachSquared = Reach * Reach;
		const FVector Along = Facing.GetSafeNormal();
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			// Across the ground: a view high over a street as near its lamps as one on it.
			const double Distance = FVector::DistSquaredXY(Points[Index], From);
			if (Distance <= ReachSquared)
			{
				Near.Add({ !Along.IsZero() && FVector::DotProduct(Points[Index] - From, Along) < -Behind, Distance, Index });
			}
		}
		if (Within)
		{
			*Within = Near.Num();
		}
		Near.Sort([](const FNear& A, const FNear& B)
		{
			return A.bBehind != B.bBehind ? B.bBehind : A.Distance != B.Distance ? A.Distance < B.Distance : A.Index < B.Index;
		});
		TArray<int32> Out;
		for (int32 Index = 0; Index < Near.Num() && Index < Count; ++Index)
		{
			Out.Add(Near[Index].Index);
		}
		return Out;
	}

	FString Report(UWorld& World)
	{
		using namespace DreamCityNightPrivate;
		TArray<FString> Lines;
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			const UDreamCityNightComponent* Night = It->Night.Get();
			if (!Night)
			{
				continue;
			}
			// Of those within reach, those no light stands at: left dark by MaxLights, and the shops' by the city's ShopLights.
			const int32 StreetsStanding = Night->LightsShown() - Night->ShopLightsShown();
			const bool bMegaLit = Night->MegaLightsLit() == EDreamCityMegaLights::On;
			const EDreamCityMegaLights Lit = Night->MegaLightsLit();
			const FString MegaLights = bMegaLit ? FString(TEXT("on")) : Lit == EDreamCityMegaLights::Unsupported ? FString(TEXT("unavailable"))
				: Lit == EDreamCityMegaLights::Overruled ? FString::Printf(TEXT("off by the level's %s"), *Night->MegaLightsOverruledBy()) : FString(TEXT("off"));
			Lines.Add(FString::Printf(TEXT("%s: %d street lights, %d shops' fronts; %d lights standing, %d of them over the shops' fronts, %d casting shadows; ")
				TEXT("left dark within Reach, %d street lights and %d shops' fronts; MegaLights %s, MaxLights %d, Reach %.0f m across the ground, ShadowedLights %s"),
				*It->GetName(), Night->StreetLights().Num(), Night->ShopLights().Num(), Night->LightsShown(), Night->ShopLightsShown(), Night->ShadowedLightsShown(),
				Night->StreetLightsWithin() - StreetsStanding, Night->ShopLightsWithin() - Night->ShopLightsShown(), *MegaLights,
				DreamCityNightPrivate::MaxLightsOf(*Night, bMegaLit), DreamCityNightPrivate::ReachOf(*Night) / 100.0,
				bMegaLit && DreamCityNightPrivate::CVarShadowed.GetValueOnGameThread() < 0 ? TEXT("every street light") : *FString::FromInt(DreamCityNightPrivate::ShadowedOf(*Night))));
		}
		return Lines.IsEmpty() ? FString(TEXT("no city's night in the world")) : FString::Join(Lines, TEXT("\n"));
	}

	bool CanUseMegaLights()
	{
		using namespace DreamCityNightPrivate;
		using namespace DreamCityNightPrivate;
		if (const int32 Said = CVarMegaLightsSupported.GetValueOnGameThread(); Said >= 0)
		{
			return Said != 0;
		}
		// Asked for: allowed, its shaders made for this platform (MegaLights::IsRequested, MegaLights.cpp:531-539).
		if (ValueOf(TEXT("r.MegaLights.Allowed"), 1) == 0 || !ShouldCompileMegaLightsShaders(GMaxRHIShaderPlatform))
		{
			return false;
		}
		// Rays to trace, by hardware or through distance fields (MegaLights::HasRequiredTracingData, MegaLights.cpp:541-544;
		// IsHardwareRayTracingSupported and IsSoftwareRayTracingSupported, MegaLightsRayTracing.cpp:361-382).
		bool bHardware = false;
#if RHI_RAYTRACING
		bHardware = IsRayTracingEnabled() && ValueOf(TEXT("r.MegaLights.HardwareRayTracing"), 1) != 0
			&& (GRHISupportsRayTracingShaders || (GRHISupportsInlineRayTracing && ValueOf(TEXT("r.MegaLights.HardwareRayTracing.Inline"), 1) != 0));
#endif
		const bool bSoftware = DoesProjectSupportDistanceFields() && ValueOf(TEXT("r.MegaLights.SoftwareRayTracing.Allow"), 0) != 0;
		return bHardware || bSoftware;
	}
}

UDreamCityNightComponent::UDreamCityNightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = true;
}

void UDreamCityNightComponent::SetPointOff(const FDreamCityId& Point, const bool bOff)
{
	if (bOff)
	{
		OffPoints.Add(Point);
	}
	else
	{
		OffPoints.Remove(Point);
	}
}

void UDreamCityNightComponent::ReadLights()
{
	// Read again when the city is another, or baked again.
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityData* Data = Owner ? Owner->City.Get() : nullptr;
	const int32 Points = Data ? Data->Points.Num() : 0;
	if (Data == LightsOf.Get() && Points == PointsRead)
	{
		return;
	}
	LightsOf = Data;
	PointsRead = Points;
	// The lamps are others: no light stands at one.
	LetGo();
	Lights.Reset();
	ShopFronts.Reset();
	LightLooks.Reset();
	ShopLooks.Reset();
	LightIds.Reset();
	ShopIds.Reset();
	ShopLots.Reset();
	for (const FDreamCityPoint& Point : Data ? Data->Points : TArray<FDreamCityPoint>())
	{
		// A street profile's on no lot, a building's over its shop's front; each shining as its point said.
		if (Point.HasTag(DreamCity::PointTags::Light))
		{
			(Point.Lot.IsValid() ? ShopFronts : Lights).Add(Point.Location);
			(Point.Lot.IsValid() ? ShopLooks : LightLooks).Add(Point.Light);
			(Point.Lot.IsValid() ? ShopIds : LightIds).Add(Point.Id);
			if (Point.Lot.IsValid())
			{
				ShopLots.Add(Point.Lot);
			}
		}
	}
}

bool UDreamCityNightComponent::FollowSun(const bool bOnlyMoved)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	const UDirectionalLightComponent* Sun = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		const UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Light && Light->IsVisible() && (!Sun || (Light->IsUsedAsAtmosphereSunLight() && !Sun->IsUsedAsAtmosphereSunLight())))
		{
			Sun = Light;
		}
	}
	if (!Sun)
	{
		return false;
	}
	// The light shines along its forward; the sun stands the other way, as high as that points up. Before noon while it
	// climbs, after while it sinks; the first time, on the side of noon the hour is on.
	const FVector ToSun = -Sun->GetComponentTransform().GetUnitAxis(EAxis::X);
	const double Elevation = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(ToSun.Z, -1.0, 1.0)));
	const bool bMoved = bSunSeen && !FMath::IsNearlyEqual(Elevation, SunWas, 0.01);
	if (bOnlyMoved && bSunSeen && !bMoved)
	{
		return false;
	}
	const bool bAfternoon = bMoved ? Elevation < SunWas : Hour >= 12.0f;
	SunWas = Elevation;
	bSunSeen = true;
	Hour = static_cast<float>(DreamCity::Night::HourFromSun(Elevation, bAfternoon));
	return true;
}

void UDreamCityNightComponent::Refresh(const FVector& View, const FVector& Facing)
{
	// One time: the hour, from the sun where it says -- when first seen, when it moves, and always where no clock is followed
	// -- else from the world's clock, else as set; the clock set to it where it is not the clock's. Night is how dark it is.
	UWorld* World = GetWorld();
	IDreamCityClock* Clock = DreamCity::Night::ClockOf(World);
	// An hour the console holds every city's night at, over all of it.
	const float Held = DreamCityNightPrivate::CVarHour.GetValueOnGameThread();
	const bool bHeld = Held >= 0.0f;
	if (bHeld)
	{
		Hour = FMath::Min(Held, 24.0f);
	}
	const bool bClockFollowed = !bHeld && Clock && bFollowClock;
	// A clock a game's time source drives says the hour over the sun: the source sets its sun itself. So does a clock the game
	// has taken (Life.md, Ambience): nothing of the city's sets it, the level's sun neither.
	const FDreamCityAmbience& Ambience = DreamCity::Ambience::Of(World);
	const bool bGameClock = Ambience.Clock == EDreamCityClockOwner::Game;
	const bool bDriven = bClockFollowed && Clock->IsClockDriven();
	const bool bSun = !bHeld && !bDriven && !bGameClock && bFollowSun && FollowSun(bClockFollowed);
	if (!bSun && bClockFollowed)
	{
		Hour = static_cast<float>(Clock->GetClockHour());
	}
	else if (Clock && !bGameClock && FMath::Abs(Clock->GetClockHour() - Hour) > 1.0 / 60.0)
	{
		Clock->SetClockHour(Hour);
	}
	// Day at every hour where the ambience has no night.
	Night = Ambience.bDayNight ? static_cast<float>(DreamCity::Night::FromHour(Hour)) : 0.0f;
	// How brightly the city has its shops, windows and lamps lit.
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	FDreamCityNightLight Glow = Owner && Owner->City ? Owner->City->NightLight : FDreamCityNightLight();
	// As the console scales each, to look at the others alone.
	Glow.Shops *= FMath::Max(DreamCityNightPrivate::CVarShops.GetValueOnGameThread(), 0.0f);
	Glow.Windows *= FMath::Max(DreamCityNightPrivate::CVarWindows.GetValueOnGameThread(), 0.0f);
	Glow.Lamps *= FMath::Max(DreamCityNightPrivate::CVarLamps.GetValueOnGameThread(), 0.0f);
	if (bSetMaterials && World && (!FMath::IsNearlyEqual(Night, NightSet) || !FMath::IsNearlyEqual(Hour, HourSet, 1.0f / 3600.0f) || !GlowSet.IsSet() || !(GlowSet.GetValue() == Glow)))
	{
		if (!Collection)
		{
			Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		}
		if (Collection)
		{
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::Parameter, Night);
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::HourParameter, Hour);
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::ShopGlowParameter, Glow.Shops);
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::WindowGlowParameter, Glow.Windows);
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::LampGlowParameter, Glow.Lamps);
			NightSet = Night;
			HourSet = Hour;
			GlowSet = Glow;
		}
	}
	// What is set out by day and packed away by night, as dark as it is: as the hour says, or as the collection does where
	// something else sets it.
	if (UDreamCityShownSubsystem* Switch = World ? World->GetSubsystem<UDreamCityShownSubsystem>() : nullptr)
	{
		if (!bSetMaterials && !Collection)
		{
			Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		}
		Switch->SetNight(bSetMaterials || !Collection || !Ambience.bDayNight ? Night : UKismetMaterialLibrary::GetScalarParameterValue(World, Collection, DreamCity::Night::Parameter));
	}

	// The lights nearest the view, each a light of its own while it is dark: as many of the shops' fronts' as the city says,
	// the street lamps' the rest. Those before the view first: a light behind it lights what is before it only while its
	// pool reaches past it -- about as far round it as it stands high, at the cones the lights have, some 10 m for a lamp.
	ReadLights();
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	TArray<int32> NearShops;
	TArray<int32> Near;
	// With MegaLights where they are asked for and the renderer can: the world's turned on by a post-process of the city's own.
	// Where the level's own turns them off at the view, the city follows it: lit as without, and no post-process of its own.
	// None of the city's own where the ambience has no night: the game's renderer as the game has it.
	const bool bAsked = Ambience.bDayNight && DreamCityNightPrivate::MegaLightsAskedOf(*this);
	const bool bCan = bAsked && DreamCity::Night::CanUseMegaLights();
	OverruledBy.Reset();
	const bool bOverruled = bCan && World && DreamCityNightPrivate::LevelTurnsOffMegaLights(*World, View, MegaLightsVolume, OverruledBy);
	const bool bMegaLit = bCan && !bOverruled;
	MegaLit = bMegaLit ? EDreamCityMegaLights::On : bOverruled ? EDreamCityMegaLights::Overruled : bAsked ? EDreamCityMegaLights::Unsupported : EDreamCityMegaLights::Off;
	if (bMegaLit && !MegaLightsVolume)
	{
		MegaLightsVolume = NewObject<UPostProcessComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		MegaLightsVolume->bUnbound = true;
		// Below every other: a level's own volume that says otherwise has its way.
		MegaLightsVolume->Priority = -TNumericLimits<float>::Max();
		MegaLightsVolume->Settings.bOverride_bMegaLights = true;
		MegaLightsVolume->Settings.bMegaLights = true;
		MegaLightsVolume->SetupAttachment(this);
		MegaLightsVolume->RegisterComponent();
	}
	else if (!bMegaLit && MegaLightsVolume)
	{
		MegaLightsVolume->DestroyComponent();
		MegaLightsVolume = nullptr;
	}
	// As many, as far and as many shadowed as the console says over this night's own; with MegaLights every street light.
	const int32 MaxNow = DreamCityNightPrivate::MaxLightsOf(*this, bMegaLit);
	const double ReachNow = DreamCityNightPrivate::ReachOf(*this);
	const int32 ShadowedNow = bMegaLit && DreamCityNightPrivate::CVarShadowed.GetValueOnGameThread() < 0 ? MAX_int32 : DreamCityNightPrivate::ShadowedOf(*this);
	// And how many of each are within reach, to say how many are left dark.
	int32 StreetsNear = 0;
	int32 ShopsNear = 0;
	if (Night > 0.01f)
	{
		constexpr double Behind = 1000.0;
		const FVector From = CitySpace.InverseTransformPosition(View);
		const FVector Along = CitySpace.InverseTransformVectorNoScale(Facing);
		// The fronts of shops open, or held open by a room a player is still in: a shop shut gives its light to the street.
		const UDreamCityData* Data = LightsOf.Get();
		const IDreamCityShopStates* States = DreamCity::Life::ShopStatesOf(World);
		TArray<FVector> OpenFronts;
		TArray<int32> OpenIndices;
		OpenFronts.Reserve(ShopFronts.Num());
		OpenIndices.Reserve(ShopFronts.Num());
		for (int32 Index = 0; Index < ShopFronts.Num(); ++Index)
		{
			const FDreamCityShop* Shop = Data && ShopLots.IsValidIndex(Index) ? DreamCity::Life::ShopOf(*Data, ShopLots[Index]) : nullptr;
			if (!Shop || DreamCity::Life::IsOpen(World, *Data, Shop->Shop, Hour) || (States && States->IsHeldOpen(Shop->Shop)))
			{
				OpenFronts.Add(ShopFronts[Index]);
				OpenIndices.Add(Index);
			}
		}
		NearShops = DreamCity::Night::Nearest(OpenFronts, From, FMath::Min(Glow.ShopLights, MaxNow), ReachNow, Along, Behind, &ShopsNear);
		for (int32& Index : NearShops)
		{
			Index = OpenIndices[Index];
		}
		Near = DreamCity::Night::Nearest(Lights, From, MaxNow - NearShops.Num(), ReachNow, Along, Behind, &StreetsNear);
		// None at a light put off: its lamp knocked over.
		if (!OffPoints.IsEmpty())
		{
			Near.RemoveAll([this](const int32 Index) { return LightIds.IsValidIndex(Index) && OffPoints.Contains(LightIds[Index]); });
			NearShops.RemoveAll([this](const int32 Index) { return ShopIds.IsValidIndex(Index) && OffPoints.Contains(ShopIds[Index]); });
		}
	}
	const int32 Standing = Near.Num() + NearShops.Num();

	// Each lamp lit keeps the light it has for as long as it is among those lit: a light moving from one lamp to another would
	// pass for one going out and another coming on to what MegaLights carries from frame to frame, a smear. A lamp no longer
	// lit lets its light go; one lit now takes one let go of, or a new one. A street light is known by its index, a shop's
	// front by StreetLights' count and its.
	const int32 ShopKeys = Lights.Num();
	TMap<int32, int32> Wanted;
	Wanted.Reserve(Standing);
	for (int32 Rank = 0; Rank < Near.Num(); ++Rank)
	{
		Wanted.Add(Near[Rank], Rank);
	}
	for (int32 Rank = 0; Rank < NearShops.Num(); ++Rank)
	{
		Wanted.Add(ShopKeys + NearShops[Rank], Near.Num() + Rank);
	}
	for (auto It = StandingAt.CreateIterator(); It; ++It)
	{
		if (!Wanted.Contains(It.Key()))
		{
			UPointLightComponent* Light = Pool[It.Value()];
			if (Light)
			{
				Light->SetVisibility(false);
				Light->SetCastShadows(false);
			}
			(Light && !Light->IsA<USpotLightComponent>() ? FreeRound : Free).Add(It.Value());
			It.RemoveCurrent();
		}
	}
	int32 Shadows = 0;
	for (const TPair<int32, int32>& Each : Wanted)
	{
		const bool bStreet = Each.Key < ShopKeys;
		// How it shines: as its point said, what it did not say as the night does.
		const FDreamCityLampLight& Look = bStreet ? LightLooks[Each.Key] : ShopLooks[Each.Key - ShopKeys];
		const bool bRound = Look.bSaid && Look.Shine == EDreamCityShine::Round;
		int32* At = StandingAt.Find(Each.Key);
		if (!At)
		{
			// A light of its kind let go of, or a new one: a spot for a lamp that shines down, a light all round for one that
			// shines Round.
			TArray<int32>& FreeOfKind = bRound ? FreeRound : Free;
			int32 Index = INDEX_NONE;
			if (!FreeOfKind.IsEmpty())
			{
				Index = FreeOfKind.Pop(EAllowShrinking::No);
			}
			else
			{
				UObject* Outer = GetOwner() ? static_cast<UObject*>(GetOwner()) : this;
				UPointLightComponent* Made = bRound ? NewObject<UPointLightComponent>(Outer, NAME_None, RF_Transient)
					: NewObject<USpotLightComponent>(Outer, NAME_None, RF_Transient);
				Made->SetMobility(EComponentMobility::Movable);
				Made->SetCastShadows(false);
				Made->SetIntensityUnits(ELightUnits::Candelas);
				Made->SetupAttachment(this);
				Made->RegisterComponent();
				Index = Pool.Add(Made);
			}
			At = &StandingAt.Add(Each.Key, Index);
			Pool[Index]->SetVisibility(true);
		}
		// At its lamp, straight down in its cone or all round, as bright as it is dark -- each set only where it changed: the
		// city moved, its night edited, the dark deepening -- the nearest street lights casting shadows as many as asked,
		// Nearest giving them nearest first, or with MegaLights every one.
		UPointLightComponent* Light = Pool[*At];
		Light->SetWorldLocationAndRotation(CitySpace.TransformPosition(bStreet ? Lights[Each.Key] : ShopFronts[Each.Key - ShopKeys]), FRotator(-90.0, 0.0, 0.0));
		if (USpotLightComponent* Spot = Cast<USpotLightComponent>(Light))
		{
			const bool bCone = Look.bSaid && Look.OuterCone > 0.0f;
			Spot->SetInnerConeAngle(bCone ? Look.InnerCone : InnerConeAngle);
			Spot->SetOuterConeAngle(bCone ? Look.OuterCone : OuterConeAngle);
		}
		Light->SetLightColor(bStreet ? LightColour : ShopLightColour);
		const float Reaches = Look.bSaid && Look.Reach > 0.0f ? Look.Reach : bStreet ? Radius : ShopRadius;
		Light->SetAttenuationRadius(Reaches);
		const float Bright = Look.bSaid ? Look.Bright : 1.0f;
		Light->SetIntensity(Bright * (bStreet ? Intensity * Night * Glow.Lamps : ShopIntensity * Night * Glow.Shops));
		Light->SetSourceRadius(Look.bSaid ? Look.Source : 0.0f);
		const bool bShadow = bStreet && Each.Value < ShadowedNow;
		if (Light->CastShadows != bShadow)
		{
			Light->SetCastShadows(bShadow);
		}
		Shadows += bShadow ? 1 : 0;
	}
	Shown = Standing;
	ShopsShown = NearShops.Num();
	ShadowsShown = Shadows;
	StreetsWithin = StreetsNear;
	ShopsWithin = ShopsNear;
}

void UDreamCityNightComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SinceRefresh += DeltaTime;
	if (SinceRefresh < Interval && NightSet >= 0.0f)
	{
		return;
	}
	SinceRefresh = 0.0f;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// The view: the first player's camera and the way it looks, or in the editor the location the last view was drawn from,
	// every way alike.
	FVector View = GetComponentLocation();
	FVector Facing = FVector::ZeroVector;
	if (const APlayerController* Player = World->GetFirstPlayerController())
	{
		FRotator Looking;
		Player->GetPlayerViewPoint(View, Looking);
		Facing = Looking.Vector();
	}
	else if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		View = World->ViewLocationsRenderedLastFrame[0];
	}
	Refresh(View, Facing);
}

void UDreamCityNightComponent::OnUnregister()
{
	for (UPointLightComponent* Light : Pool)
	{
		if (Light)
		{
			Light->DestroyComponent();
		}
	}
	Pool.Reset();
	StandingAt.Reset();
	Free.Reset();
	FreeRound.Reset();
	if (MegaLightsVolume)
	{
		MegaLightsVolume->DestroyComponent();
		MegaLightsVolume = nullptr;
	}
	MegaLit = EDreamCityMegaLights::Off;
	OverruledBy.Reset();
	Shown = 0;
	ShopsShown = 0;
	ShadowsShown = 0;
	StreetsWithin = 0;
	ShopsWithin = 0;
	Super::OnUnregister();
}

void UDreamCityNightComponent::LetGo()
{
	for (const TPair<int32, int32>& Each : StandingAt)
	{
		UPointLightComponent* Light = Pool.IsValidIndex(Each.Value) ? Pool[Each.Value].Get() : nullptr;
		if (Light)
		{
			Light->SetVisibility(false);
			Light->SetCastShadows(false);
		}
		(Light && !Light->IsA<USpotLightComponent>() ? FreeRound : Free).Add(Each.Value);
	}
	StandingAt.Reset();
}

const USpotLightComponent* UDreamCityNightComponent::LightAtStreetLight(const int32 Index) const
{
	return Cast<USpotLightComponent>(LampLightAtStreetLight(Index));
}

const USpotLightComponent* UDreamCityNightComponent::LightAtShopLight(const int32 Index) const
{
	return Cast<USpotLightComponent>(LampLightAtShopLight(Index));
}

const UPointLightComponent* UDreamCityNightComponent::LampLightAtStreetLight(const int32 Index) const
{
	const int32* At = Lights.IsValidIndex(Index) ? StandingAt.Find(Index) : nullptr;
	return At && Pool.IsValidIndex(*At) ? Pool[*At].Get() : nullptr;
}

const UPointLightComponent* UDreamCityNightComponent::LampLightAtShopLight(const int32 Index) const
{
	const int32* At = ShopFronts.IsValidIndex(Index) ? StandingAt.Find(Lights.Num() + Index) : nullptr;
	return At && Pool.IsValidIndex(*At) ? Pool[*At].Get() : nullptr;
}

void UDreamCityShownSubsystem::Add(UPrimitiveComponent& Component, const EDreamCityShown Shown, const uint8 Rounds)
{
	if (!DreamCity::IsShownByDay(Shown) && DreamCity::Rounds::Normal(Rounds) == DreamCity::Rounds::Every)
	{
		return;
	}
	FShownComponent* Entry = Components.FindByPredicate([&Component](const FShownComponent& Each) { return Each.Component.Get() == &Component; });
	if (!Entry)
	{
		Entry = &Components.AddDefaulted_GetRef();
		Entry->Component = &Component;
	}
	Entry->Shown = Shown;
	Entry->Rounds = DreamCity::Rounds::Normal(Rounds);
	// As it stands now, not as it was last left or a new one is guessed to stand: shown again since -- a cell loaded once more --
	// or come hidden, the round or hour it is told of now shows it or hides it all the same.
	Entry->bHidden = !Component.IsVisible();
	if (!Entry->bHidden)
	{
		Entry->Collision = Component.GetCollisionEnabled();
	}
	Show(*Entry);
	if (Entry->Rounds != DreamCity::Rounds::Every)
	{
		++Revision;
	}
}

void UDreamCityShownSubsystem::Remove(const UPrimitiveComponent* Component)
{
	const int32 Before = Components.Num();
	bool bInRounds = false;
	Components.RemoveAll([Component, &bInRounds](const FShownComponent& Each)
	{
		const bool bGone = !Each.Component.IsValid() || Each.Component.Get() == Component;
		bInRounds |= bGone && Each.Rounds != DreamCity::Rounds::Every;
		return bGone;
	});
	Revision += Components.Num() != Before && bInRounds ? 1 : 0;
}

void UDreamCityShownSubsystem::SetCollision(UPrimitiveComponent& Component, const ECollisionEnabled::Type Collision)
{
	FShownComponent* Entry = Components.FindByPredicate([&Component](const FShownComponent& Each) { return Each.Component.Get() == &Component; });
	if (Entry && Entry->bHidden)
	{
		Entry->Collision = Collision;
		return;
	}
	Component.SetCollisionEnabled(Collision);
	Revision += Entry && Entry->Rounds != DreamCity::Rounds::Every ? 1 : 0;
}

void UDreamCityShownSubsystem::SetNight(const double Night)
{
	const bool bWas = bNight;
	bNight = bNight ? Night > DayFrom : Night >= NightFrom;
	if (bNight == bWas)
	{
		return;
	}
	Components.RemoveAll([](const FShownComponent& Each) { return !Each.Component.IsValid(); });
	for (FShownComponent& Entry : Components)
	{
		Revision += Show(Entry) && Entry.Rounds != DreamCity::Rounds::Every ? 1 : 0;
	}
}

void UDreamCityShownSubsystem::SetRound(const EDreamCityRound InRound)
{
	Switched = 0;
	if (Round == InRound)
	{
		return;
	}
	Round = InRound;
	++Revision;
	Components.RemoveAll([](const FShownComponent& Each) { return !Each.Component.IsValid(); });
	for (FShownComponent& Entry : Components)
	{
		Switched += Entry.Rounds != DreamCity::Rounds::Every && Show(Entry) ? 1 : 0;
	}
}

void UDreamCityShownSubsystem::ForEachInRounds(const TFunctionRef<void(UPrimitiveComponent& Component, uint8 Rounds, bool bShown)> Visit) const
{
	for (const FShownComponent& Entry : Components)
	{
		if (UPrimitiveComponent* Component = Entry.Rounds != DreamCity::Rounds::Every ? Entry.Component.Get() : nullptr)
		{
			Visit(*Component, Entry.Rounds, !Entry.bHidden);
		}
	}
}

bool UDreamCityShownSubsystem::Show(FShownComponent& Entry) const
{
	UPrimitiveComponent* Component = Entry.Component.Get();
	if (!Component)
	{
		return false;
	}
	const bool bTime = !DreamCity::IsShownByDay(Entry.Shown) || (Entry.Shown == EDreamCityShown::Night) == bNight;
	const bool bShown = bTime && DreamCity::Rounds::ShownIn(Entry.Rounds, Round);
	if (bShown == !Entry.bHidden)
	{
		return false;
	}
	if (bShown)
	{
		Component->SetCollisionEnabled(Entry.Collision);
	}
	else
	{
		Entry.Collision = Component->GetCollisionEnabled();
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Component->SetVisibility(bShown);
	Entry.bHidden = !bShown;
	return true;
}
