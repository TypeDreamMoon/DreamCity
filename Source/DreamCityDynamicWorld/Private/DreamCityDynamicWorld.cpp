// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDynamicWorld.h"

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityLeaves.h"
#include "DreamCityWeather.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Modules/ModuleManager.h"

#if DDW_INSTALLED
#include "DreamDynamicWorldInterface.h"
#endif

IMPLEMENT_MODULE(FDefaultModuleImpl, DreamCityDynamicWorld)

namespace DreamCityDynamicWorldPrivate
{
	/** Off, no bridge in a world made from then on: the city keeps its own there (tests of the city's own parts). */
	TAutoConsoleVariable<int32> CVarBridge(TEXT("DreamCity.DynamicWorld"), 1,
		TEXT("Whether a world made from now on has the city's time, season, weather, wind and leaves from DreamDynamicWorld, where the project has it: 1 yes, 0 the city's own."));

	/** What the city asks of DreamDynamicWorld by, each its own. */
	const FName HeldSource(TEXT("DreamCity.HeldHour"));
	const FName SeasonSource(TEXT("DreamCity.Ambience"));
	const FName LeavesSource(TEXT("DreamCity.Ambience"));
	const FName OwnLeavesSource(TEXT("DreamCity.OwnLeaves"));
	const FName DrawnBy(TEXT("DreamDynamicWorld"));

	/** How far each passed value moves before it is passed again: a season's hundredth (the shadows drawn again only as it
	 *  moves), the weather's two hundredth, the wind's centimetre a second. */
	constexpr float SeasonStep = 0.01f;
	constexpr float WeatherStep = 0.005f;
	constexpr float WindStep = 0.01f;

	/** DreamDynamicWorld's clock is set to the hour the city asks only a minute or more off it. */
	constexpr double SameHour = 1.0 / 60.0;

	/** As far apart as the city's clock counts a jump (UDreamCityAgentsSubsystem's), hours. */
	constexpr double JumpHours = 0.25;

	double HoursApart(const double A, const double B)
	{
		const double Apart = FMath::Abs(A - B);
		return FMath::Min(Apart, 24.0 - Apart);
	}
}

UDreamCityDynamicWorldBridge* UDreamCityDynamicWorldBridge::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityDynamicWorldBridge>() : nullptr;
}

bool UDreamCityDynamicWorldBridge::IsBuiltWithDynamicWorld()
{
	return DDW_INSTALLED != 0;
}

bool UDreamCityDynamicWorldBridge::ShouldCreateSubsystem(UObject* Outer) const
{
#if DDW_INSTALLED
	if (!Super::ShouldCreateSubsystem(Outer) || !GetDefault<UDreamCityDynamicWorldSettings>()->bBridge || DreamCityDynamicWorldPrivate::CVarBridge.GetValueOnGameThread() == 0)
	{
		return false;
	}
	// Where DreamDynamicWorld's interface is made.
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE || World->WorldType == EWorldType::Editor);
#else
	return false;
#endif
}

void UDreamCityDynamicWorldBridge::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	DynamicWorld = Collection.InitializeDependency<UDDWInterfaceSubsystem>();
	Agents = Collection.InitializeDependency<UDreamCityAgentsSubsystem>();
	UDreamCityAmbienceSubsystem* Ambience = Collection.InitializeDependency<UDreamCityAmbienceSubsystem>();
	UWorld* World = GetWorld();
	if (UDreamCityAgentsSubsystem* City = Agents.Get())
	{
		City->OnHourAsked.AddWeakLambda(this, [this](const EDreamCityHourAsk Ask, const double Hour) { TakeHourAsked(int32(Ask), Hour); });
	}
	if (Ambience)
	{
		Ambience->OnChangedNative.AddWeakLambda(this, [this](const FDreamCityAmbience& Now, const FDreamCityAmbience&) { PassAmbience(Now); });
	}
	PassAmbience(DreamCity::Ambience::Of(World));
	// The clock taken up at once where DreamDynamicWorld's runs the world: the city starts at its hour, no jump.
	TakeClock();
	// The wind at a place, DreamDynamicWorld's, for the leaves: gameplay's, the same on every machine.
	if (GetDefault<UDreamCityDynamicWorldSettings>()->bWind)
	{
		TWeakObjectPtr<UDDWInterfaceSubsystem> Weak = DynamicWorld;
		DreamCity::Wind::SetSource(World, [Weak](const UWorld&, const FVector& Position, FDreamCityWindSample& OutWind)
		{
			const UDDWInterfaceSubsystem* Interface = Weak.Get();
			if (!Interface || !Interface->GetWorldState().bValid)
			{
				return false;
			}
			OutWind.Velocity = Interface->SampleWind(Position).Velocity;
			OutWind.Gust = FMath::Clamp(Interface->GetWorldState().WindGustStrength, 0.0f, 1.0f);
			return true;
		});
	}
#endif
}

void UDreamCityDynamicWorldBridge::Deinitialize()
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	UWorld* World = GetWorld();
	DreamCity::Wind::SetSource(World, nullptr);
	DreamCity::Leaves::SetDrawnElsewhere(World, DrawnBy, false);
	if (UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		Interface->ResumeClock(HeldSource);
		Interface->ClearSeasonOverride(SeasonSource);
		Interface->SuppressLeaves(LeavesSource, false);
		Interface->SuppressLeaves(OwnLeavesSource, false);
	}
	if (UDreamCityAgentsSubsystem* City = Agents.Get())
	{
		City->OnHourAsked.RemoveAll(this);
		if (bTimeSource)
		{
			City->SetTimeSource(nullptr);
		}
	}
	if (UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(World))
	{
		Ambience->OnChangedNative.RemoveAll(this);
	}
	bTimeSource = false;
#endif
	Super::Deinitialize();
}

void UDreamCityDynamicWorldBridge::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	Pass();
}

TStatId UDreamCityDynamicWorldBridge::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityDynamicWorldBridge, STATGROUP_Tickables);
}

void UDreamCityDynamicWorldBridge::Pass()
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (!Interface)
	{
		return;
	}
	const UDreamCityDynamicWorldSettings* Settings = GetDefault<UDreamCityDynamicWorldSettings>();
	const FDDWWorldState& State = Interface->GetWorldState();
	TakeClock();
	if (!State.bValid)
	{
		return;
	}
	// A day jumped to at much the same hour: one jump more for the city to catch up by. A jump of the hour the city sees
	// itself; the day run over at midnight is none.
	if (bTimeSource)
	{
		const double Hour = Interface->GetTimeOfDay();
		const int32 Day = int32(Interface->GetDateTime().GetTicks() / ETimespan::TicksPerDay);
		if (PassedDay != INDEX_NONE && Day != PassedDay)
		{
			const bool bRanOver = Day == PassedDay + 1 && PassedHour - Hour > 12.0;
			if (!bRanOver && HoursApart(Hour, PassedHour) < JumpHours)
			{
				++JumpSerial;
			}
		}
		PassedDay = Day;
		PassedHour = Hour;
	}
	UWorld* World = GetWorld();
	if (Settings->bSeason)
	{
		const float Season = Interface->GetSeason();
		const float Apart = PassedSeason ? FMath::Abs(DreamCity::Weather::WrapSeason(Season - *PassedSeason + 2.0f) - 2.0f) : TNumericLimits<float>::Max();
		if (Apart >= SeasonStep)
		{
			PassedSeason = Season;
			UDreamCityWeatherLibrary::SetSeason(World, Season, true);
		}
	}
	if (Settings->bWeather)
	{
		const FVector3f Weather(FMath::Clamp(State.ViewWetness, 0.0f, 1.0f), FMath::Clamp(State.ViewSnow, 0.0f, 1.0f), FMath::Clamp(State.ViewWater, 0.0f, 1.0f));
		if ((Weather - PassedWeather).GetAbsMax() >= WeatherStep)
		{
			PassedWeather = Weather;
			FDreamCityWeather Drawn;
			Drawn.Wetness = Weather.X;
			Drawn.Snow = Weather.Y;
			Drawn.Puddles = Weather.Z;
			UDreamCityWeatherLibrary::SetWeather(World, Drawn);
		}
	}
	if (Settings->bWind)
	{
		// The collection's, m/s, the same everywhere: what the plants sway in.
		const FVector3f Wind(float(State.WindVelocity.X) / 100.0f, float(State.WindVelocity.Y) / 100.0f, FMath::Clamp(State.WindGustStrength, 0.0f, 1.0f));
		if ((Wind - PassedWind).GetAbsMax() >= WindStep)
		{
			PassedWind = Wind;
			UDreamCityWeatherLibrary::SetWind(World, FVector2D(Wind.X, Wind.Y), Wind.Z);
		}
	}
#endif
}

void UDreamCityDynamicWorldBridge::TakeClock()
{
#if DDW_INSTALLED
	// Taken up while DreamDynamicWorld's runs the world and no other source tells the city its time; the hour the city holds,
	// DreamDynamicWorld's held at it.
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	UDreamCityAgentsSubsystem* City = Agents.Get();
	if (!Interface || !City || !GetDefault<UDreamCityDynamicWorldSettings>()->bTime)
	{
		return;
	}
	const bool bValid = Interface->GetWorldState().bValid;
	if (bValid && !bTimeSource && !City->HasTimeSource())
	{
		bTimeSource = true;
		JumpSerial = 0;
		PassedDay = INDEX_NONE;
		if (City->IsHourOfDayHeld())
		{
			TakeHourAsked(int32(EDreamCityHourAsk::Hold), City->GetClock().HeldHour);
		}
		City->SetTimeSource(this);
	}
	else if (bTimeSource && !bValid)
	{
		bTimeSource = false;
		City->SetTimeSource(nullptr);
	}
#endif
}

void UDreamCityDynamicWorldBridge::TakeHourAsked(const int32 Ask, const double Hour)
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (!Interface || !GetDefault<UDreamCityDynamicWorldSettings>()->bTime)
	{
		return;
	}
	// Only while the city follows DreamDynamicWorld's clock: a game's own source keeps its own.
	const UDreamCityAgentsSubsystem* City = Agents.Get();
	if (!bTimeSource && !(City && !City->HasTimeSource() && Interface->GetWorldState().bValid))
	{
		return;
	}
	switch (EDreamCityHourAsk(Ask))
	{
	case EDreamCityHourAsk::Set:
		SetDynamicWorldHour(Hour);
		break;
	case EDreamCityHourAsk::Hold:
		SetDynamicWorldHour(Hour);
		Interface->PauseClock(HeldSource);
		bHeld = true;
		break;
	case EDreamCityHourAsk::Release:
		Interface->ResumeClock(HeldSource);
		bHeld = false;
		break;
	}
#endif
}

void UDreamCityDynamicWorldBridge::SetDynamicWorldHour(const double Hour)
{
#if DDW_INSTALLED
	if (UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		if (DreamCityDynamicWorldPrivate::HoursApart(Interface->GetTimeOfDay(), Hour) >= DreamCityDynamicWorldPrivate::SameHour)
		{
			Interface->SetTimeOfDay(float(Hour));
			PassedHour = Hour;
		}
	}
#endif
}

void UDreamCityDynamicWorldBridge::PassAmbience(const FDreamCityAmbience& Ambience)
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (!Interface)
	{
		return;
	}
	const UDreamCityDynamicWorldSettings* Settings = GetDefault<UDreamCityDynamicWorldSettings>();
	// Seasons kept still: what DreamDynamicWorld tells of the season stands where the city's does.
	if (Settings->bSeason && !Ambience.bSeasons)
	{
		Interface->SetSeasonOverride(SeasonSource, DreamCity::Weather::WrapSeason(Ambience.FixedSeason));
	}
	else
	{
		Interface->ClearSeasonOverride(SeasonSource);
	}
	// The leaves: DreamDynamicWorld's, and none while the ambience keeps them off; or the city's own, and none of its.
	DreamCity::Leaves::SetDrawnElsewhere(GetWorld(), DrawnBy, Settings->bDynamicWorldDrawsLeaves);
	Interface->SuppressLeaves(LeavesSource, !Ambience.bLeaves);
	Interface->SuppressLeaves(OwnLeavesSource, !Settings->bDynamicWorldDrawsLeaves);
#endif
}

double UDreamCityDynamicWorldBridge::GetHourOfDay_Implementation() const
{
#if DDW_INSTALLED
	if (const UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		return FMath::Clamp(double(Interface->GetTimeOfDay()), 0.0, 24.0);
	}
#endif
	return 12.0;
}

int32 UDreamCityDynamicWorldBridge::GetDay_Implementation() const
{
#if DDW_INSTALLED
	if (const UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		return int32(Interface->GetDateTime().GetTicks() / ETimespan::TicksPerDay);
	}
#endif
	return -1;
}

int32 UDreamCityDynamicWorldBridge::GetJumpSerial_Implementation() const
{
	return JumpSerial;
}

bool UDreamCityDynamicWorldBridge::IsRunning_Implementation() const
{
#if DDW_INSTALLED
	if (const UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		return Interface->IsClockRunning();
	}
#endif
	return false;
}

float UDreamCityDynamicWorldBridge::GetRain_Implementation() const
{
#if DDW_INSTALLED
	// The rain at the view, sleet with it: what the city's people put up umbrellas for.
	const UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (Interface && GetDefault<UDreamCityDynamicWorldSettings>()->bWeather && Interface->GetWorldState().bValid)
	{
		const FDDWWorldState& State = Interface->GetWorldState();
		return FMath::Clamp(State.Rain + State.Sleet, 0.0f, 1.0f);
	}
#endif
	return -1.0f;
}
