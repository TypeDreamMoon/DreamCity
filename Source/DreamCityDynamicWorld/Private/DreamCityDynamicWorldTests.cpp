// Copyright DreamMoon. All Rights Reserved.

// The city in DreamDynamicWorld's world (Environment.md, With DreamDynamicWorld), and without it as ever.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityDynamicWorld.h"
#include "DreamCityLeaves.h"
#include "DreamCityWeather.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if DDW_INSTALLED
#include "DreamDynamicWorldInterface.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDynamicWorldTests
{
	/** A game world of its own, as a game's: every subsystem made for it. */
	struct FTestWorld
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		FTestWorld()
		{
			FrameCounter = GFrameCounter;
			World = UWorld::CreateWorld(EWorldType::Game, false);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
		}

		~FTestWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		void Tick(const int32 Frames, const float DeltaSeconds = 1.0f / 30.0f)
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				World->Tick(LEVELTICK_All, DeltaSeconds);
				++GFrameCounter;
			}
		}
	};

	double HoursApart(const double A, const double B)
	{
		const double Apart = FMath::Abs(A - B);
		return FMath::Min(Apart, 24.0 - Apart);
	}
}

#if DDW_INSTALLED

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDynamicWorldTimeTest, "DreamCity.DynamicWorld.TheCityKeepsItsTimeAndTheGameAsksItAsEver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDynamicWorldTimeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDynamicWorldTests;
	FTestWorld W;
	UDDWInterfaceSubsystem* World = UDDWInterfaceSubsystem::Get(W.World);
	UDreamCityAgentsSubsystem* City = UDreamCityAgentsSubsystem::Get(W.World);
	UDreamCityDynamicWorldBridge* Bridge = UDreamCityDynamicWorldBridge::Get(W.World);
	UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(W.World);
	if (!TestNotNull(TEXT("DreamDynamicWorld's interface"), World) || !TestNotNull(TEXT("the city's agents"), City) || !TestNotNull(TEXT("the bridge"), Bridge)
		|| !TestNotNull(TEXT("the ambience"), Ambience))
	{
		return false;
	}
	TestTrue(TEXT("built with DreamDynamicWorld"), UDreamCityDynamicWorldBridge::IsBuiltWithDynamicWorld());
	World->SetDateTime(FDateTime(2026, 7, 16, 15, 0, 0));
	W.Tick(3);
	if (!TestTrue(TEXT("DreamDynamicWorld's clock runs the world"), World->GetWorldState().bValid))
	{
		return false;
	}
	TestTrue(TEXT("the bridge is the city's time source"), Bridge->IsTimeSource() && City->HasTimeSource());
	TestTrue(FString::Printf(TEXT("the city's hour is DreamDynamicWorld's (%.3f, %.3f)"), City->GetHourOfDay(), World->GetTimeOfDay()),
		HoursApart(City->GetHourOfDay(), World->GetTimeOfDay()) < 0.02);

	// The game sets the city's hour: DreamDynamicWorld's goes there, one jump for the city, not two.
	const int32 Serial = City->GetTimeJump().Serial;
	City->SetHourOfDay(8.0f);
	TestTrue(FString::Printf(TEXT("DreamDynamicWorld's clock set to the city's hour (%.3f)"), World->GetTimeOfDay()), HoursApart(World->GetTimeOfDay(), 8.0) < 0.02);
	W.Tick(5);
	TestEqual(TEXT("one jump for the city"), City->GetTimeJump().Serial, Serial + 1);
	TestTrue(FString::Printf(TEXT("and the city keeps it (%.3f)"), City->GetHourOfDay()), HoursApart(City->GetHourOfDay(), 8.0) < 0.05);

	// DreamDynamicWorld's clock jumped: the city follows, one jump; a night slept through to the same hour, one more.
	World->SetTimeOfDay(20.0f);
	W.Tick(5);
	TestTrue(FString::Printf(TEXT("the city follows DreamDynamicWorld's jump (%.3f)"), City->GetHourOfDay()), HoursApart(City->GetHourOfDay(), 20.0) < 0.05);
	TestEqual(TEXT("one jump for it"), City->GetTimeJump().Serial, Serial + 2);
	World->SetDateTime(World->GetDateTime() + FTimespan::FromDays(1.0));
	W.Tick(5);
	TestEqual(TEXT("a night slept through to the same hour is a jump"), City->GetTimeJump().Serial, Serial + 3);

	// The game takes the clock: DreamDynamicWorld's stands at the game's hour, whatever runs.
	const bool bRanBefore = World->IsClockRunning();
	FDreamCityAmbience Taken = Ambience->GetAmbience();
	Taken.Clock = EDreamCityClockOwner::Game;
	Ambience->SetGameClockHour(9.2833f);
	Ambience->SetAmbience(Taken);
	W.Tick(2);
	TestFalse(TEXT("taken: DreamDynamicWorld's clock stands"), World->IsClockRunning());
	TestTrue(FString::Printf(TEXT("at the game's hour (%.3f)"), World->GetTimeOfDay()), HoursApart(World->GetTimeOfDay(), 9.2833) < 0.02);
	World->SetTimeScale(3600.0f);
	W.Tick(60, 0.5f);
	TestTrue(FString::Printf(TEXT("still there after 30 s at an hour a second (%.3f, the city %.3f)"), World->GetTimeOfDay(), City->GetHourOfDay()),
		HoursApart(World->GetTimeOfDay(), 9.2833) < 0.02 && HoursApart(City->GetHourOfDay(), 9.2833) < 0.02);
	City->SetHourOfDay(17.0f);
	W.Tick(2);
	TestTrue(FString::Printf(TEXT("the game's hour moves both (%.3f, %.3f)"), World->GetTimeOfDay(), City->GetHourOfDay()),
		HoursApart(World->GetTimeOfDay(), 17.0) < 0.02 && HoursApart(City->GetHourOfDay(), 17.0) < 0.02);
	TestFalse(TEXT("and it still stands"), World->IsClockRunning());
	Taken.Clock = EDreamCityClockOwner::City;
	Ambience->SetAmbience(Taken);
	W.Tick(2);
	TestEqual(TEXT("given back, it runs as before"), World->IsClockRunning(), bRanBefore);
	World->SetTimeScale(1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDynamicWorldNatureTest, "DreamCity.DynamicWorld.TheCitysSeasonWeatherWindAndLeavesAreItsAndKeptStillAsAsked",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDynamicWorldNatureTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDynamicWorldTests;
	FTestWorld W;
	UDDWInterfaceSubsystem* World = UDDWInterfaceSubsystem::Get(W.World);
	UDreamCityAgentsSubsystem* City = UDreamCityAgentsSubsystem::Get(W.World);
	UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(W.World);
	if (!TestNotNull(TEXT("DreamDynamicWorld's interface"), World) || !TestNotNull(TEXT("the city's agents"), City) || !TestNotNull(TEXT("the ambience"), Ambience))
	{
		return false;
	}
	World->SetDateTime(FDateTime(2026, 10, 15, 12, 0, 0));
	W.Tick(3);
	if (!TestTrue(TEXT("DreamDynamicWorld's clock runs the world"), World->GetWorldState().bValid))
	{
		return false;
	}
	// The season: DreamDynamicWorld's, the same 0 to 4.
	TestNearlyEqual(FString::Printf(TEXT("the city's season is DreamDynamicWorld's (%.3f)"), World->GetSeason()), UDreamCityWeatherLibrary::GetSeason(W.World),
		World->GetSeason(), 0.011f);
	TestTrue(FString::Printf(TEXT("mid October is autumn (%.3f)"), World->GetSeason()), FMath::Abs(World->GetSeason() - 2.0f) < 0.1f);
	TestNearlyEqual(TEXT("its fallen leaves as the season leaves them"), UDreamCityWeatherLibrary::GetLitter(W.World), DreamCity::Weather::LitterOf(World->GetSeason()), 0.02f);
	// The weather at the view, and the rain the city's people feel.
	const FDDWWorldState& State = World->GetWorldState();
	const FDreamCityWeather Weather = UDreamCityWeatherLibrary::GetWeather(W.World);
	TestNearlyEqual(TEXT("as wet as DreamDynamicWorld's ground at the view"), Weather.Wetness, FMath::Clamp(State.ViewWetness, 0.0f, 1.0f), 0.006f);
	TestNearlyEqual(TEXT("as snowy"), Weather.Snow, FMath::Clamp(State.ViewSnow, 0.0f, 1.0f), 0.006f);
	TestNearlyEqual(TEXT("puddles as its standing water"), Weather.Puddles, FMath::Clamp(State.ViewWater, 0.0f, 1.0f), 0.006f);
	TestNearlyEqual(TEXT("the city's rain is DreamDynamicWorld's"), City->GetRain(), FMath::Clamp(State.Rain + State.Sleet, 0.0f, 1.0f), 1.0e-4f);
	// The wind: the collection's DreamDynamicWorld's global one, m/s; by place, its gameplay wind.
	float Gust = 0.0f;
	const FVector2D Collection = UDreamCityWeatherLibrary::GetWind(W.World, Gust);
	TestTrue(FString::Printf(TEXT("the collection's wind is DreamDynamicWorld's (%s, %s cm/s)"), *Collection.ToString(), *State.WindVelocity.ToString()),
		(Collection - FVector2D(State.WindVelocity.X, State.WindVelocity.Y) / 100.0).GetAbsMax() < 0.011);
	const FVector Somewhere(1234.0, -5678.0, 300.0);
	const FDreamCityWindSample There = DreamCity::Wind::At(W.World, Somewhere);
	TestTrue(TEXT("the wind at a place is DreamDynamicWorld's there"), There.Velocity.Equals(World->SampleWind(Somewhere).Velocity, 0.01));
	// The leaves: DreamDynamicWorld's, the city's own none.
	TestTrue(TEXT("the city's own leaves stand down"), DreamCity::Leaves::IsDrawnElsewhere(W.World));

	// Kept still as asked: the season at the city's, the wind none, the weather none -- the game's calls the same.
	FDreamCityAmbience Still = Ambience->GetAmbience();
	Still.bSeasons = false;
	Still.FixedSeason = 1.0f;
	Still.bWind = false;
	Still.bWeather = false;
	Still.bLeaves = false;
	Ambience->SetAmbience(Still);
	W.Tick(3);
	TestNearlyEqual(TEXT("seasons kept still: DreamDynamicWorld tells the city's"), World->GetSeason(), 1.0f, 1.0e-5f);
	TestNearlyEqual(TEXT("and the city's stands there"), UDreamCityWeatherLibrary::GetSeason(W.World), 1.0f, 1.0e-5f);
	TestTrue(TEXT("wind kept still: none at any place"), DreamCity::Wind::At(W.World, Somewhere).Velocity.IsNearlyZero());
	TestEqual(TEXT("weather kept still: no rain for the city's people"), City->GetRain(), 0.0f);
	TestFalse(TEXT("leaves kept still: DreamDynamicWorld draws none"), World->IsDrawingLeaves());
	Still.bSeasons = true;
	Still.bWind = true;
	Still.bWeather = true;
	Still.bLeaves = true;
	Ambience->SetAmbience(Still);
	W.Tick(3);
	TestTrue(FString::Printf(TEXT("seasons on again: its own season again (%.3f)"), World->GetSeason()), FMath::Abs(World->GetSeason() - 2.0f) < 0.1f);
	TestNearlyEqual(TEXT("and the city's with it"), UDreamCityWeatherLibrary::GetSeason(W.World), World->GetSeason(), 0.011f);
	return true;
}

#else

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDynamicWorldWithoutTest, "DreamCity.DynamicWorld.WithoutItTheCityKeepsItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDynamicWorldWithoutTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDynamicWorldTests;
	FTestWorld W;
	TestFalse(TEXT("built without DreamDynamicWorld"), UDreamCityDynamicWorldBridge::IsBuiltWithDynamicWorld());
	TestNull(TEXT("no bridge made"), UDreamCityDynamicWorldBridge::Get(W.World));
	W.Tick(3);
	const UDreamCityAgentsSubsystem* City = UDreamCityAgentsSubsystem::Get(W.World);
	if (TestNotNull(TEXT("the city's agents"), City))
	{
		TestFalse(TEXT("the city's clock its own"), City->HasTimeSource());
	}
	TestFalse(TEXT("the city draws its own leaves"), DreamCity::Leaves::IsDrawnElsewhere(W.World));
	const FDreamCityWindSample Still = DreamCity::Wind::At(W.World, FVector(100.0, 200.0, 0.0));
	TestTrue(TEXT("and its own wind: none unless set"), Still.Velocity.IsNearlyZero());
	return true;
}

#endif

#endif
