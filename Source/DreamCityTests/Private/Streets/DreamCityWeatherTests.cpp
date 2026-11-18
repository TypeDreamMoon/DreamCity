// Copyright DreamMoon. All Rights Reserved.

// The weather a city is drawn in: the collection the library's materials read holding how wet, snowy and flooded it is, dry
// and clear unless set, each by an identity of its own; setting it in a world, from code and from the console; and the
// library's masters reading it -- the surfaces, a roof's tiles, the ground's decals and the streets' paint -- water taking
// none of it and only a puddle spreading.

#include "DreamCityNight.h"
#include "DreamCityWeather.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWeatherTests
{
	const UMaterialParameterCollection* Collection()
	{
		return LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	template <typename T>
	const T* Load(const TCHAR* Path)
	{
		const FString Object = FString(Path) + TEXT(".") + FPackageName::GetShortName(Path);
		return LoadObject<T>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** A material instance's scalar, -1 where it has no such parameter. */
	float ScalarOf(const TCHAR* Path, const TCHAR* Parameter)
	{
		const UMaterialInstance* Material = Load<UMaterialInstance>(Path);
		float Value = -1.0f;
		if (Material)
		{
			Material->GetScalarParameterValue(FHashedMaterialParameterInfo(Parameter), Value);
		}
		return Value;
	}
}

using namespace DreamCityWeatherTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatherCollectionTest, "DreamCity.Weather.TheCollectionHoldsTheWeatherDryAndClearUnlessSet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatherCollectionTest::RunTest(const FString& Parameters)
{
	const UMaterialParameterCollection* Held = Collection();
	if (!TestNotNull(TEXT("the collection the materials read"), Held))
	{
		return false;
	}
	TSet<FGuid> Ids;
	for (const FName Name : { DreamCity::Weather::Wetness, DreamCity::Weather::Snow, DreamCity::Weather::Puddles })
	{
		const FCollectionScalarParameter* Weather = Held->GetScalarParameterByName(Name);
		if (TestNotNull(FString::Printf(TEXT("its %s"), *Name.ToString()), Weather))
		{
			TestEqual(FString::Printf(TEXT("%s is 0 unless set"), *Name.ToString()), Weather->DefaultValue, 0.0f);
			TestTrue(FString::Printf(TEXT("%s has the identity it is always made with"), *Name.ToString()),
				Weather->Id.IsValid() && Weather->Id == DreamCity::Weather::ParameterId(Name));
			Ids.Add(Weather->Id);
		}
	}
	const FCollectionScalarParameter* Night = Held->GetScalarParameterByName(DreamCity::Night::Parameter);
	TestTrue(TEXT("Night is kept beside them"), Night && Night->Id == FGuid(0x4E696768, 0x74447265, 0x616D4369, 0x74790001));
	TestTrue(TEXT("each identity its own, none Night's"), Ids.Num() == 3 && Night && !Ids.Contains(Night->Id));
	TestFalse(TEXT("a name that is no weather's has none"), DreamCity::Weather::ParameterId(TEXT("Fog")).IsValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatherSetTest, "DreamCity.Weather.AWorldsWeatherIsSetInTheCollectionFromCodeAndTheConsole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatherSetTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	FDreamCityWeather Weather = UDreamCityWeatherLibrary::GetWeather(&World.Get());
	TestTrue(TEXT("dry and clear unless set"), Weather.Wetness == 0.0f && Weather.Snow == 0.0f && Weather.Puddles == 0.0f);

	FDreamCityWeather Set;
	Set.Wetness = 0.5f;
	Set.Snow = 1.5f;
	Set.Puddles = -1.0f;
	UDreamCityWeatherLibrary::SetWeather(&World.Get(), Set);
	Weather = UDreamCityWeatherLibrary::GetWeather(&World.Get());
	TestEqual(TEXT("as wet as set"), Weather.Wetness, 0.5f);
	TestEqual(TEXT("snow held to 1"), Weather.Snow, 1.0f);
	TestEqual(TEXT("puddles held to 0"), Weather.Puddles, 0.0f);

	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("DreamCity.Weather 0.25 0 0.75"), *GLog, &World.Get());
	Weather = UDreamCityWeatherLibrary::GetWeather(&World.Get());
	TestTrue(TEXT("the console sets all three"), Weather.Wetness == 0.25f && Weather.Snow == 0.0f && Weather.Puddles == 0.75f);
	IConsoleManager::Get().ProcessUserConsoleInput(TEXT("DreamCity.Weather 1"), *GLog, &World.Get());
	Weather = UDreamCityWeatherLibrary::GetWeather(&World.Get());
	TestTrue(TEXT("and those it is not given it leaves"), Weather.Wetness == 1.0f && Weather.Snow == 0.0f && Weather.Puddles == 0.75f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatherMastersTest, "DreamCity.Weather.TheLibrarysMastersReadTheWeatherByItsIdentities",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatherMastersTest::RunTest(const FString& Parameters)
{
	const UMaterialParameterCollection* Held = Collection();
	if (!TestNotNull(TEXT("the collection the materials read"), Held))
	{
		return false;
	}
	using namespace DreamCity::Weather;
	struct FMaster
	{
		const TCHAR* Key;
		TArray<FName> Value;
	};
	const FMaster Masters[] = {
		{ TEXT("/DreamCity/Materials/M_Surface"), { Wetness, Snow } },
		{ TEXT("/DreamCity/Materials/M_RoofTiles"), { Wetness, Snow } },
		{ TEXT("/DreamCity/Materials/M_Decal"), { Wetness, Snow, Puddles } },
		{ TEXT("/DreamCity/Materials/M_Paint"), { Wetness, Snow } },
	};
	for (const FMaster& Master : Masters)
	{
		const UMaterial* Material = Load<UMaterial>(Master.Key);
		if (!TestNotNull(Master.Key, Material))
		{
			continue;
		}
		TMap<FName, FGuid> Read;
		for (const UMaterialExpression* Expression : Material->GetExpressions())
		{
			const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression);
			if (Parameter && Parameter->Collection == Held)
			{
				Read.Add(Parameter->ParameterName, Parameter->ParameterId);
			}
		}
		for (const FName Name : Master.Value)
		{
			const FGuid* Id = Read.Find(Name);
			TestTrue(FString::Printf(TEXT("%s reads %s by its identity"), Master.Key, *Name.ToString()), Id && *Id == ParameterId(Name));
		}
	}
	TestEqual(TEXT("water takes none of it"), ScalarOf(TEXT("/DreamCity/Materials/Streets/MI_Water"), TEXT("Weathered")), 0.0f);
	TestEqual(TEXT("a wall takes all of it"), ScalarOf(TEXT("/DreamCity/Kits/Materials/MI_Wall"), TEXT("Weathered")), 1.0f);
	TestEqual(TEXT("a puddle spreads"), ScalarOf(TEXT("/DreamCity/Kits/Materials/MI_Puddle"), TEXT("Pool")), 1.0f);
	TestEqual(TEXT("oil does not"), ScalarOf(TEXT("/DreamCity/Kits/Materials/MI_Stain"), TEXT("Pool")), 0.0f);
	return true;
}

#endif
