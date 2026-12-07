// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDynamicWorld.h"

#include "Camera/PlayerCameraManager.h"
#include "DreamCityActor.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityDynamicWorldPlaces.h"
#include "DreamCityLeaves.h"
#include "DreamCityNight.h"
#include "DreamCityTrails.h"
#include "DreamCityWeather.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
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

	/** The roofs over the roads within 150 m of the view, the rooms within 80 m, the nearest as many as DreamDynamicWorld keeps
	 *  (its shelters 32) and two dozen rooms; told again each time the view has moved 20 m. */
	constexpr double SheltersReach = 15000.0;
	constexpr double RoomsReach = 8000.0;
	constexpr int32 MostShelters = 32;
	constexpr int32 MostRooms = 24;
	constexpr double PlaceAgain = 2000.0;

	/** What treads round the view: as far as DreamDynamicWorld takes it (51.2 m), at most as many as it takes a frame. */
	constexpr double TreadExtent = 10240.0;
	constexpr int32 MostTreads = 256;

	/** The sky's glow is passed again only as it moves a hundredth. */
	constexpr float GlowStep = 0.01f;

	/** Thunder is reported to the city's people this far from the view towards its strike, cm. */
	constexpr double ThunderAhead = 2500.0;

	/** The wind sees again the walls this far round a piece knocked down, cm. */
	constexpr double ObstacleReach = 500.0;

	/** The cities, each and its bake, as one number. */
	uint32 HashOf(TConstArrayView<const UDreamCityData*> Cities)
	{
		uint32 Hash = 0;
		for (const UDreamCityData* City : Cities)
		{
			Hash = HashCombine(Hash, HashCombine(GetTypeHash(City), City ? GetTypeHash(City->Revision) : 0u));
		}
		return Hash;
	}

#if DDW_INSTALLED
	// The thunder the bridge hears is DreamDynamicWorld's, read as its own: the same in memory.
	static_assert(sizeof(FDreamCityThunderHeard) == sizeof(FDDWThunder)
		&& STRUCT_OFFSET(FDreamCityThunderHeard, Location) == STRUCT_OFFSET(FDDWThunder, Location)
		&& STRUCT_OFFSET(FDreamCityThunderHeard, Loudness) == STRUCT_OFFSET(FDDWThunder, Loudness)
		&& STRUCT_OFFSET(FDreamCityThunderHeard, Distance) == STRUCT_OFFSET(FDDWThunder, Distance),
		"FDreamCityThunderHeard must be laid out as FDDWThunder");

	FDDWHandle HandleOf(const int64 Id)
	{
		FDDWHandle Handle;
		Handle.Id = Id;
		return Handle;
	}

	/** What stirs round Center, the nearest Most, as the wind's movers: a person upright, a vehicle lying the way it goes. */
	void MoversOf(const UWorld& World, const FVector& Center, const float Radius, const int32 Most, TArray<FDDWMover>& Out)
	{
		TArray<FDreamCityStir> Stirs;
		DreamCity::Leaves::StirsNear(World, Center, Radius, Stirs);
		Stirs.Sort([&Center](const FDreamCityStir& A, const FDreamCityStir& B) { return FVector::DistSquared(A.At, Center) < FVector::DistSquared(B.At, Center); });
		for (int32 Index = 0; Index < FMath::Min(Stirs.Num(), Most); ++Index)
		{
			const FDreamCityStir& Stir = Stirs[Index];
			FDDWMover& Mover = Out.AddDefaulted_GetRef();
			Mover.Velocity = Stir.Velocity;
			switch (Stir.Kind)
			{
			case EDreamCityStirKind::Vehicle:
			{
				const FVector Forward = FVector(Stir.Velocity.X, Stir.Velocity.Y, 0.0).GetSafeNormal();
				Mover.Location = Stir.At + FVector(0.0, 0.0, 70.0);
				Mover.Rotation = Forward.IsNearlyZero() ? FRotator(90.0, 0.0, 0.0) : FRotationMatrix::MakeFromZX(Forward, FVector::UpVector).Rotator();
				Mover.Radius = 90.0f;
				Mover.HalfHeight = 225.0f;
				Mover.Push = 1.0f;
				break;
			}
			case EDreamCityStirKind::Person:
				Mover.Location = Stir.At + FVector(0.0, 0.0, 90.0);
				Mover.Radius = 35.0f;
				Mover.HalfHeight = 90.0f;
				Mover.Push = 0.5f;
				break;
			default:
				Mover.Location = Stir.At + FVector(0.0, 0.0, 50.0);
				Mover.Radius = 50.0f;
				Mover.HalfHeight = 50.0f;
				Mover.Push = 0.5f;
				break;
			}
		}
	}
#endif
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
	// Its pieces knocked down, its thunder heard, its weather changed.
	if (UDreamCityAgentsSubsystem* City = Agents.Get())
	{
		AgentEvents = City->OnAgentEvent.AddUObject(this, &UDreamCityDynamicWorldBridge::TakeAgentEvent);
	}
	if (UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		FScriptDelegate Thunder;
		Thunder.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(UDreamCityDynamicWorldBridge, HearThunder));
		Interface->OnThunder.AddUnique(Thunder);
		Interface->OnWeatherChanged.AddDynamic(this, &UDreamCityDynamicWorldBridge::TakeWeatherChanged);
	}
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
	ClearPlaces();
	if (UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		Interface->Unregister(HandleOf(MoversHandle));
		MoversHandle = 0;
		if (PassedGlow > 0.0f)
		{
			Interface->ClearSkyGlow();
		}
		PassedGlow = -1.0f;
		Interface->OnThunder.RemoveAll(this);
		Interface->OnWeatherChanged.RemoveAll(this);
		Interface->ResumeClock(HeldSource);
		Interface->ClearSeasonOverride(SeasonSource);
		Interface->SuppressLeaves(LeavesSource, false);
		Interface->SuppressLeaves(OwnLeavesSource, false);
	}
	if (UDreamCityAgentsSubsystem* City = Agents.Get())
	{
		City->OnAgentEvent.Remove(AgentEvents);
		AgentEvents.Reset();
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
	PassCity();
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

bool UDreamCityDynamicWorldBridge::FindView(FVector& OutView) const
{
	if (UDreamCityAgentsSubsystem* City = Agents.Get())
	{
		const TArray<FDreamCityViewer>& Viewers = City->GetViewers();
		if (!Viewers.IsEmpty())
		{
			OutView = Viewers[0].Location;
			return true;
		}
	}
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (Player)
	{
		FRotator Rotation;
		Player->GetPlayerViewPoint(OutView, Rotation);
		return true;
	}
	return false;
}

void UDreamCityDynamicWorldBridge::PassCity()
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	UWorld* World = GetWorld();
	if (!Interface || !World)
	{
		return;
	}
	const UDreamCityDynamicWorldSettings* Settings = GetDefault<UDreamCityDynamicWorldSettings>();
	// The city's movers, asked for by DreamDynamicWorld's wind each frame: told of once, its wind there by now.
	if (Settings->bMovers && MoversHandle == 0)
	{
		const TWeakObjectPtr<UWorld> Weak(World);
		MoversHandle = Interface->RegisterMoverProvider(FDDWMoverProvider::CreateLambda([Weak](const FVector& Center, const float Radius, const int32 Most, TArray<FDDWMover>& Out)
		{
			if (const UWorld* Of = Weak.Get())
			{
				MoversOf(*Of, Center, Radius, Most, Out);
			}
		})).Id;
	}
	else if (!Settings->bMovers && MoversHandle != 0)
	{
		Interface->Unregister(HandleOf(MoversHandle));
		MoversHandle = 0;
	}
	// The world's cities, and how their lights glow on the sky: the most of any.
	TArray<const UDreamCityData*, TInlineAllocator<4>> Cities;
	float Glow = 0.0f;
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			Cities.Add(City);
			if (It->Night)
			{
				Glow = FMath::Max(Glow, DreamCity::DynamicWorldPlaces::SkyGlow(It->Night->Night, City->NightLight));
			}
		}
	}
	PassSkyGlow(Glow * Settings->SkyGlow);
	FVector View;
	if (!FindView(View))
	{
		PassedFootprints = 0;
		return;
	}
	if (!bPlaced || HashOf(Cities) != PlacedCities || FVector::DistSquared(View, PlacedAt) > FMath::Square(PlaceAgain))
	{
		PassPlaces(Cities, View);
	}
	PassFootprints(View);
#endif
}

void UDreamCityDynamicWorldBridge::PassPlaces(TConstArrayView<const UDreamCityData*> Cities, const FVector& View)
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	using namespace DreamCity::DynamicWorldPlaces;
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (!Interface)
	{
		return;
	}
	const UDreamCityDynamicWorldSettings* Settings = GetDefault<UDreamCityDynamicWorldSettings>();
	TArray<FPlaceBox> Boxes;
	TArray<FPlaceRoom> Rooms;
	for (const UDreamCityData* City : Cities)
	{
		if (!City)
		{
			continue;
		}
		if (Settings->bShelters)
		{
			AddShelters(*City, View, SheltersReach, false, Boxes);
			AddShelters(*City, View, SheltersReach, true, Boxes);
		}
		if (Settings->bRooms)
		{
			AddRooms(*City, View, RoomsReach, Rooms);
		}
	}
	KeepNearest(Boxes, MostShelters);
	KeepNearest(Rooms, MostRooms);

	TArray<FDDWShelterBox> Shelters;
	Shelters.Reserve(Boxes.Num());
	for (const FPlaceBox& Box : Boxes)
	{
		FDDWShelterBox& Shelter = Shelters.AddDefaulted_GetRef();
		Shelter.Transform = Box.Transform;
		Shelter.Extent = Box.Extent;
		Shelter.bWeather = true;
		Shelter.bWind = Box.bClosed;
	}
	TArray<FDDWRoom> Kept;
	TArray<FDDWOpening> Openings;
	for (const FPlaceRoom& Room : Rooms)
	{
		FDDWRoom& Each = Kept.AddDefaulted_GetRef();
		Each.Transform = Room.Box.Transform;
		Each.Extent = Room.Box.Extent;
		// Its doors open, the air through them; its windows' glass shut.
		for (const FPlaceOpening& Hole : Room.Openings)
		{
			FDDWOpening& Opening = Openings.AddDefaulted_GetRef();
			Opening.Transform = Hole.Transform;
			Opening.Width = Hole.Width;
			Opening.Height = Hole.Height;
			Opening.Openness = Hole.bDoor ? 1.0f : 0.0f;
			Opening.bVentilate = Hole.bDoor;
		}
	}
	// The new told of before the old are taken back: no frame without them.
	const int64 OldShelters = SheltersHandle;
	const int64 OldRooms = RoomsHandle;
	SheltersHandle = Shelters.IsEmpty() ? 0 : Interface->RegisterShelters(Shelters).Id;
	RoomsHandle = Kept.IsEmpty() ? 0 : Interface->RegisterRooms(Kept, Openings).Id;
	Interface->Unregister(HandleOf(OldShelters));
	Interface->Unregister(HandleOf(OldRooms));
	PlacedShelters = Shelters.Num();
	PlacedRooms = Kept.Num();
	PlacedOpenings = Openings.Num();
	PlacedAt = View;
	PlacedCities = HashOf(Cities);
	bPlaced = true;
#endif
}

void UDreamCityDynamicWorldBridge::ClearPlaces()
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	if (UDDWInterfaceSubsystem* Interface = DynamicWorld.Get())
	{
		Interface->Unregister(HandleOf(SheltersHandle));
		Interface->Unregister(HandleOf(RoomsHandle));
	}
#endif
	SheltersHandle = 0;
	RoomsHandle = 0;
	PlacedShelters = 0;
	PlacedRooms = 0;
	PlacedOpenings = 0;
	bPlaced = false;
}

void UDreamCityDynamicWorldBridge::PassSkyGlow(const float Glow)
{
#if DDW_INSTALLED
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (!Interface)
	{
		return;
	}
	const float Clamped = FMath::Clamp(Glow, 0.0f, 1.0f);
	if (Clamped <= 0.0f)
	{
		// None: the sky's own glow again.
		if (PassedGlow != 0.0f)
		{
			Interface->ClearSkyGlow();
			PassedGlow = 0.0f;
		}
		return;
	}
	if (FMath::Abs(Clamped - PassedGlow) >= DreamCityDynamicWorldPrivate::GlowStep)
	{
		Interface->SetSkyGlow(Clamped);
		PassedGlow = Clamped;
	}
#endif
}

void UDreamCityDynamicWorldBridge::PassFootprints(const FVector& View)
{
#if DDW_INSTALLED
	using namespace DreamCityDynamicWorldPrivate;
	PassedFootprints = 0;
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	const UWorld* World = GetWorld();
	if (!Interface || !World || !GetDefault<UDreamCityDynamicWorldSettings>()->bFootprints)
	{
		return;
	}
	// What the world's writers say treads round the view this frame -- what the city's own trodden ground draws -- each a
	// footprint at its end, and along it where it is longer than it is wide.
	TArray<FDreamCityTrailStamp> Stamps;
	DreamCity::Trails::StampsNear(*World, FVector2D(View), TreadExtent, MostTreads, Stamps);
	if (Stamps.IsEmpty())
	{
		return;
	}
	const double Step = FMath::Max(double(World->GetDeltaSeconds()), 1.0e-3);
	TArray<FDDWDisturbance> Disturbances;
	Disturbances.Reserve(Stamps.Num());
	for (const FDreamCityTrailStamp& Stamp : Stamps)
	{
		const double Z = Stamp.Z == FDreamCityTrailStamp::UnknownZ ? View.Z : Stamp.Z;
		const FVector2D Way = Stamp.To - Stamp.From;
		const int32 Pieces = FMath::Clamp(int32(Way.Size() / FMath::Max(double(Stamp.Radius), 1.0)), 1, 4);
		for (int32 Piece = 1; Piece <= Pieces && Disturbances.Num() < MostTreads; ++Piece)
		{
			FDDWDisturbance& Disturbance = Disturbances.AddDefaulted_GetRef();
			Disturbance.Location = FVector(Stamp.From + Way * (double(Piece) / Pieces), Z);
			Disturbance.Radius = Stamp.Radius;
			Disturbance.Strength = FMath::Clamp(Stamp.Weight, 0.0f, 1.0f);
			Disturbance.Velocity = FVector(Way / Step, 0.0);
			Disturbance.Kind = Stamp.Weight >= 0.75f ? EDDWDisturbanceKind::Wheel : EDDWDisturbanceKind::Foot;
		}
	}
	Interface->PushDisturbances(Disturbances);
	PassedFootprints = Disturbances.Num();
#endif
}

void UDreamCityDynamicWorldBridge::TakeAgentEvent(const FDreamCityAgentEvent& Event)
{
#if DDW_INSTALLED
	UDDWInterfaceSubsystem* Interface = DynamicWorld.Get();
	if (!Interface || !GetDefault<UDreamCityDynamicWorldSettings>()->bObstacles)
	{
		return;
	}
	// A piece knocked over, broken, bent or kicked: what stood in the wind's way there is not what it was.
	static const FString Piece(TEXT("DreamCity.Event.Piece."));
	if (Event.Tag.ToString().StartsWith(Piece))
	{
		Interface->MarkObstaclesDirty(FBox::BuildAABB(Event.Location, FVector(DreamCityDynamicWorldPrivate::ObstacleReach)));
	}
#endif
}

void UDreamCityDynamicWorldBridge::HearThunder(const FDreamCityThunderHeard& Thunder)
{
	// Heard at the view, and as loud as it is there: those about the view start at it, towards the strike.
	UDreamCityAgentsSubsystem* City = Agents.Get();
	FVector View;
	if (!City || !GetDefault<UDreamCityDynamicWorldSettings>()->bThunder || Thunder.Loudness <= 0.01f || !FindView(View))
	{
		return;
	}
	const FVector2D Toward = FVector2D(Thunder.Location - View).GetSafeNormal();
	City->ReportStimulus(DreamCity::Tags::StimulusThunder, View + FVector(Toward * DreamCityDynamicWorldPrivate::ThunderAhead, 0.0), nullptr,
		FVector::ZeroVector, FMath::Clamp(Thunder.Loudness, 0.0f, 1.0f));
}

void UDreamCityDynamicWorldBridge::TakeWeatherChanged(FName Previous, FName Current)
{
	// Its weather passed again the next frame, however little it moved.
	PassedWeather = FVector3f(-1.0f);
	PassedWind = FVector3f(TNumericLimits<float>::Max());
}
