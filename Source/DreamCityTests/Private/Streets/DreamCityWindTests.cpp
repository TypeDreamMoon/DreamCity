// Copyright DreamMoon. All Rights Reserved.

// The wind the leaves' particles fall in, held in the collection the library's materials read the weather from
// (DreamCityWeather.h): none unless a game's weather sets it, from code or the console.

#include "DreamCityNight.h"
#include "DreamCityWeather.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWindTest, "DreamCity.Season.TheWindIsHeldInTheCollectionAndSetFromCodeAndTheConsole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWindTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Weather;
	const UMaterialParameterCollection* Held = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!TestNotNull(TEXT("the collection the materials read"), Held))
	{
		return false;
	}
	const FCollectionVectorParameter* Held2 = Held->GetVectorParameterByName(Wind);
	TestTrue(TEXT("no wind unless set"), Held2 && Held2->DefaultValue == FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
	TestTrue(TEXT("with the identity it is always made with, its own"), Held2 && Held2->Id == ParameterId(Wind) && Held2->Id.IsValid()
		&& Held2->Id != ParameterId(Season) && Held2->Id != ParameterId(Wetness));

	DreamCityTests::FPhysicsWorld World;
	UWorld* Here = &World.Get();
	float Gust = -1.0f;
	TestTrue(TEXT("still unless set"), UDreamCityWeatherLibrary::GetWind(Here, Gust).IsZero() && Gust == 0.0f);
	UDreamCityWeatherLibrary::SetWind(Here, FVector2D(3.0, -1.5), 0.4f);
	const FVector2D Set = UDreamCityWeatherLibrary::GetWind(Here, Gust);
	TestTrue(TEXT("as set, m/s, and its gusts"), Set.Equals(FVector2D(3.0, -1.5), 1e-4) && FMath::IsNearlyEqual(Gust, 0.4f));
	UDreamCityWeatherLibrary::SetWind(Here, FVector2D(1.0, 1.0), 2.0f);
	UDreamCityWeatherLibrary::GetWind(Here, Gust);
	TestEqual(TEXT("its gusts held to 1"), Gust, 1.0f);

	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("DreamCity.Wind -2 4 0.25"), *GLog, Here);
	const FVector2D Told = UDreamCityWeatherLibrary::GetWind(Here, Gust);
	TestTrue(TEXT("the console sets it"), Told.Equals(FVector2D(-2.0, 4.0), 1e-4) && FMath::IsNearlyEqual(Gust, 0.25f));
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("DreamCity.Wind 5 0"), *GLog, Here);
	UDreamCityWeatherLibrary::GetWind(Here, Gust);
	TestEqual(TEXT("and no gusts unless given"), Gust, 0.0f);
	return true;
}

#endif
