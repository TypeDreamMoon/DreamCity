// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNight.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SpotLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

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

	int32 MaxLightsOf(const UDreamCityNightComponent& Night)
	{
		const int32 Said = CVarMaxLights.GetValueOnGameThread();
		return Said >= 0 ? FMath::Min(Said, 4096) : Night.MaxLights;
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
	using namespace DreamCityNightPrivate;

	double FromSunElevation(const double Elevation)
	{
		const double T = FMath::Clamp((SunsetBegins - Elevation) / (SunsetBegins - NightFalls), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	double ElevationAt(const double Hour)
	{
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
		IDreamCityClock* const* Found = World ? Clocks().Find(World) : nullptr;
		return Found ? *Found : nullptr;
	}

	void SetClock(const UWorld* World, IDreamCityClock* Clock)
	{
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
		const float At = static_cast<float>(DayHour(Hour));
		return Use < 1.5f ? AtHour(HomeShare, At) : Use < 2.5f ? AtHour(ShopShare, At) : Use < 3.5f ? AtHour(OfficeShare, At) : AtHour(OtherShare, At);
	}

	float OvertimeShare(const double Hour)
	{
		return AtHour(Overtime, static_cast<float>(DayHour(Hour)));
	}

	bool WindowLit(const FVector3f& Light, const float Rise, const double Hour)
	{
		if (Light.X < 0.5f)
		{
			return false;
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
		if (Light.X < 0.5f)
		{
			return FLinearColor::White;
		}
		const float Lean = Light.Y;
		return Light.X < 1.5f ? FMath::Lerp(Warm, Soft, Lean) : Light.X < 2.5f ? FMath::Lerp(Soft, White, Lean) : Light.X < 3.5f ? FMath::Lerp(White, Cool, Lean)
			: FMath::Lerp(Warm, White, Lean);
	}

	FString WindowLitCode()
	{
		// As WindowLit: the same tables, the same hash, in floats and 32-bit integers.
		FString Code = TEXT("float WindowLit = -1.0;\nif (Light.x >= 0.5)\n{\n");
		Code += Table(TEXT("Home"), HomeShare);
		Code += Table(TEXT("Shop"), ShopShare);
		Code += Table(TEXT("Office"), OfficeShare);
		Code += Table(TEXT("Other"), OtherShare);
		Code += Table(TEXT("Overtime"), Overtime);
		Code += TEXT(
			"    float h = fmod(Hour, 24.0);\n"
			"    h = h < 0.0 ? h + 24.0 : h;\n"
			"    int i = min((int)floor(h), 23);\n"
			"    float t = h - (float)i;\n"
			"    float share = Light.x < 1.5 ? lerp(Home[i], Home[i + 1], t) : Light.x < 2.5 ? lerp(Shop[i], Shop[i + 1], t)\n"
			"        : Light.x < 3.5 ? lerp(Office[i], Office[i + 1], t) : lerp(Other[i], Other[i + 1], t);\n"
			"    bool lit = Light.z < share;\n"
			"    if (!lit && Light.x >= 2.5 && Light.x < 3.5)\n"
			"    {\n"
			"        uint building = (uint)(Light.y * 16777216.0);\n"
			"        uint storey = (uint)max(floor(Rise / ");
		Code += FString::Printf(TEXT("%.9g"), static_cast<float>(StoreyHeight));
		Code += TEXT(
			"), 0.0);\n"
			"        uint state = (building ^ (storey * 2654435769u)) * 747796405u + 2891336453u;\n"
			"        uint word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;\n"
			"        uint hash = (word >> 22u) ^ word;\n"
			"        lit = (float)hash / 4294967296.0 < lerp(Overtime[i], Overtime[i + 1], t);\n"
			"    }\n"
			"    WindowLit = lit ? 0.75 + 0.5 * frac(Light.z * 7.31) : 0.0;\n"
			"}\n");
		return Code;
	}

	FString WindowColourCode()
	{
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
			Lines.Add(FString::Printf(TEXT("%s: %d street lights, %d shops' fronts; %d lights standing, %d of them over the shops' fronts, %d casting shadows; ")
				TEXT("left dark within Reach, %d street lights and %d shops' fronts; MaxLights %d, Reach %.0f m across the ground, ShadowedLights %d"),
				*It->GetName(), Night->StreetLights().Num(), Night->ShopLights().Num(), Night->LightsShown(), Night->ShopLightsShown(), Night->ShadowedLightsShown(),
				Night->StreetLightsWithin() - StreetsStanding, Night->ShopLightsWithin() - Night->ShopLightsShown(),
				DreamCityNightPrivate::MaxLightsOf(*Night), DreamCityNightPrivate::ReachOf(*Night) / 100.0, DreamCityNightPrivate::ShadowedOf(*Night)));
		}
		return Lines.IsEmpty() ? FString(TEXT("no city's night in the world")) : FString::Join(Lines, TEXT("\n"));
	}
}

UDreamCityNightComponent::UDreamCityNightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = true;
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
	Lights.Reset();
	ShopFronts.Reset();
	for (const FDreamCityPoint& Point : Data ? Data->Points : TArray<FDreamCityPoint>())
	{
		// A street profile's on no lot, a building's over its shop's front.
		if (Point.HasTag(DreamCity::PointTags::Light))
		{
			(Point.Lot.IsValid() ? ShopFronts : Lights).Add(Point.Location);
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
	const bool bSun = !bHeld && bFollowSun && FollowSun(bClockFollowed);
	if (!bSun && bClockFollowed)
	{
		Hour = static_cast<float>(Clock->GetClockHour());
	}
	else if (Clock && FMath::Abs(Clock->GetClockHour() - Hour) > 1.0 / 60.0)
	{
		Clock->SetClockHour(Hour);
	}
	Night = static_cast<float>(DreamCity::Night::FromHour(Hour));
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
		Switch->SetNight(bSetMaterials || !Collection ? Night : UKismetMaterialLibrary::GetScalarParameterValue(World, Collection, DreamCity::Night::Parameter));
	}

	// The lights nearest the view, each a light of its own while it is dark: as many of the shops' fronts' as the city says,
	// the street lamps' the rest. Those before the view first: a light behind it lights what is before it only while its
	// pool reaches past it -- about as far round it as it stands high, at the cones the lights have, some 10 m for a lamp.
	ReadLights();
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	TArray<int32> NearShops;
	TArray<int32> Near;
	// As many, as far and as many shadowed as the console says over this night's own.
	const int32 MaxNow = DreamCityNightPrivate::MaxLightsOf(*this);
	const double ReachNow = DreamCityNightPrivate::ReachOf(*this);
	const int32 ShadowedNow = DreamCityNightPrivate::ShadowedOf(*this);
	// And how many of each are within reach, to say how many are left dark.
	int32 StreetsNear = 0;
	int32 ShopsNear = 0;
	if (Night > 0.01f)
	{
		constexpr double Behind = 1000.0;
		const FVector From = CitySpace.InverseTransformPosition(View);
		const FVector Along = CitySpace.InverseTransformVectorNoScale(Facing);
		NearShops = DreamCity::Night::Nearest(ShopFronts, From, FMath::Min(Glow.ShopLights, MaxNow), ReachNow, Along, Behind, &ShopsNear);
		Near = DreamCity::Night::Nearest(Lights, From, MaxNow - NearShops.Num(), ReachNow, Along, Behind, &StreetsNear);
	}
	const int32 Standing = Near.Num() + NearShops.Num();
	while (Pool.Num() < Standing)
	{
		USpotLightComponent* Light = NewObject<USpotLightComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetupAttachment(this);
		Light->RegisterComponent();
		Pool.Add(Light);
	}
	int32 Shadows = 0;
	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		USpotLightComponent* Light = Pool[Index];
		const bool bStreet = Near.IsValidIndex(Index);
		// Each straight down from its lamp, in its cone.
		if (Index < Standing)
		{
			Light->SetWorldRotation(FRotator(-90.0, 0.0, 0.0));
			Light->SetInnerConeAngle(InnerConeAngle);
			Light->SetOuterConeAngle(OuterConeAngle);
		}
		const bool bShop = !bStreet && NearShops.IsValidIndex(Index - Near.Num());
		if (bStreet)
		{
			Light->SetWorldLocation(CitySpace.TransformPosition(Lights[Near[Index]]));
			Light->SetLightColor(LightColour);
			Light->SetIntensity(Intensity * Night * Glow.Lamps);
			Light->SetAttenuationRadius(Radius);
		}
		else if (bShop)
		{
			Light->SetWorldLocation(CitySpace.TransformPosition(ShopFronts[NearShops[Index - Near.Num()]]));
			Light->SetLightColor(ShopLightColour);
			Light->SetIntensity(ShopIntensity * Night * Glow.Shops);
			Light->SetAttenuationRadius(ShopRadius);
		}
		// The nearest street lights cast shadows, as many as asked: Nearest gives them nearest first.
		const bool bShadow = bStreet && Index < ShadowedNow;
		if ((bStreet || bShop) && Light->CastShadows != bShadow)
		{
			Light->SetCastShadows(bShadow);
		}
		Shadows += bShadow ? 1 : 0;
		Light->SetVisibility(bStreet || bShop);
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
	for (USpotLightComponent* Light : Pool)
	{
		if (Light)
		{
			Light->DestroyComponent();
		}
	}
	Pool.Reset();
	Shown = 0;
	ShopsShown = 0;
	ShadowsShown = 0;
	StreetsWithin = 0;
	ShopsWithin = 0;
	Super::OnUnregister();
}

void UDreamCityShownSubsystem::Add(UPrimitiveComponent& Component, const EDreamCityShown Shown)
{
	if (Shown == EDreamCityShown::Always)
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
	Show(*Entry);
}

void UDreamCityShownSubsystem::Remove(const UPrimitiveComponent* Component)
{
	Components.RemoveAll([Component](const FShownComponent& Each) { return !Each.Component.IsValid() || Each.Component.Get() == Component; });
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
		Show(Entry);
	}
}

void UDreamCityShownSubsystem::Show(FShownComponent& Entry) const
{
	UPrimitiveComponent* Component = Entry.Component.Get();
	if (!Component)
	{
		return;
	}
	const bool bShown = (Entry.Shown == EDreamCityShown::Night) == bNight;
	if (bShown == !Entry.bHidden)
	{
		return;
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
}
