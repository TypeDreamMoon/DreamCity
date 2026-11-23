// Copyright DreamMoon. All Rights Reserved.

// The traffic by the city's routines (Life.md, Routines; Traffic.md): as many vehicles about as the tide of its people out has
// it -- more as they go to work and come home, few at night -- and its parking spots taken as the lots beside them are used:
// a street of homes full at night, emptier by day, dealt again as the hour goes on where no player is near.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityLife.h"
#include "DreamCityProject.h"
#include "DreamCityTrafficComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeTrafficTests
{
	/** A street of homes, parking along both sides. */
	const TCHAR* const HomeStreet = TEXT(R"DCT(city Homes(Seed = 5)
{
    Boundary = rect(Size = (300m, 120m));

    network {
        Main = line((-160m, 0m), (160m, 0m), Class = Street);
        class Street { Width = 12m; Sidewalk = 2m; Lanes = (1, 1); Parking = 2.5m; }
    }

    district Homes {
        Fill    = none;
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use     = Home;
    }
}
)DCT");

	UDreamCityData* BakeHomes(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Homes.dct"), HomeStreet);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Homes.dct"), DreamCityTests::SmallSources(Files));
		if (City.HasErrors())
		{
			for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
			{
				Test.AddError(Diagnostic.ToString());
			}
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}
}

namespace DreamCityLifeTrafficTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeTideTest, "DreamCity.Life.Traffic.TheTideOfTheStreetsFollowsThePeoplesRoutines",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeTideTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Life;
	const FDreamCityLife& Library = LibraryDefault();
	TestTrue(TEXT("more out at eight in the morning than the day's mean"), TideAt(Library, NAME_None, 8.0) > 1.2f);
	TestTrue(TEXT("few at three in the morning"), TideAt(Library, NAME_None, 3.0) < 0.5f);
	TestTrue(TEXT("never none, never more than twice the mean"), TideAt(Library, NAME_None, 3.5) >= 0.1f && TideAt(Library, NAME_None, 8.0) <= 2.0f);
	float Sum = 0.0f;
	for (int32 Quarter = 0; Quarter < 96; ++Quarter)
	{
		Sum += StreetShare(Library, NAME_None, Quarter * 0.25 + 0.125);
	}
	TestEqual(TEXT("the mean is the day's"), StreetShareMean(Library, NAME_None), Sum / 96.0f, 1e-5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeParkingTest, "DreamCity.Life.Traffic.AStreetOfHomesIsParkedFullAtNightAndEmptierByDay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeParkingTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeTrafficTests;
	const TStrongObjectPtr<UDreamCityData> Data(BakeHomes(*this));
	if (!Data || !TestTrue(TEXT("the street's parking spots"), Data->Traffic.Parking.Num() > 20))
	{
		return false;
	}
	const int32 Spots = Data->Traffic.Parking.Num();
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	Agents->SetHourOfDay(2.0f);
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = Data.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 0;
	// Far off: no spot near anyone, each dealt again as the hour goes on.
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(0.0, 500000.0, 1000.0);
	Viewer.Forward = FVector::ForwardVector;
	Traffic->SetViewers({ Viewer });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	const auto Run = [Traffic](const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.1)
		{
			Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
	};
	// Of every spot, near anyone or not.
	const auto Taken = [Traffic, Spots]()
	{
		int32 Count = 0;
		for (int32 Spot = 0; Spot < Spots; ++Spot)
		{
			Count += Traffic->IsParked(Spot) ? 1 : 0;
		}
		return Count / float(Spots);
	};
	Run(0.5);
	const float Night = Taken();
	TestTrue(FString::Printf(TEXT("at two in the morning, homes' parking full (%.2f)"), Night), Night >= 0.75f);

	Agents->SetHourOfDay(12.0f);
	Run(0.5);
	const float Noon = Taken();
	TestTrue(FString::Printf(TEXT("at noon, emptier (%.2f)"), Noon), Noon <= 0.55f);

	// Back at night: full again, the same spots as before.
	Agents->SetHourOfDay(2.0f);
	Run(0.5);
	TestEqual(TEXT("at two again, as full as it was"), Taken(), Night, 1e-4f);
	return true;
}
}

#endif
