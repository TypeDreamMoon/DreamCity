// Copyright DreamMoon. All Rights Reserved.

// How finely a city's cells build their distance fields: a city says DistanceFields = Full, Half or Off, Full where it says
// nothing, and the bake keeps it in the asset for the cells baked from it.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDistanceFieldsTest, "DreamCity.City.DistanceFields.ACitySaysHowFinelyItsCellsBuildThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDistanceFieldsTest::RunTest(const FString& Parameters)
{
	const auto Compile = [](const TCHAR* Line)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("    Boundary = rect("), *FString::Printf(TEXT("    %s\n    Boundary = rect("), Line));
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	};
	TestTrue(TEXT("full where it says nothing"), Compile(TEXT("")).Definition.DistanceFields == EDreamCityDistanceFields::Full);
	const FDreamCityCompiledCity Half = Compile(TEXT("DistanceFields = Half;"));
	if (!TestFalse(TEXT("Half compiles"), Half.HasErrors()))
	{
		return false;
	}
	TestTrue(TEXT("half"), Half.Definition.DistanceFields == EDreamCityDistanceFields::Half);
	TestTrue(TEXT("off"), Compile(TEXT("DistanceFields = Off;")).Definition.DistanceFields == EDreamCityDistanceFields::Off);
	TestTrue(TEXT("nothing else"), Compile(TEXT("DistanceFields = Fine;")).HasErrors());

	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Half, DreamCity::Project::BuildCity(Half), *Data, [](const FString&) { return false; });
	TestTrue(TEXT("kept in the asset"), Data->DistanceFields == EDreamCityDistanceFields::Half);
	return true;
}

#endif
