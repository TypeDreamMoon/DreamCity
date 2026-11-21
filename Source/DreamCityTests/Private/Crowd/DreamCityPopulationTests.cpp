// Copyright DreamMoon. All Rights Reserved.

// A crowd's people from another tool's population asset, read by its properties' names: each variant with a far mesh a
// type, by its weight; one over the budget of the platform the game runs on left out, one with no far mesh, and one whose
// body cannot be moved; and a crowd's types its own people, then the population's.

#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "Crowd/DreamCityTestPopulation.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityPopulation.h"
#include "Engine/SkeletalMesh.h"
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

	// How its people are at points: each kind with a loop, its animations loaded from where they are; one with none, none.
	const FSoftObjectPath IdlePath(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
	FDreamCityTestPopulationPose& Sit = Town->Poses.AddDefaulted_GetRef();
	Sit.Kind = TEXT("seat");
	Sit.Loop = TSoftObjectPtr<UAnimSequenceBase>(IdlePath);
	Sit.Enter = TSoftObjectPtr<UAnimSequenceBase>(IdlePath);
	FDreamCityTestPopulationPose& Nothing = Town->Poses.AddDefaulted_GetRef();
	Nothing.Kind = TEXT("lie");
	const TArray<FDreamCityPersonType> Posed = DreamCity::ReadPopulation(Town.Get(), NAME_None);
	if (Posed.Num() == 2 && LoadObject<UAnimSequenceBase>(nullptr, *IdlePath.ToString()))
	{
		TestEqual(TEXT("a pose of the population's for each type, but one with no loop"), Posed[1].Poses.Num(), 1);
		TestTrue(TEXT("sitting by the population's loop, and down by its own"), Posed[1].Poses.Num() == 1 && Posed[1].Poses[0].Kind == FName(TEXT("seat"))
			&& Posed[1].Poses[0].Loop && Posed[1].Poses[0].Loop->GetPathName() == IdlePath.ToString() && Posed[1].Poses[0].Enter && !Posed[1].Poses[0].Leave);
	}
	Town->Poses.Reset();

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPopulationUnmovingTest, "DreamCity.Crowd.Population.AVariantWhoseBodyCannotBeMovedIsLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPopulationUnmovingTest::RunTest(const FString& Parameters)
{
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, CylinderPath);
	if (!TestNotNull(TEXT("the engine's shapes"), Cylinder))
	{
		return true;
	}
	// Bodies: one on a skeleton; one on none, as a body is whose skeleton's package is gone; one on a skeleton whose anim
	// blueprint, run after its animation, has none and so could not be compiled; and one where nothing is.
	const TStrongObjectPtr<USkeleton> Skeleton(NewObject<USkeleton>(GetTransientPackage(), NAME_None, RF_Transient));
	const TStrongObjectPtr<USkeletalMesh> Sound(NewObject<USkeletalMesh>(GetTransientPackage(), NAME_None, RF_Transient));
	Sound->SetSkeleton(Skeleton.Get());
	const TStrongObjectPtr<USkeletalMesh> Boneless(NewObject<USkeletalMesh>(GetTransientPackage(), NAME_None, RF_Transient));
	const TStrongObjectPtr<UAnimBlueprintGeneratedClass> Uncompiled(NewObject<UAnimBlueprintGeneratedClass>(GetTransientPackage(),
		MakeUniqueObjectName(GetTransientPackage(), UAnimBlueprintGeneratedClass::StaticClass(), TEXT("ABP_Uncompiled_C")), RF_Transient));
	Uncompiled->SetSuperStruct(UAnimInstance::StaticClass());
	const TStrongObjectPtr<USkeletalMesh> Springy(NewObject<USkeletalMesh>(GetTransientPackage(), NAME_None, RF_Transient));
	Springy->SetSkeleton(Skeleton.Get());
	Springy->SetPostProcessAnimBlueprint(Uncompiled.Get());
	const TCHAR* const Nowhere = TEXT("/Game/DreamCityNowhere/SK_Nowhere.SK_Nowhere");
	AddExpectedMessage(TEXT("SK_Nowhere"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, -1, false);

	// The body that cannot be moved the most common by far, so that it would be chosen were it there.
	const TStrongObjectPtr<UDreamCityTestPopulation> Town(NewObject<UDreamCityTestPopulation>(GetTransientPackage(), NAME_None, RF_Transient));
	const auto Add = [&Town, Cylinder](const TCHAR* Id, const FSoftObjectPath& Body, const float Weight)
	{
		FDreamCityTestPopulationVariant& Variant = Town->Variants.AddDefaulted_GetRef();
		Variant.Id = Id;
		Variant.FarMesh = TSoftObjectPtr<UStaticMesh>(Cylinder);
		Variant.SkeletalMesh = TSoftObjectPtr<USkeletalMesh>(Body);
		Variant.Weight = Weight;
	};
	Add(TEXT("town_01"), FSoftObjectPath(Sound.Get()), 1.0f);
	Add(TEXT("town_02"), FSoftObjectPath(Boneless.Get()), 100.0f);
	Add(TEXT("town_03"), FSoftObjectPath(Springy.Get()), 100.0f);
	Add(TEXT("town_04"), FSoftObjectPath(Nowhere), 100.0f);
	Add(TEXT("town_05"), FSoftObjectPath(), 1.0f);

	TArray<FString> Said;
	const TArray<FDreamCityPersonType> Types = DreamCity::ReadPopulation(Town.Get(), NAME_None, &Said);
	TestEqual(TEXT("the body that moves, and the variant with none"), FString::JoinBy(Types, TEXT(", "), [](const FDreamCityPersonType& Type) { return Type.Name.ToString(); }),
		FString(TEXT("town_01, town_05")));
	TestTrue(TEXT("wearing its body"), Types.Num() >= 1 && Types[0].Body == Sound.Get());
	const auto SaidOf = [&Said](const TCHAR* Id, const TCHAR* Why)
	{
		return Said.FilterByPredicate([Id, Why](const FString& Each) { return Each.StartsWith(Id) && Each.Contains(Why); }).Num();
	};
	const FString All = FString::Join(Said, TEXT("; "));
	TestEqual(FString::Printf(TEXT("each left out said once, why: %s"), *All), Said.Num(), 3);
	TestEqual(TEXT("town_02's body has no skeleton"), SaidOf(TEXT("town_02"), TEXT("has no skeleton")), 1);
	TestEqual(TEXT("town_03's anim blueprint has none"), SaidOf(TEXT("town_03"), TEXT("ABP_Uncompiled_C")), 1);
	TestEqual(TEXT("town_04's body does not load"), SaidOf(TEXT("town_04"), TEXT("does not load")), 1);

	// The crowd's people of its own, then the population's: never one that cannot be moved.
	const TStrongObjectPtr<UDreamCityCrowdComponent> Crowd(NewObject<UDreamCityCrowdComponent>(GetTransientPackage(), NAME_None, RF_Transient));
	Crowd->Population = Town.Get();
	const TArray<FDreamCityPersonType> Kinds = Crowd->PersonTypes();
	TestFalse(TEXT("none of the crowd's kinds a body that cannot be moved"), Kinds.ContainsByPredicate([&Boneless, &Springy](const FDreamCityPersonType& Kind)
	{
		return Kind.Body == Boneless.Get() || Kind.Body == Springy.Get() || Kind.Name == FName(TEXT("town_04"));
	}));
	return true;
}

#endif
