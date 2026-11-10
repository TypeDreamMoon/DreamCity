// Copyright DreamMoon. All Rights Reserved.

// A crowd's people from another tool's population asset, read by its properties' names: each variant with a far mesh a
// type, by its weight; one over the budget of the platform the game runs on left out, and one with no far mesh; and a
// crowd's types its own people, then the population's.

#include "Crowd/DreamCityTestPopulation.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityPopulation.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPopulationTests
{
	const TCHAR* const CylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* const CubePath = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** Three variants: town_01, twice as common; town_02, over the budget of PC_Low; town_03, with no far mesh. */
	UDreamCityTestPopulation* MakeTown()
	{
		UDreamCityTestPopulation* Town = NewObject<UDreamCityTestPopulation>(GetTransientPackage(), NAME_None, RF_Transient);
		FDreamCityTestPopulationVariant& First = Town->Variants.AddDefaulted_GetRef();
		First.Id = TEXT("town_01");
		First.FarMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(CylinderPath));
		First.Weight = 2.0f;
		FDreamCityTestPopulationVariant& Second = Town->Variants.AddDefaulted_GetRef();
		Second.Id = TEXT("town_02");
		Second.FarMesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(CubePath));
		Second.OverBudgetPlatforms = { TEXT("PC_Low") };
		FDreamCityTestPopulationVariant& Third = Town->Variants.AddDefaulted_GetRef();
		Third.Id = TEXT("town_03");
		return Town;
	}
}

using namespace DreamCityPopulationTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPopulationReadTest, "DreamCity.Crowd.Population.AVariantWithAFarMeshIsATypeUnlessOverItsPlatformsBudget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPopulationReadTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityTestPopulation> Town(MakeTown());
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, CylinderPath);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, CubePath);
	if (!TestNotNull(TEXT("the engine's shapes"), Cylinder) || !TestNotNull(TEXT("and its cube"), Cube))
	{
		return true;
	}

	TArray<FString> Said;
	const TArray<FDreamCityPersonType> High = DreamCity::ReadPopulation(Town.Get(), TEXT("PC_High"), &Said);
	if (TestEqual(TEXT("on PC_High, two types: town_03 has no far mesh"), High.Num(), 2))
	{
		TestEqual(TEXT("the first named by its id"), High[0].Name, FName(TEXT("town_01")));
		TestTrue(TEXT("drawn far off by its far mesh"), High[0].Mesh == Cylinder);
		TestEqual(TEXT("by its weight"), High[0].Weight, 2.0f);
		TestTrue(TEXT("the second by its own"), High[1].Mesh == Cube && High[1].Weight == 1.0f);
		TestTrue(TEXT("no body where the variant has none"), High[0].Body == nullptr);
	}
	TestTrue(FString::Printf(TEXT("what is left out is said: %s"), *FString::Join(Said, TEXT("; "))), Said.Num() == 1 && Said[0].Contains(TEXT("town_03")) && Said[0].Contains(TEXT("far mesh")));

	Said.Reset();
	const TArray<FDreamCityPersonType> Low = DreamCity::ReadPopulation(Town.Get(), TEXT("PC_Low"), &Said);
	TestTrue(TEXT("on PC_Low, town_02 is over budget and left out"), Low.Num() == 1 && Low[0].Name == FName(TEXT("town_01")));
	TestTrue(FString::Printf(TEXT("and that is said: %s"), *FString::Join(Said, TEXT("; "))), Said.ContainsByPredicate([](const FString& Each) { return Each.Contains(TEXT("town_02")) && Each.Contains(TEXT("PC_Low")); }));
	TestEqual(TEXT("on no platform, none is over budget"), DreamCity::ReadPopulation(Town.Get(), NAME_None).Num(), 2);

	Said.Reset();
	TestEqual(TEXT("what is no population makes none"), DreamCity::ReadPopulation(Cube, NAME_None, &Said).Num(), 0);
	TestTrue(TEXT("and says so"), Said.Num() == 1 && Said[0].Contains(TEXT("Variants")));
	TestEqual(TEXT("nor does nothing"), DreamCity::ReadPopulation(nullptr, NAME_None).Num(), 0);

	// A crowd's types: its own people first, then its population's, on its platform.
	const TStrongObjectPtr<UDreamCityCrowdComponent> Crowd(NewObject<UDreamCityCrowdComponent>(GetTransientPackage(), NAME_None, RF_Transient));
	FDreamCityPersonType Own;
	Own.Mesh = Cube;
	Crowd->People.Add(Own);
	Crowd->Population = Town.Get();
	Crowd->Platform = TEXT("PC_Low");
	const TArray<FDreamCityPersonType> Types = Crowd->PersonTypes();
	TestTrue(TEXT("its own, then town_01"), Types.Num() == 2 && Types[0].Mesh == Cube && Types[1].Name == FName(TEXT("town_01")));
	return true;
}

#endif
