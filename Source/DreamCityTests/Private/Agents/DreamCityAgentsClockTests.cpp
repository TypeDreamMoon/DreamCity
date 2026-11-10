// Copyright DreamMoon. All Rights Reserved.

// The city's clock and what its agents share: the clock runs scaled, stands while paused, and its hour runs with it or is
// held; in a world, the traffic, the crowd and the trains all keep the one clock -- faster, slower, standing with it -- the
// crowd finds the traffic of its city wherever it is, a new round makes every one of them afresh, and the trains tell when
// they come to a station and leave it.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCity.h"
#include "DreamCityClock.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClockTest, "DreamCity.Agents.Clock.RunsScaledStandsWhilePausedAndHoldsTheHour",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityClockTest::RunTest(const FString& Parameters)
{
	FDreamCityClock Clock;
	TestEqual(TEXT("a second of the world's is one of the clock's"), Clock.Advance(1.0), 1.0);
	Clock.TimeScale = 3.0;
	TestEqual(TEXT("three times as fast, three"), Clock.Advance(1.0), 3.0);
	Clock.bPaused = true;
	TestEqual(TEXT("paused, none"), Clock.Advance(1.0), 0.0);
	TestEqual(TEXT("and the clock's time is what it ran"), Clock.Time, 4.0);

	// The hour: from 8, a day every 24 hours of the clock; set, held, wrapped past midnight.
	FDreamCityClock Day;
	Day.Advance(5400.0);
	TestTrue(TEXT("an hour and a half past eight is half past nine"), FMath::IsNearlyEqual(Day.HourOfDay(), 9.5, 1e-9));
	Day.SetHourOfDay(23.0);
	TestTrue(TEXT("set to eleven at night, it is"), FMath::IsNearlyEqual(Day.HourOfDay(), 23.0, 1e-9));
	Day.Advance(7200.0);
	TestTrue(TEXT("and two hours on, one in the morning"), FMath::IsNearlyEqual(Day.HourOfDay(), 1.0, 1e-9));
	Day.bHourHeld = true;
	Day.HeldHour = 9.0 + 17.0 / 60.0;
	Day.Advance(3600.0);
	TestTrue(TEXT("held at 9:17, an hour on it is still 9:17"), FMath::IsNearlyEqual(Day.HourOfDay(), 9.0 + 17.0 / 60.0, 1e-9));
	TestEqual(TEXT("while the clock runs on"), Day.Time, 5400.0 + 7200.0 + 3600.0);

	// A day of the clock's can be shorter than the world's: an hour of the day every 2.5 minutes.
	FDreamCityClock Fast;
	Fast.DayLength = 3600.0;
	Fast.Advance(150.0);
	TestTrue(TEXT("a day an hour long, 150 s makes an hour"), FMath::IsNearlyEqual(Fast.HourOfDay(), 9.0, 1e-9));
	return true;
}

namespace DreamCityAgentsClockTests
{
	constexpr float Frame = 1.0f / 30.0f;

	FDreamCityViewer Viewer()
	{
		FDreamCityViewer Out;
		Out.Location = FVector(0.0, 0.0, 1000.0);
		Out.Forward = FVector::ForwardVector;
		Out.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Out;
	}

	/** A loop 100 m round the grid's middle, 12 m up, a station a quarter round it and another three quarters. */
	FDreamCityTransit Loop()
	{
		FDreamCityDefinition Definition;
		Definition.City = TEXT("Clock");
		FDreamCityRailClass& Metro = Definition.RailClasses.AddDefaulted_GetRef();
		Metro.Name = TEXT("Metro");
		Metro.Platform = 4000.0;
		FDreamCityRailLine& Line = Definition.Rails.AddDefaulted_GetRef();
		Line.Name = TEXT("Loop");
		Line.Class = TEXT("Metro");
		Line.Source = FGuid(1, 2, 3, 4);
		Line.bClosed = true;
		for (int32 Step = 0; Step < 48; ++Step)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Step / 48.0;
			Line.Points.Add(FVector(10000.0 * FMath::Cos(Angle), 10000.0 * FMath::Sin(Angle), 1200.0));
		}
		for (const double Share : { 0.25, 0.75 })
		{
			FDreamCityStationDefinition& Station = Definition.Stations.AddDefaulted_GetRef();
			Station.Name = Share < 0.5 ? TEXT("North") : TEXT("South");
			Station.Line = TEXT("Loop");
			Station.Share = Share;
		}
		return DreamCity::BuildTransit(Definition, FDreamCityId()).Transit;
	}

	/** The traffic, the crowd and the trains of a city, each on an actor of its own, ticked a frame at a time with the world. */
	struct FCity
	{
		UDreamCityTrafficComponent* Traffic = nullptr;
		UDreamCityCrowdComponent* Crowd = nullptr;
		UDreamCityTrainsComponent* Trains = nullptr;

		FCity(UWorld& World, UDreamCityData& City)
		{
			const auto Holder = [&World]() { return World.SpawnActor<AActor>(); };
			AActor* ForTraffic = Holder();
			Traffic = NewObject<UDreamCityTrafficComponent>(ForTraffic);
			Traffic->City = &City;
			Traffic->bActors = false;
			Traffic->MaxVehicles = 40;
			Traffic->Density = 30.0f;
			Traffic->SpawnRadius = 15000.0f;
			Traffic->MinSpawnDistance = 3000.0f;
			Traffic->DespawnRadius = 18000.0f;
			Traffic->SetViewers({ Viewer() });
			ForTraffic->SetRootComponent(Traffic);
			Traffic->RegisterComponent();

			AActor* ForCrowd = Holder();
			Crowd = NewObject<UDreamCityCrowdComponent>(ForCrowd);
			Crowd->City = &City;
			Crowd->bActors = false;
			Crowd->MaxPeople = 60;
			Crowd->Density = 60.0f;
			Crowd->SpawnRadius = 15000.0f;
			Crowd->MinSpawnDistance = 3000.0f;
			Crowd->DespawnRadius = 18000.0f;
			Crowd->SetViewers({ Viewer() });
			ForCrowd->SetRootComponent(Crowd);
			Crowd->RegisterComponent();

			AActor* ForTrains = Holder();
			Trains = NewObject<UDreamCityTrainsComponent>(ForTrains);
			Trains->City = &City;
			Trains->bActors = false;
			Trains->Headway = 30.0f;
			Trains->Dwell = 5.0f;
			Trains->SetViewers({ Viewer() });
			ForTrains->SetRootComponent(Trains);
			Trains->RegisterComponent();
		}

		void Tick(DreamCityTests::FPhysicsWorld& World, const int32 Frames) const
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
				Crowd->TickComponent(Frame, LEVELTICK_All, nullptr);
				Trains->TickComponent(Frame, LEVELTICK_All, nullptr);
				World.Tick(Frame);
			}
		}
	};

	bool Told(const UDreamCityAgentsSubsystem& Agents, const FGameplayTag& Tag)
	{
		return Agents.GetRecentEvents().ContainsByPredicate([&Tag](const FDreamCityAgentEvent& Event) { return Event.Tag.MatchesTag(Tag); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentsClockTest, "DreamCity.Agents.Subsystem.TheTrafficTheCrowdAndTheTrainsKeepOneClock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentsClockTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityAgentsClockTests;
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	City->Transit = Loop();
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("a game world has the city's agents subsystem"), Agents))
	{
		return true;
	}
	const FCity Streets(World.Get(), *City);
	Streets.Tick(World, 60);
	if (!TestTrue(TEXT("the traffic, the crowd and the trains are made"), Streets.Traffic->GetSim() && Streets.Crowd->GetSim() && Streets.Trains->NumTrains() > 0))
	{
		return true;
	}
	TestTrue(TEXT("the crowd finds the traffic of its city, on another actor"), Streets.Crowd->GetTraffic() == Streets.Traffic);

	// All on the one clock: where it is, they are, within a step.
	const auto Keeping = [&](const TCHAR* What)
	{
		const double Now = Agents->GetTime();
		TestTrue(FString::Printf(TEXT("%s: the traffic at %.3f s, the clock at %.3f s"), What, Streets.Traffic->GetSim()->GetTime(), Now),
			FMath::Abs(Streets.Traffic->GetSim()->GetTime() - Now) < 0.1);
		TestTrue(FString::Printf(TEXT("%s: the crowd at %.3f s"), What, Streets.Crowd->GetSim()->GetTime()), FMath::Abs(Streets.Crowd->GetSim()->GetTime() - Now) < 0.1);
		TestTrue(FString::Printf(TEXT("%s: the trains at %.3f s"), What, Streets.Trains->GetTime()), FMath::Abs(Streets.Trains->GetTime() - Now) < 0.1);
	};
	Keeping(TEXT("as it is"));
	TestTrue(TEXT("two seconds in, at eight in the morning and a little"), FMath::IsNearlyEqual(Agents->GetHourOfDay(), 8.0f + 2.0f / 3600.0f, 1e-4f));

	// Twice as fast: two seconds of the city's to one of the world's.
	Agents->SetTimeScale(2.0f);
	const double Before = Agents->GetTime();
	Streets.Tick(World, 30);
	TestTrue(FString::Printf(TEXT("twice as fast, a second makes two: %.3f"), Agents->GetTime() - Before), FMath::IsNearlyEqual(Agents->GetTime() - Before, 2.0, 1e-3));
	Keeping(TEXT("twice as fast"));

	// Paused: everything stands where it is.
	Agents->SetTimeScale(1.0f);
	Agents->SetPaused(true);
	const double Stood = Streets.Traffic->GetSim()->GetTime();
	const double TrainsStood = Streets.Trains->GetTime();
	Streets.Tick(World, 30);
	TestTrue(TEXT("paused, the traffic and the trains stand"), Streets.Traffic->GetSim()->GetTime() == Stood && Streets.Trains->GetTime() == TrainsStood);
	Agents->SetPaused(false);

	// The hour held at 9:17: the agents run on, the hour does not.
	Agents->HoldHourOfDay(9.0f + 17.0f / 60.0f);
	Streets.Tick(World, 30);
	TestTrue(TEXT("held at 9:17, it stays 9:17"), FMath::IsNearlyEqual(Agents->GetHourOfDay(), 9.0f + 17.0f / 60.0f, 1e-4f));
	Keeping(TEXT("with the hour held"));

	// The trains, ten times as fast, tell when they come to a station and leave it.
	Agents->SetTimeScale(10.0f);
	Streets.Tick(World, 300);
	TestTrue(TEXT("a train came to a station"), Told(*Agents, DreamCity::Tags::TrainArrived));
	TestTrue(TEXT("and left one"), Told(*Agents, DreamCity::Tags::TrainDeparted));
	const FDreamCityAgentEvent* Arrived = Agents->GetRecentEvents().FindByPredicate([](const FDreamCityAgentEvent& Event) { return Event.Tag == DreamCity::Tags::TrainArrived; });
	TestTrue(TEXT("telling which line, train and station"), Arrived && Arrived->Line == 0 && Arrived->Train != INDEX_NONE && (Arrived->Station == 0 || Arrived->Station == 1));
	Agents->SetTimeScale(1.0f);

	// A new round: the clock at 0, and everything made afresh.
	const int32 Made = Streets.Traffic->GetTimesMade();
	Agents->ResetRound();
	TestTrue(TEXT("a new round is told"), Told(*Agents, DreamCity::Tags::RoundReset) && Agents->GetRound() == 1);
	Streets.Tick(World, 1);
	TestEqual(TEXT("the traffic made afresh"), Streets.Traffic->GetTimesMade(), Made + 1);
	TestTrue(FString::Printf(TEXT("the trains back at the start of their timetable: %.3f s"), Streets.Trains->GetTime()), Streets.Trains->GetTime() < 0.1);
	Keeping(TEXT("in the new round"));
	return true;
}

#endif
