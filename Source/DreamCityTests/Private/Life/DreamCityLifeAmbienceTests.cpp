// Copyright DreamMoon. All Rights Reserved.

// What of the city's ambience a game keeps (Life.md, Ambience): the game takes the clock and it stands at the game's hour --
// the level's sun at dusk neither, nor the night -- until the game moves it; and with each part turned off the city's own part
// stands: no night at ten in the evening, the season and the fallen leaves as said whatever is asked, no rain, still air,
// no leaves falling or stirred, nothing trodden; what was asked given back as each is on again. And the city brings no sky of
// its own: no atmosphere, sky light, sun, fog, clouds nor post-process.

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityLeaves.h"
#include "DreamCityNight.h"
#include "DreamCityTrails.h"
#include "DreamCityWeather.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeAmbienceTests
{
	/** The world's ambience with Change made to it. */
	void Turn(UWorld& World, TFunctionRef<void(FDreamCityAmbience&)> Change)
	{
		UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(&World);
		check(Ambience);
		FDreamCityAmbience Now = Ambience->GetAmbience();
		Change(Now);
		Ambience->SetAmbience(Now);
	}

	/** A sun in the level, Elevation degrees up, in the afternoon. */
	ADirectionalLight* SunAt(UWorld& World, const double Elevation)
	{
		ADirectionalLight* Sun = World.SpawnActor<ADirectionalLight>();
		if (Sun)
		{
			Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			Sun->SetActorRotation(FRotator(-Elevation, 250.0, 0.0));
		}
		return Sun;
	}

	/** A street of six lamps and four shops' fronts lit at night, as the night's own tests have it. */
	UDreamCityData* LampStreet()
	{
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		for (int32 Index = 0; Index < 6; ++Index)
		{
			FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
			Point.Tags = { DreamCity::PointTags::Light };
			Point.Location = FVector(1000.0 * Index, 0.0, 800.0);
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
			Point.Tags = { DreamCity::PointTags::Light };
			Point.Location = FVector(500.0 + 1000.0 * Index, 600.0, 360.0);
			Point.Lot = FDreamCityId(EDreamCityIdKind::Lot, 100 + Index);
		}
		return Data;
	}

	UMaterialParameterCollection* Collection()
	{
		return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}
}

namespace DreamCityLifeAmbienceTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceClockTest, "DreamCity.Life.Ambience.TheGameTakesTheClockAndItStandsUntilTheGameMovesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceClockTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(&World.Get());
	if (!TestTrue(TEXT("a game world's agents and ambience"), Agents && Ambience))
	{
		return false;
	}
	TestTrue(TEXT("the city's clock unless said, as v3"), Ambience->GetAmbience() == FDreamCityAmbience() && !Agents->IsGameClock());
	const float GameHour = Ambience->GetGameClockHour();
	TestEqual(TEXT("the game's hour 9:17 unless said"), GameHour, 9.2833f, 1e-4f);

	// The level's sun low in the afternoon, the city's night following it and the clock.
	SunAt(World.Get(), 3.0);
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestTrue(TEXT("a city and its night"), City && City->Night))
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	Night.bSetMaterials = false;
	Night.bFollowSun = true;
	Night.bFollowClock = true;
	Agents->SetHourOfDay(15.0f);

	// Taken: held at the game's hour, a jump to it.
	const int32 Before = Agents->GetTimeJump().Serial;
	Turn(World.Get(), [](FDreamCityAmbience& Each) { Each.Clock = EDreamCityClockOwner::Game; });
	TestTrue(TEXT("the game's clock"), Agents->IsGameClock() && Agents->IsClockDriven());
	TestEqual(TEXT("at the game's hour"), Agents->GetHourOfDay(), GameHour, 1e-4f);
	TestEqual(TEXT("a jump to it, from three in the afternoon"), Agents->GetTimeJump().Serial, Before + 1);

	// Ten minutes of the world: the hour stands, the night by it and not by the sun, nothing set back on the clock, no jump.
	const int32 Taken = Agents->GetTimeJump().Serial;
	int32 Moved = 0;
	for (int32 Step = 0; Step < 6000; ++Step)
	{
		Agents->Tick(0.1f);
		if (Step % 100 == 0)
		{
			Night.Refresh(FVector::ZeroVector);
			Moved += FMath::IsNearlyEqual(Agents->GetHourOfDay(), GameHour, 1e-4f) && FMath::IsNearlyEqual(Night.Hour, GameHour, 1e-4f) ? 0 : 1;
		}
	}
	TestEqual(TEXT("ten minutes on, the hour and the night's hour the game's every time"), Moved, 0);
	TestEqual(TEXT("and no jump"), Agents->GetTimeJump().Serial, Taken);
	Agents->SetClockHour(20.0);
	TestEqual(TEXT("what the night or the sun says is not set on it"), Agents->GetHourOfDay(), GameHour, 1e-4f);

	// The game moves it: set, the hour is the game's; let go, it runs on.
	Agents->SetHourOfDay(10.0f);
	TestEqual(TEXT("set by the game"), Agents->GetHourOfDay(), 10.0f, 1e-4f);
	Agents->ReleaseHourOfDay();
	for (int32 Step = 0; Step < 600; ++Step)
	{
		Agents->Tick(0.1f);
	}
	Night.Refresh(FVector::ZeroVector);
	TestTrue(FString::Printf(TEXT("let go, it runs on (%.4f)"), Agents->GetHourOfDay()), Agents->GetHourOfDay() > 10.0f + 1e-4f);
	TestEqual(TEXT("the night by it still, not by the sun"), Night.Hour, Agents->GetHourOfDay(), 1e-3f);

	// Given back: the city's own, the sun's hour again.
	Turn(World.Get(), [](FDreamCityAmbience& Each) { Each.Clock = EDreamCityClockOwner::City; });
	TestFalse(TEXT("the city's clock again"), Agents->IsGameClock() || Agents->IsClockDriven());

	// The game's from the start: at the game's hour from the first, no jump.
	UDreamCityAmbienceDefaults* Defaults = GetMutableDefault<UDreamCityAmbienceDefaults>();
	const FDreamCityAmbience DefaultWas = Defaults->Default;
	ON_SCOPE_EXIT
	{
		Defaults->Default = DefaultWas;
	};
	Defaults->Default.Clock = EDreamCityClockOwner::Game;
	DreamCityTests::FPhysicsWorld Started;
	UDreamCityAgentsSubsystem* StartedAgents = UDreamCityAgentsSubsystem::Get(&Started.Get());
	if (TestNotNull(TEXT("its agents"), StartedAgents))
	{
		TestTrue(TEXT("the game's clock from the start"), StartedAgents->IsGameClock());
		TestEqual(TEXT("at the game's hour"), StartedAgents->GetHourOfDay(), GameHour, 1e-4f);
		TestEqual(TEXT("no jump"), StartedAgents->GetTimeJump().Serial, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceDayNightTest, "DreamCity.Life.Ambience.NoDayAndNightItIsDayAtTenInTheEvening",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceDayNightTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	UMaterialParameterCollection* Values = Collection();
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	UDreamCityShownSubsystem* Shown = World.Get().GetSubsystem<UDreamCityShownSubsystem>();
	if (!TestTrue(TEXT("the collection, a city, its night and what is shown by it"), Values && City && City->Night && Shown))
	{
		return false;
	}
	City->City = LampStreet();
	UDreamCityNightComponent& Night = *City->Night;
	Night.bFollowSun = false;
	Night.bFollowClock = false;
	Night.bSetMaterials = true;
	Night.Hour = 22.0f;
	Night.MaxLights = 5;
	const FVector View(-500.0, 0.0, 200.0);

	Turn(World.Get(), [](FDreamCityAmbience& Each) { Each.bDayNight = false; });
	Night.Refresh(View);
	TestEqual(TEXT("off: no night at ten in the evening"), Night.Night, 0.0f);
	TestEqual(TEXT("the collection's Night none"), UKismetMaterialLibrary::GetScalarParameterValue(&World.Get(), Values, DreamCity::Night::Parameter), 0.0f);
	TestEqual(TEXT("its Hour the hour still"), UKismetMaterialLibrary::GetScalarParameterValue(&World.Get(), Values, DreamCity::Night::HourParameter), 22.0f, 1e-4f);
	TestEqual(TEXT("no light of the city's lit"), Night.LightsShown(), 0);
	TestFalse(TEXT("nothing packed away for the night"), Shown->IsNight());
	TestTrue(TEXT("no MegaLights of the city's"), Night.MegaLightsLit() == EDreamCityMegaLights::Off);
	TInlineComponentArray<UPostProcessComponent*> Post(City);
	TestEqual(TEXT("and no post-process"), Post.Num(), 0);

	Turn(World.Get(), [](FDreamCityAmbience& Each) { Each.bDayNight = true; });
	Night.Refresh(View);
	TestTrue(FString::Printf(TEXT("on again: night (%.2f)"), Night.Night), Night.Night > 0.9f);
	TestTrue(FString::Printf(TEXT("its lights lit (%d)"), Night.LightsShown()), Night.LightsShown() > 0);
	TestTrue(TEXT("what is packed away for the night packed"), Shown->IsNight());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceSeasonsTest, "DreamCity.Life.Ambience.NoSeasonsTheSeasonStandsAsSaidWhateverIsAsked",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceSeasonsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	DreamCityTests::FPhysicsWorld World;
	UWorld* Into = &World.Get();
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bSeasons = false; });
	UDreamCityWeatherLibrary::SetSeason(Into, 3.0f, false);
	UDreamCityWeatherLibrary::SetLitter(Into, 1.0f);
	TestEqual(TEXT("off: the season summer, whatever is asked"), UDreamCityWeatherLibrary::GetSeason(Into), 1.0f, 1e-4f);
	TestEqual(TEXT("and no fallen leaves"), UDreamCityWeatherLibrary::GetLitter(Into), 0.0f);
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.FixedSeason = 2.0f; });
	TestEqual(TEXT("the season it is said to stand at"), UDreamCityWeatherLibrary::GetSeason(Into), 2.0f, 1e-4f);
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bSeasons = true; });
	TestEqual(TEXT("on again: winter, as asked"), UDreamCityWeatherLibrary::GetSeason(Into), 3.0f, 1e-4f);
	TestEqual(TEXT("and the leaves asked"), UDreamCityWeatherLibrary::GetLitter(Into), 1.0f, 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceWeatherTest, "DreamCity.Life.Ambience.NoWeatherNoRainAndDryWhateverIsAsked",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceWeatherTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	DreamCityTests::FPhysicsWorld World;
	UWorld* Into = &World.Get();
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Into);
	if (!TestNotNull(TEXT("the agents"), Agents))
	{
		return false;
	}
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bWeather = false; });
	Agents->SetRain(1.0f);
	FDreamCityWeather Wet;
	Wet.Wetness = 1.0f;
	Wet.Snow = 0.5f;
	Wet.Puddles = 1.0f;
	UDreamCityWeatherLibrary::SetWeather(Into, Wet);
	TestEqual(TEXT("off: no rain for the city's people"), Agents->GetRain(), 0.0f);
	TestFalse(TEXT("none taken for rain"), Agents->IsRaining());
	const FDreamCityWeather Drawn = UDreamCityWeatherLibrary::GetWeather(Into);
	TestTrue(TEXT("dry and clear"), Drawn.Wetness == 0.0f && Drawn.Snow == 0.0f && Drawn.Puddles == 0.0f);
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bWeather = true; });
	TestEqual(TEXT("on again: the rain asked"), Agents->GetRain(), 1.0f);
	const FDreamCityWeather Given = UDreamCityWeatherLibrary::GetWeather(Into);
	TestTrue(TEXT("and the weather asked"), Given.Wetness == 1.0f && Given.Snow == 0.5f && Given.Puddles == 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceWindTest, "DreamCity.Life.Ambience.NoWindStillAirEverywhereWhateverSaysOtherwise",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceWindTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	DreamCityTests::FPhysicsWorld World;
	UWorld* Into = &World.Get();
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bWind = false; });
	UDreamCityWeatherLibrary::SetWind(Into, FVector2D(5.0, 0.0), 0.5f);
	DreamCity::Wind::SetSource(Into, [](const UWorld&, const FVector&, FDreamCityWindSample& Out)
	{
		Out.Velocity = FVector(300.0, 0.0, 0.0);
		return true;
	});
	ON_SCOPE_EXIT
	{
		DreamCity::Wind::SetSource(Into, nullptr);
	};
	int32 Blowing = 0;
	for (const FVector& At : { FVector::ZeroVector, FVector(100000.0, -50000.0, 300.0), FVector(-7000.0, 2000.0, 0.0) })
	{
		Blowing += DreamCity::Wind::At(Into, At).Velocity.IsZero() ? 0 : 1;
	}
	TestEqual(TEXT("off: still air everywhere, the source and the collection whatever they say"), Blowing, 0);
	float Gust = 1.0f;
	TestTrue(TEXT("the collection's wind none, the trees still"), UDreamCityWeatherLibrary::GetWind(Into, Gust).IsZero() && Gust == 0.0f);
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bWind = true; });
	TestEqual(TEXT("on again: the source's"), DreamCity::Wind::At(Into, FVector::ZeroVector).Velocity.X, 300.0, 1e-6);
	TestTrue(TEXT("and the collection's as asked"), UDreamCityWeatherLibrary::GetWind(Into, Gust).Equals(FVector2D(5.0, 0.0)) && Gust == 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceLeavesTest, "DreamCity.Life.Ambience.NoLeavesNoneFallNoneAreStirredAndThoseOutArePutAway",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceLeavesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	// A street tree by the view, on ground where leaves gather everywhere, in autumn, a vehicle going by stirring them.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	FDreamCityPoint& Tree = Data->Points.AddDefaulted_GetRef();
	Tree.Tags = { DreamCity::PointTags::Tree, TEXT("Deciduous") };
	Tree.Location = FVector(6700.0, 6400.0, 0.0);
	Tree.Size = FVector2D(400.0, 760.0);
	Tree.Id = FDreamCityId(EDreamCityIdKind::Instance, 0x0123456789ABCDEFull);
	FDreamCityGroundLeavesMap Map;
	Map.Cell = FIntPoint(0, 0);
	Map.Base = 15.0f;
	Map.Step = 0.1f;
	// A road from 64 to 71 m along y, its gutter gathering them; a sidewalk past its kerb (as the leaves' own test).
	Map.Heights.Init(0, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	Map.Litter.Init(128, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	for (int32 Row = 0; Row < DreamCity::GroundLeaves::Pixels; ++Row)
	{
		const bool bRoad = Row >= 64 && Row < 71;
		for (int32 Column = 0; Column < DreamCity::GroundLeaves::Pixels; ++Column)
		{
			const int32 Pixel = Row * DreamCity::GroundLeaves::Pixels + Column;
			Map.Heights[Pixel] = bRoad ? 0 : 150;
			Map.Litter[Pixel] = bRoad ? (Row >= 69 ? 128 : 0) : (Row == 63 ? 191 : (Row < 63 ? 64 : 128));
		}
	}
	Data->SetGroundLeaves({ Map });
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestTrue(TEXT("a city and its leaves"), City && City->Leaves))
	{
		return false;
	}
	City->City = Data;
	UDreamCityLeavesComponent& Leaves = *City->Leaves;
	Leaves.MaxTrees = 4;
	Leaves.StirPlaces = 8;
	Leaves.StirLeavesAtOnce = 30;
	Leaves.StirRadius = 2000.0f;
	const FVector View(6400.0, 6400.0, 170.0);
	UDreamCityWeatherLibrary::SetSeason(&World.Get(), 2.5f, false);
	UDreamCityWeatherLibrary::SetLitter(&World.Get(), 0.8f);
	FDreamCityStir Car;
	Car.At = View + FVector(500.0, 300.0, -155.0);
	Car.Velocity = FVector(1000.0, 0.0, 0.0);
	Car.Kind = EDreamCityStirKind::Vehicle;
	int32 Cars = 0;
	const FName Source(TEXT("DreamCityAmbienceTest"));
	DreamCity::Leaves::AddStirSource(&World.Get(), Source, [&Car, &Cars](const UWorld&, const FVector&, double, TArray<FDreamCityStir>& Out)
	{
		Car.Key = ++Cars;
		Out.Add(Car);
	});
	ON_SCOPE_EXIT
	{
		DreamCity::Leaves::RemoveStirSource(&World.Get(), Source);
	};
	Leaves.Refresh(View, FVector(1.0, 0.0, 0.0));
	Leaves.Stir(View, 0.1f);
	TestEqual(TEXT("on: its leaves falling"), Leaves.TreesFalling(), 1);
	TestEqual(TEXT("and stirred by the vehicle"), Leaves.StirredLately(EDreamCityStirKind::Vehicle), 1);

	// Off: put away at once, and none however long the world runs, the vehicle going by every time.
	Turn(World.Get(), [](FDreamCityAmbience& Each) { Each.bLeaves = false; });
	int32 Stirred = 0;
	int32 Active = 0;
	for (int32 Step = 0; Step < 60; ++Step)
	{
		Leaves.TickComponent(0.1f, LEVELTICK_All, nullptr);
		Stirred += Leaves.StirredLately(EDreamCityStirKind::Vehicle) + Leaves.StirredLately(EDreamCityStirKind::Gust) + Leaves.StirredLately(EDreamCityStirKind::Whirl);
		Active += Leaves.SystemsActive();
	}
	TestEqual(TEXT("off: none falling"), Leaves.TreesFalling(), 0);
	TestEqual(TEXT("no system of its active"), Active, 0);
	TestEqual(TEXT("none stirred"), Stirred, 0);
	TestFalse(TEXT("and the gust's front none"), Leaves.GustFront().bOn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceTrailsTest, "DreamCity.Life.Ambience.NoTrailsNothingIsTroddenAndTheMaterialsDrawAsWithNone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceTrailsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	UMaterialParameterCollection* Values = Collection();
	IConsoleVariable* On = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Trails"));
	if (!TestNotNull(TEXT("the collection"), Values) || !TestNotNull(TEXT("DreamCity.Trails"), On))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UWorld* Into = &World.Get();
	UDreamCityTrailsSubsystem* Trails = Into->GetSubsystem<UDreamCityTrailsSubsystem>();
	if (!TestNotNull(TEXT("a game's world has the trodden ground"), Trails))
	{
		return false;
	}
	const int32 Was = On->GetInt();
	On->Set(1, ECVF_SetByCode);
	int32 Asked = 0;
	DreamCity::Trails::AddWriter(Into, TEXT("Counted"), [&Asked](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>&) { ++Asked; });
	ON_SCOPE_EXIT
	{
		DreamCity::Trails::RemoveWriter(Into, TEXT("Counted"));
		On->Set(Was, ECVF_SetByCode);
	};
	UKismetMaterialLibrary::SetVectorParameterValue(Into, Values, DreamCity::Trails::Parameter, FLinearColor(0.0f, 0.0f, 6400.0f, 1.0f));
	Turn(*Into, [](FDreamCityAmbience& Each) { Each.bTrails = false; });
	Trails->OnWorldBeginPlay(*Into);
	for (int32 Step = 0; Step < 10; ++Step)
	{
		Trails->Tick(1.0f / 60.0f);
	}
	TestEqual(TEXT("off, the console on: no writer asked what treads"), Asked, 0);
	TestEqual(TEXT("nothing stamped"), Trails->GetLastStamps().Num(), 0);
	TestEqual(TEXT("and the collection says the map is off, so every material draws as with none"),
		UKismetMaterialLibrary::GetVectorParameterValue(Into, Values, DreamCity::Trails::Parameter).A, 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeAmbienceNoSkyTest, "DreamCity.Life.Ambience.TheCityBringsNoSkyOfItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeAmbienceNoSkyTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeAmbienceTests;
	// As a game has it: its clock, no night; a city of lamps run a second of the world, the level's sun low in the afternoon.
	DreamCityTests::FPhysicsWorld World;
	UWorld& Into = World.Get();
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&Into);
	if (!TestNotNull(TEXT("the agents"), Agents))
	{
		return false;
	}
	Turn(Into, [](FDreamCityAmbience& Each)
	{
		Each.Clock = EDreamCityClockOwner::Game;
		Each.bDayNight = false;
	});
	ADirectionalLight* Sun = SunAt(Into, 3.0);
	ADreamCityActor* City = Into.SpawnActor<ADreamCityActor>();
	if (!TestTrue(TEXT("a sun and a city"), Sun && City))
	{
		return false;
	}
	City->City = LampStreet();
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		World.Tick(1.0f / 30.0f);
	}
	if (City->Night)
	{
		// As the view would have it, whatever the night component's own wait between looks.
		City->Night->Refresh(FVector::ZeroVector, FVector(1.0, 0.0, 0.0));
	}
	TArray<FString> Brought;
	for (TObjectIterator<UActorComponent> It; It; ++It)
	{
		const UActorComponent* Each = *It;
		if (Each->GetWorld() != &Into || Each->GetOwner() == Sun || !Each->IsRegistered())
		{
			continue;
		}
		if (Each->IsA<USkyAtmosphereComponent>() || Each->IsA<USkyLightComponent>() || Each->IsA<UDirectionalLightComponent>() || Each->IsA<UExponentialHeightFogComponent>()
			|| Each->IsA<UVolumetricCloudComponent>() || Each->IsA<UPostProcessComponent>())
		{
			Brought.Add(FString::Printf(TEXT("%s of %s"), *Each->GetClass()->GetName(), Each->GetOwner() ? *Each->GetOwner()->GetName() : TEXT("none")));
		}
	}
	TestEqual(FString::Printf(TEXT("no sky, sun, fog, clouds nor post-process of the city's (%s)"), *FString::Join(Brought, TEXT(", "))), Brought.Num(), 0);
	TestEqual(TEXT("the game's hour, the sun at dusk whatever"), Agents->GetHourOfDay(), UDreamCityAmbienceSubsystem::Get(&Into)->GetGameClockHour(), 1e-4f);
	TestEqual(TEXT("and the night's"), City->Night ? City->Night->Hour : -1.0f, Agents->GetHourOfDay(), 1e-4f);
	return true;
}
}

#endif
