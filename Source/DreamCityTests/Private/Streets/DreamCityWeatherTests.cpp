// Copyright DreamMoon. All Rights Reserved.

// The weather a city is drawn in: the collection the library's materials read holding how wet, snowy and flooded it is, dry
// and clear unless set, each by an identity of its own; setting it in a world, from code and from the console; the one
// function that works it out, for any material; and the library's masters taking it from that function alone -- the
// surfaces, a roof's tiles, the ground's decals and the streets' paint -- water taking none of it and only a puddle spreading.

#include "DreamCityNight.h"
#include "DreamCityWeather.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
#include "Materials/MaterialFunction.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatherFunctionTest, "DreamCity.Weather.TheWeathersFunctionReadsItByItsIdentitiesForAnyMaterial",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatherFunctionTest::RunTest(const FString& Parameters)
{
	// The one place the weather is worked out: it reads the collection's three by their identities, and takes what any
	// material has -- a colour at the least, nothing else needed -- giving back the colour, roughness and normal under the
	// weather and how much of it there is. PuddleMask is 0 unless given: no water stands but in the city's puddles.
	const UMaterialParameterCollection* Held = Collection();
	const UMaterialFunction* Weather = Load<UMaterialFunction>(TEXT("/DreamCity/Materials/MF_DreamCityWeather"));
	if (!TestNotNull(TEXT("the collection the materials read"), Held) || !TestNotNull(TEXT("the weather's function"), Weather))
	{
		return false;
	}
	TMap<FName, FGuid> Read;
	TMap<FName, const UMaterialExpressionFunctionInput*> Inputs;
	TSet<FName> Outputs;
	for (const UMaterialExpression* Expression : Weather->GetExpressions())
	{
		if (const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression); Parameter && Parameter->Collection == Held)
		{
			Read.Add(Parameter->ParameterName, Parameter->ParameterId);
		}
		if (const UMaterialExpressionFunctionInput* Input = Cast<UMaterialExpressionFunctionInput>(Expression))
		{
			Inputs.Add(Input->InputName, Input);
		}
		if (const UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression))
		{
			Outputs.Add(Output->OutputName);
		}
	}
	using namespace DreamCity::Weather;
	for (const FName Name : { Wetness, Snow, Puddles })
	{
		const FGuid* Id = Read.Find(Name);
		TestTrue(FString::Printf(TEXT("it reads %s by its identity"), *Name.ToString()), Id && *Id == ParameterId(Name));
	}
	for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("Roughness"), TEXT("Normal"), TEXT("SurfaceNormal"), TEXT("Weathered"), TEXT("PuddleMask"), TEXT("Rise"), TEXT("Rel"),
		TEXT("WetDarken"), TEXT("WetRoughness"), TEXT("FilmRoughness"), TEXT("SnowColour"), TEXT("SnowRoughness"), TEXT("SnowFoot") })
	{
		const UMaterialExpressionFunctionInput* const* Input = Inputs.Find(Name);
		TestTrue(FString::Printf(TEXT("it takes %s, with what it is when not given"), Name), Input && (*Input)->bUsePreviewValueAsDefault);
	}
	const UMaterialExpressionFunctionInput* const* Mask = Inputs.Find(TEXT("PuddleMask"));
	TestTrue(TEXT("no water stands from PuddleMask unless it is given"), Mask && (*Mask)->PreviewValue.X == 0.0f);
	const UMaterialExpressionFunctionInput* const* Weathered = Inputs.Find(TEXT("Weathered"));
	TestTrue(TEXT("a surface takes all the weather unless it says"), Weathered && (*Weathered)->PreviewValue.X == 1.0f);
	for (const TCHAR* Name : { TEXT("BaseColor"), TEXT("Roughness"), TEXT("Normal"), TEXT("Wet"), TEXT("Snow"), TEXT("Film"), TEXT("Puddles") })
	{
		TestTrue(FString::Printf(TEXT("it gives %s"), Name), Outputs.Contains(Name));
	}
	TestTrue(TEXT("in the material library"), Weather->bExposeToLibrary);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWeatherMastersTest, "DreamCity.Weather.TheLibrarysMastersTakeTheWeatherFromItsFunctionAlone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWeatherMastersTest::RunTest(const FString& Parameters)
{
	// The surfaces, a roof's tiles, the ground's decals and the streets' paint each take the weather from its function and read
	// none of it themselves; the surfaces keep their own say in how wet and snowy they are, for their instances to change.
	const UMaterialParameterCollection* Held = Collection();
	const UMaterialFunction* Weather = Load<UMaterialFunction>(TEXT("/DreamCity/Materials/MF_DreamCityWeather"));
	if (!TestNotNull(TEXT("the collection the materials read"), Held) || !TestNotNull(TEXT("the weather's function"), Weather))
	{
		return false;
	}
	using namespace DreamCity::Weather;
	for (const TCHAR* Path : { TEXT("/DreamCity/Materials/M_Surface"), TEXT("/DreamCity/Materials/M_RoofTiles"), TEXT("/DreamCity/Materials/M_Decal"), TEXT("/DreamCity/Materials/M_Paint"),
		TEXT("/DreamCity/Materials/M_DreamCityWords") })
	{
		const UMaterial* Material = Load<UMaterial>(Path);
		if (!TestNotNull(Path, Material))
		{
			continue;
		}
		int32 Calls = 0;
		int32 Own = 0;
		for (const UMaterialExpression* Expression : Material->GetExpressions())
		{
			const UMaterialExpressionMaterialFunctionCall* Call = Cast<UMaterialExpressionMaterialFunctionCall>(Expression);
			Calls += Call && Call->MaterialFunction == Weather ? 1 : 0;
			const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression);
			Own += Parameter && Parameter->Collection == Held && (Parameter->ParameterName == Wetness || Parameter->ParameterName == Snow || Parameter->ParameterName == Puddles) ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("%s takes the weather from its function"), Path), Calls, 1);
		TestEqual(FString::Printf(TEXT("%s reads none of it itself"), Path), Own, 0);
	}
	for (const TCHAR* Path : { TEXT("/DreamCity/Materials/M_Surface"), TEXT("/DreamCity/Materials/M_RoofTiles"), TEXT("/DreamCity/Materials/M_DreamCityWords") })
	{
		const UMaterial* Material = Load<UMaterial>(Path);
		TArray<FMaterialParameterInfo> Scalars;
		TArray<FMaterialParameterInfo> Vectors;
		TArray<FGuid> Ids;
		if (Material)
		{
			Material->GetAllScalarParameterInfo(Scalars, Ids);
			Material->GetAllVectorParameterInfo(Vectors, Ids);
		}
		for (const TCHAR* Name : { TEXT("Weathered"), TEXT("WetDarken"), TEXT("WetRoughness"), TEXT("FilmRoughness"), TEXT("SnowRoughness"), TEXT("SnowFoot") })
		{
			TestTrue(FString::Printf(TEXT("%s says its own %s"), Path, Name), Scalars.ContainsByPredicate([Name](const FMaterialParameterInfo& Each) { return Each.Name == Name; }));
		}
		TestTrue(FString::Printf(TEXT("%s says its own SnowColour"), Path), Vectors.ContainsByPredicate([](const FMaterialParameterInfo& Each) { return Each.Name == TEXT("SnowColour"); }));
	}
	TestEqual(TEXT("water takes none of it"), ScalarOf(TEXT("/DreamCity/Materials/Streets/MI_Water"), TEXT("Weathered")), 0.0f);
	TestEqual(TEXT("a wall takes all of it"), ScalarOf(TEXT("/DreamCity/Kits/Materials/MI_Wall"), TEXT("Weathered")), 1.0f);
	TestEqual(TEXT("a puddle spreads"), ScalarOf(TEXT("/DreamCity/Kits/Materials/MI_Puddle"), TEXT("Pool")), 1.0f);
	TestEqual(TEXT("oil does not"), ScalarOf(TEXT("/DreamCity/Kits/Materials/MI_Stain"), TEXT("Pool")), 0.0f);
	return true;
}

#endif
