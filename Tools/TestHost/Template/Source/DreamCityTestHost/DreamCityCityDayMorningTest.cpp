// Copyright DreamMoon. All Rights Reserved.

// The first step of v3's "a city's day" demo, headless: the morning (Life.md). The clock held at six, then put on to half
// past eight: more of the city's people out, more of them on their way to the stations, more traffic, the shops open and their
// fronts and signs lit -- each as a number said, and judged against what the city's routines and hours make of the morning.
// On TokyoDay (DREAMCITY_CITYDAY_CITY names another); not run where the city is not in the host: it is in the main host's and
// those it is copied to alone.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLife.h"
#include "DreamCityNight.h"
#include "DreamCityPlaces.h"
#include "DreamCityTrafficComponent.h"
#include "Engine/World.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityDayMorningTest
{
	const TCHAR* const TokyoDay = TEXT("/Game/DreamCity/TokyoDay.TokyoDay");

	/** What the morning is at an hour: the crowd's people, how many go somewhere, to a station, on their way to work or school;
	 *  the traffic's vehicles; the shops open; the shops' fronts' windows and signs lit; their shutters up. */
	struct FMorning
	{
		double Hour = 0.0;
		int32 People = 0;
		int32 Going = 0;
		int32 ToStations = 0;
		int32 Commuting = 0;
		int32 Vehicles = 0;
		int32 Shops = 0;
		int32 ShopsOpen = 0;
		int32 Fronts = 0;
		int32 FrontsLit = 0;
		int32 Signs = 0;
		int32 SignsLit = 0;
		int32 Shutters = 0;
		int32 ShuttersUp = 0;

		double StationShare() const
		{
			return Going > 0 ? double(ToStations) / Going : 0.0;
		}

		FString ToString() const
		{
			return FString::Printf(TEXT("%05.2f: %d people, %d going somewhere, %d of them to a station (%.0f %%), %d on their way to work or school; ")
				TEXT("%d vehicles; %d of %d shops open; %d of %d shop front windows lit, %d of %d signs; %d of %d shutters up"),
				Hour, People, Going, ToStations, 100.0 * StationShare(), Commuting, Vehicles, ShopsOpen, Shops, FrontsLit, Fronts, SignsLit, Signs, ShuttersUp, Shutters);
		}
	};

	/** The morning of City in World at Hour, its crowd's and traffic's as they are now. */
	FMorning MorningOf(const UWorld& World, const UDreamCityData& City, const UDreamCityCrowdComponent& Crowd, const UDreamCityTrafficComponent& Traffic, const double Hour)
	{
		FMorning Out;
		Out.Hour = Hour;
		// The crowd's: going to a station is having one of its ways up as one's goal (FDreamCityPlace::Station).
		const FDreamCityPlaces* Places = Crowd.GetPlaces();
		TSet<TPair<int32, int32>> Stations;
		if (Places)
		{
			for (const FDreamCityPlace& Place : Places->GetPlaces())
			{
				if (Place.Station != INDEX_NONE && Place.WalkEdge != INDEX_NONE)
				{
					Stations.Add({ Place.WalkEdge, FMath::RoundToInt32(Place.WalkDistance) });
				}
			}
		}
		if (const FDreamCityCrowdSim* Sim = Crowd.GetSim())
		{
			Sim->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				++Out.People;
				if (Person.GoalEdge != INDEX_NONE)
				{
					++Out.Going;
					Out.ToStations += Stations.Contains({ Person.GoalEdge, FMath::RoundToInt32(Person.GoalDistance) }) ? 1 : 0;
				}
				Out.Commuting += Crowd.GetActivity(int32(Person.Number)) == EDreamCityActivity::Commute ? 1 : 0;
			});
		}
		Out.Vehicles = Traffic.NumVehicles();
		// The shops, as the world has them open (a game's say included).
		for (const FDreamCityShop& Shop : DreamCity::Life::ShopsOf(City))
		{
			++Out.Shops;
			Out.ShopsOpen += DreamCity::Life::IsOpen(&World, City, Shop.Shop, Hour) ? 1 : 0;
		}
		// Their fronts' windows and signs as their materials light them, their shutters as they roll them: by the hours each
		// piece keeps (Life.md, Windows and signs; Shutters).
		for (const FDreamCityInstanceGroup& Group : City.Instances)
		{
			for (const FVector3f& Light : Group.Lights)
			{
				if (Light.Z < 1.0f)
				{
					continue;
				}
				if (Light.X == DreamCity::Windows::Shop)
				{
					++Out.Fronts;
					Out.FrontsLit += DreamCity::Night::WindowLit(Light, 0.0f, Hour) ? 1 : 0;
				}
				else if (Light.X == 0.0f)
				{
					++Out.Signs;
					Out.SignsLit += DreamCity::Night::WindowLit(Light, 0.0f, Hour) ? 1 : 0;
				}
				else if (Light.X == DreamCity::Windows::WhileShut)
				{
					++Out.Shutters;
					Out.ShuttersUp += DreamCity::Life::ShownAt(Light, Hour) < 0.5f ? 1 : 0;
				}
			}
		}
		return Out;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostCityDayMorningTest, "DreamCityHost.CityDay.TheMorningPeopleGoToTheStationsTheTrafficGrowsTheShopsOpen",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityHostCityDayMorningTest::RunTest(const FString& Parameters)
	{
		const FString Named = FPlatformMisc::GetEnvironmentVariable(TEXT("DREAMCITY_CITYDAY_CITY"));
		const FString Path = Named.IsEmpty() ? FString(TokyoDay) : (Named.Contains(TEXT(".")) ? Named : Named + TEXT(".") + FPaths::GetBaseFilename(Named));
		UDreamCityData* City = LoadObject<UDreamCityData>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!City)
		{
			AddInfo(FString::Printf(TEXT("no %s in this host: not run"), *Path));
			return true;
		}
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(World);
		if (!TestNotNull(TEXT("the world's agents"), Agents))
		{
			return false;
		}
		// Six in the morning, the clock held; the city's crowd and traffic, as many as the routines and the tide have about the players, no cap to stop them short.
		Agents->HoldHourOfDay(6.0f);
		AActor* Holder = World->SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
		Crowd->City = City;
		Crowd->bActors = false;
		Crowd->MaxPeople = 1500;
		Holder->SetRootComponent(Crowd);
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = City;
		Traffic->bActors = false;
		Traffic->MaxVehicles = 1000;
		Crowd->RegisterComponent();
		Traffic->RegisterComponent();
		// Its places made, as a big city's are, over a few frames.
		for (int32 Frame = 0; Frame < 600 && !Crowd->GetPlaces(); ++Frame)
		{
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		int32 NumStations = 0;
		if (const FDreamCityPlaces* Places = Crowd->GetPlaces())
		{
			for (const FDreamCityPlace& Place : Places->GetPlaces())
			{
				NumStations += Place.Station != INDEX_NONE ? 1 : 0;
			}
		}
		AddInfo(FString::Printf(TEXT("places: %d, of them stations' ways up %d; %d stations in the city's transit"), Crowd->GetPlaces() ? Crowd->GetPlaces()->GetPlaces().Num() : -1,
			NumStations, City->Transit.Stations.Num()));
		// The players by its stations' ways up: where the morning's going to the stations is to be seen.
		TArray<FDreamCityViewer> Viewers;
		TSet<int32> Seen;
		if (const FDreamCityPlaces* Places = Crowd->GetPlaces())
		{
			for (const FDreamCityPlace& Place : Places->GetPlaces())
			{
				if (Place.Station != INDEX_NONE && !Seen.Contains(Place.Station) && Viewers.Num() < 3)
				{
					Seen.Add(Place.Station);
					FDreamCityViewer& Viewer = Viewers.AddDefaulted_GetRef();
					Viewer.Location = Place.Location + FVector(0.0, 0.0, 170.0);
					Viewer.Forward = FVector::ForwardVector;
					Viewer.HalfFieldOfView = FMath::DegreesToRadians(60.0);
				}
			}
		}
		if (!TestTrue(FString::Printf(TEXT("%s's stations, to look from (%d)"), *Path, Viewers.Num()), !Viewers.IsEmpty()))
		{
			return false;
		}
		Crowd->SetViewers(Viewers);
		Traffic->SetViewers(Viewers);
		const auto Run = [Crowd, Traffic](const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.1)
			{
				Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
				Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			}
		};
		const auto Say = [this](const FString& Line)
		{
			AddInfo(Line);
			UE_LOG(LogTemp, Display, TEXT("CityDayMorning: %s"), *Line);
		};
		Run(60.0);
		const FMorning Six = MorningOf(*World, *City, *Crowd, *Traffic, 6.0);
		Say(Six.ToString());

		// The clock put on to half past eight, as a game's clock jumps; the city given two minutes to come up to it.
		Agents->HoldHourOfDay(8.5f);
		Run(120.0);
		const FMorning Eight = MorningOf(*World, *City, *Crowd, *Traffic, 8.5);
		Say(Eight.ToString());

		// Judged: what the routines (Life.md, The library's day) and the shops' hours make of the morning. On TokyoDay (11-24):
		// 153 people -> 1178; to a station 0 % -> 34 %; 663 on their way to work or school; 245 vehicles -> 499; 111 shops open
		// -> 325 of 763; 2314 front windows lit -> 4777 of 9705; with its shops' shutters and raised signs (its step 4), 453
		// shutters up -> 1299 of 3041, 663 signs lit -> 824 of 1112.
		TestTrue(FString::Printf(TEXT("three times the people out and more (%d -> %d)"), Six.People, Eight.People), Six.People > 0 && Eight.People >= Six.People * 3);
		TestTrue(FString::Printf(TEXT("a fifth of those going somewhere going to a station, hardly any at six (%.0f %% -> %.0f %%)"), 100.0 * Six.StationShare(), 100.0 * Eight.StationShare()),
			Six.StationShare() <= 0.05 && Eight.StationShare() >= 0.2);
		TestTrue(FString::Printf(TEXT("a third and more on their way to work or school (%d of %d)"), Eight.Commuting, Eight.People), Eight.Commuting * 3 >= Eight.People);
		TestTrue(FString::Printf(TEXT("half as much traffic again and more (%d -> %d)"), Six.Vehicles, Eight.Vehicles), Six.Vehicles > 0 && Eight.Vehicles * 2 >= Six.Vehicles * 3);
		TestTrue(FString::Printf(TEXT("twice the shops open and more (%d -> %d of %d)"), Six.ShopsOpen, Eight.ShopsOpen, Eight.Shops), Eight.Shops > 0 && Eight.ShopsOpen >= Six.ShopsOpen * 2);
		TestTrue(FString::Printf(TEXT("half as many shop front windows lit again and more (%d -> %d of %d)"), Six.FrontsLit, Eight.FrontsLit, Eight.Fronts), Eight.Fronts > 0 && Eight.FrontsLit * 2 >= Six.FrontsLit * 3);
		TestTrue(FString::Printf(TEXT("more signs lit, or none keeping hours (%d -> %d of %d)"), Six.SignsLit, Eight.SignsLit, Eight.Signs), Eight.Signs == 0 || Eight.SignsLit > Six.SignsLit);
		TestTrue(FString::Printf(TEXT("twice the shutters up and more, or none (%d -> %d of %d)"), Six.ShuttersUp, Eight.ShuttersUp, Eight.Shutters), Eight.Shutters == 0 || Eight.ShuttersUp >= Six.ShuttersUp * 2);
		return true;
	}
}

#endif
