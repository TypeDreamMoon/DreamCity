// Copyright DreamMoon. All Rights Reserved.

// The city in DreamDynamicWorld's world (Environment.md, With DreamDynamicWorld), and without it as ever.

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityDynamicWorld.h"
#include "DreamCityDynamicWorldPlaces.h"
#include "DreamCityLeaves.h"
#include "DreamCityStimuli.h"
#include "DreamCityTrails.h"
#include "DreamCityWeather.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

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

	/** A city of roads and a shop's room, made by hand: round (50 m, 0) a road 8 m up along X, 100 m long and 12 m wide with
	 *  2 m walkways; another 80 m off, 200 m long, its points every 10 m; a tunnel 6 m down, 50 m off; a road on the ground; a
	 *  road up 400 m off; and a shop's room 4 by 6 m, 3.5 m high, a door and a window in its south wall. */
	UDreamCityData* MakeCity()
	{
		UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		const auto Road = [City](const int32 Layer, const double Width, const double Sidewalk, TArray<FVector> Points)
		{
			FDreamCitySubEdge& Each = City->Network.SubEdges.AddDefaulted_GetRef();
			Each.Layer = Layer;
			Each.Width = Width;
			Each.Sidewalk = Sidewalk;
			Each.Points = MoveTemp(Points);
		};
		Road(1, 1200.0, 200.0, { FVector(0.0, 0.0, 800.0), FVector(10000.0, 0.0, 800.0) });
		TArray<FVector> Long;
		for (int32 Point = 0; Point <= 20; ++Point)
		{
			Long.Add(FVector(Point * 1000.0, -8000.0, 800.0));
		}
		Road(1, 1200.0, 200.0, MoveTemp(Long));
		Road(-1, 800.0, 0.0, { FVector(0.0, 5000.0, -600.0), FVector(3000.0, 5000.0, -600.0) });
		Road(0, 1200.0, 200.0, { FVector(0.0, 3000.0, 0.0), FVector(10000.0, 3000.0, 0.0) });
		Road(1, 1200.0, 200.0, { FVector(0.0, 40000.0, 800.0), FVector(1000.0, 40000.0, 800.0) });

		FDreamCityRoom& Room = City->Rooms.AddDefaulted_GetRef();
		Room.Polygon = { FVector2f(0.0f, -2000.0f), FVector2f(400.0f, -2000.0f), FVector2f(400.0f, -1400.0f), FVector2f(0.0f, -1400.0f) };
		Room.Base = 0.0f;
		Room.Height = 350.0f;
		Room.Holes.AddDefaulted_GetRef().Set(0, EDreamCityRoomOpening::Door, 100.0, 220.0, 0.0, 220.0);
		Room.Holes.AddDefaulted_GetRef().Set(0, EDreamCityRoomOpening::Window, 250.0, 380.0, 80.0, 250.0);
		return City;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDynamicWorldPlacesTest, "DreamCity.DynamicWorld.ItIsToldOfTheCitysRoofsRoomsTreadsAndLightsAndItsThunderStartlesThePeople",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDynamicWorldPlacesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDynamicWorldTests;
	FTestWorld W;
	UDDWInterfaceSubsystem* World = UDDWInterfaceSubsystem::Get(W.World);
	UDreamCityAgentsSubsystem* City = UDreamCityAgentsSubsystem::Get(W.World);
	UDreamCityDynamicWorldBridge* Bridge = UDreamCityDynamicWorldBridge::Get(W.World);
	if (!TestNotNull(TEXT("DreamDynamicWorld's interface"), World) || !TestNotNull(TEXT("the city's agents"), City) || !TestNotNull(TEXT("the bridge"), Bridge))
	{
		return false;
	}
	// A player at the world's middle, where DreamDynamicWorld's view is too.
	W.World->AddController(W.World->SpawnActor<APlayerController>());
	DreamCity::Trails::AddWriter(W.World, TEXT("BridgeTest"), [](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>& Out)
	{
		FDreamCityTrailStamp Stamp;
		Stamp.From = FVector2D(0.0, 0.0);
		Stamp.To = FVector2D(60.0, 0.0);
		Stamp.Radius = 20.0f;
		Stamp.Weight = 0.5f;
		Stamp.Z = 0.0;
		Out.Add(Stamp);
	});
	ON_SCOPE_EXIT { DreamCity::Trails::RemoveWriter(W.World, TEXT("BridgeTest")); };
	W.Tick(2);
	TestEqual(TEXT("what treads by the view packs its ground, a footprint each stamp's width along it"), Bridge->NumFootprintsPassed(), 3);

	// The roofs and rooms near the view: under the raised road and in the tunnel nothing falls; on the road, or beside it, it does.
	const TStrongObjectPtr<UDreamCityData> Made(MakeCity());
	const FVector View(5000.0, 0.0, 0.0);
	Bridge->PassPlaces({ Made.Get() }, View);
	TestEqual(TEXT("a roof under each stretch of the raised roads near, one over the tunnel's"), Bridge->NumShelters(), 6);
	TestEqual(TEXT("the shop's room"), Bridge->NumRooms(), 1);
	TestEqual(TEXT("its door and window"), Bridge->NumOpenings(), 2);
	TestTrue(TEXT("sheltered under the raised road"), World->IsSheltered(FVector(5000.0, 0.0, 300.0)));
	TestTrue(TEXT("and in the tunnel"), World->IsSheltered(FVector(1500.0, 5000.0, -450.0)));
	TestFalse(TEXT("not on the raised road"), World->IsSheltered(FVector(5000.0, 0.0, 1000.0)));
	TestFalse(TEXT("nor beside it"), World->IsSheltered(FVector(5000.0, 2000.0, 300.0)));
	Bridge->PassPlaces({}, View);
	TestEqual(TEXT("no city, no roofs"), Bridge->NumShelters(), 0);
	TestFalse(TEXT("nor any shelter left under the road"), World->IsSheltered(FVector(5000.0, 0.0, 300.0)));

	// The city's lights on the night sky: passed as they move a hundredth, none the sky's own.
	Bridge->PassSkyGlow(0.5f);
	TestEqual(TEXT("its lights glow on the sky"), Bridge->GetPassedSkyGlow(), 0.5f);
	Bridge->PassSkyGlow(0.504f);
	TestEqual(TEXT("not passed again for less than a hundredth"), Bridge->GetPassedSkyGlow(), 0.5f);
	Bridge->PassSkyGlow(0.0f);
	TestEqual(TEXT("none, the sky's own"), Bridge->GetPassedSkyGlow(), 0.0f);

	// Thunder at the view startles the city's people about it, as loud as it is.
	World->StrikeLightning(FVector::ZeroVector, 0.5f);
	const FDreamCityStimulus* Heard = City->GetStimuli().FindByPredicate([](const FDreamCityStimulus& Each) { return Each.Tag == DreamCity::Tags::StimulusThunder; });
	if (TestNotNull(TEXT("thunder heard is a stimulus"), Heard))
	{
		TestNearlyEqual(TEXT("as strong as it is loud"), Heard->Strength, 0.35f * 0.5f, 1e-3f);
		TestTrue(TEXT("by the view"), FVector::Dist(Heard->Origin, FVector::ZeroVector) < 1.0);
	}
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDynamicWorldPlaceShapesTest, "DreamCity.DynamicWorld.RoofsOverRaisedRoadsAndTunnelsAndShopsRoomsWithTheirDoorsAndWindows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDynamicWorldPlaceShapesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDynamicWorldTests;
	using namespace DreamCity::DynamicWorldPlaces;
	const TStrongObjectPtr<UDreamCityData> Made(MakeCity());
	const FVector View(5000.0, 0.0, 0.0);

	TArray<FPlaceBox> Decks;
	AddShelters(*Made, View, 15000.0, false, Decks);
	TestEqual(TEXT("under the raised roads within 150 m: one under the short one, the long one in 60 m stretches"), Decks.Num(), 5);
	const FPlaceBox* Under = Decks.FindByPredicate([](const FPlaceBox& Box) { return FMath::Abs(Box.Transform.GetLocation().Y) < 1.0; });
	if (TestNotNull(TEXT("the box under the near road"), Under))
	{
		TestTrue(FString::Printf(TEXT("from a metre under its deck 8 m down, its length and as wide as it and its walkways: %s, %s"), *Under->Transform.GetLocation().ToString(), *Under->Extent.ToString()),
			Under->Transform.GetLocation().Equals(FVector(5000.0, 0.0, 300.0), 0.5) && Under->Extent.Equals(FVector(5050.0, 800.0, 400.0), 0.5) && !Under->bClosed);
		TestEqual(TEXT("the view under it"), Under->Distance, 0.0);
	}
	TArray<double> Lengths;
	for (const FPlaceBox& Box : Decks)
	{
		if (Box.Transform.GetLocation().Y < -7000.0)
		{
			Lengths.Add(Box.Extent.X);
		}
	}
	Lengths.Sort();
	TestTrue(TEXT("the long road in three 60 m stretches and the 20 m left"), Lengths.Num() == 4 && FMath::IsNearlyEqual(Lengths[0], 1050.0, 0.5) && FMath::IsNearlyEqual(Lengths[3], 3050.0, 0.5));

	TArray<FPlaceBox> Tunnels;
	AddShelters(*Made, View, 15000.0, true, Tunnels);
	if (TestEqual(TEXT("over the tunnel's road"), Tunnels.Num(), 1))
	{
		TestTrue(FString::Printf(TEXT("from just under its road 6 m up, closed round: %s, %s"), *Tunnels[0].Transform.GetLocation().ToString(), *Tunnels[0].Extent.ToString()),
			Tunnels[0].Transform.GetLocation().Equals(FVector(1500.0, 5000.0, -325.0), 0.5) && Tunnels[0].Extent.Equals(FVector(1550.0, 400.0, 325.0), 0.5) && Tunnels[0].bClosed);
	}
	Decks.Append(Tunnels);
	KeepNearest(Decks, 3);
	TestTrue(TEXT("the nearest kept, nearest first"), Decks.Num() == 3 && Decks[0].Distance <= Decks[1].Distance && Decks[1].Distance <= Decks[2].Distance && Decks[0].Distance == 0.0);

	TArray<FPlaceRoom> Rooms;
	AddRooms(*Made, View, 8000.0, Rooms);
	if (TestEqual(TEXT("the shop's room within 80 m"), Rooms.Num(), 1))
	{
		const FPlaceRoom& Room = Rooms[0];
		TestTrue(FString::Printf(TEXT("a box round it along its longest wall: %s, %s"), *Room.Box.Transform.GetLocation().ToString(), *Room.Box.Extent.ToString()),
			Room.Box.Transform.GetLocation().Equals(FVector(200.0, -1700.0, 175.0), 0.5) && Room.Box.Extent.Equals(FVector(300.0, 200.0, 175.0), 0.5)
			&& Room.Box.Transform.GetRotation().GetForwardVector().Equals(FVector(0.0, 1.0, 0.0), 1e-3));
		if (TestEqual(TEXT("its door and its window"), Room.Openings.Num(), 2))
		{
			const FPlaceOpening& Door = Room.Openings[0];
			const FPlaceOpening& Window = Room.Openings[1];
			TestTrue(FString::Printf(TEXT("the door in the south wall, facing out of it: %s"), *Door.Transform.GetLocation().ToString()),
				Door.bDoor && Door.Transform.GetLocation().Equals(FVector(160.0, -2000.0, 110.0), 0.5) && Door.Transform.GetRotation().GetForwardVector().Equals(FVector(0.0, -1.0, 0.0), 1e-3)
				&& FMath::IsNearlyEqual(Door.Width, 120.0f, 0.5f) && FMath::IsNearlyEqual(Door.Height, 220.0f, 0.5f));
			TestTrue(FString::Printf(TEXT("the window beside it: %s"), *Window.Transform.GetLocation().ToString()),
				!Window.bDoor && Window.Transform.GetLocation().Equals(FVector(315.0, -2000.0, 165.0), 0.5) && FMath::IsNearlyEqual(Window.Width, 130.0f, 0.5f) && FMath::IsNearlyEqual(Window.Height, 170.0f, 0.5f));
		}
	}
	Rooms.Reset();
	AddRooms(*Made, FVector(50000.0, 0.0, 0.0), 8000.0, Rooms);
	TestEqual(TEXT("none from 500 m"), Rooms.Num(), 0);

	FDreamCityNightLight Light;
	TestEqual(TEXT("no glow by day"), SkyGlow(0.0f, Light), 0.0f);
	TestEqual(TEXT("all of it at night, lit as the city lights it"), SkyGlow(1.0f, Light), 1.0f);
	Light.Shops = Light.Windows = Light.Lamps = 0.5f;
	TestEqual(TEXT("half lit, half"), SkyGlow(1.0f, Light), 0.5f);
	Light.Shops = Light.Windows = Light.Lamps = 3.0f;
	TestEqual(TEXT("at most all of it"), SkyGlow(0.8f, Light), 1.0f);

	const FDreamCityStimulusKind* Thunder = DreamCity::Stimuli::KindOf(DreamCity::Tags::StimulusThunder);
	if (TestNotNull(TEXT("thunder is a stimulus of the library's"), Thunder))
	{
		TestTrue(TEXT("felt within 120 m, a little more than noticed when loudest"), Thunder->Radius == 12000.0f && Thunder->Strength == 0.35f);
	}
	return true;
}

#endif
