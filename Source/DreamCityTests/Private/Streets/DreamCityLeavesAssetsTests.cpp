// Copyright DreamMoon. All Rights Reserved.

// What draws the fallen leaves near the view (DreamCityLeaves.h): the plugin's two Niagara systems, made from its DFX text,
// read every user parameter the component sets on them by its name and no other, and their leaves' material is a Niagara
// mesh's. None of the systems or their modules carries the path of the machine that made them.

#include "DreamCityLeaves.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "NiagaraSystem.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLeavesAssetsTests
{
	TSet<FName> UserParameters(const UNiagaraSystem& System)
	{
		TArray<FNiagaraVariable> Variables;
		System.GetExposedParameters().GetUserParameters(Variables);
		TSet<FName> Names;
		for (const FNiagaraVariable& Variable : Variables)
		{
			FString Name = Variable.GetName().ToString();
			Name.RemoveFromStart(TEXT("User."));
			Names.Add(FName(*Name));
		}
		return Names;
	}

	FString Listed(const TSet<FName>& Names)
	{
		TArray<FString> Each;
		for (const FName& Name : Names)
		{
			Each.Add(Name.ToString());
		}
		Each.Sort();
		return FString::Join(Each, TEXT(", "));
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesAssetsTest, "DreamCity.Leaves.WhatDrawsThemReadsWhatTheComponentSets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesAssetsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLeavesAssetsTests;
	const UDreamCityLeavesComponent* Defaults = GetDefault<UDreamCityLeavesComponent>();
	const UNiagaraSystem* Falling = Defaults->FallingLeaves.LoadSynchronous();
	const UNiagaraSystem* Ground = Defaults->GroundLeaves.LoadSynchronous();
	if (!TestNotNull(TEXT("the falling leaves' system, as the component draws them by default"), Falling)
		|| !TestNotNull(TEXT("and the ground's"), Ground))
	{
		return false;
	}
	namespace Fall = DreamCity::Leaves::Falling;
	namespace Lie = DreamCity::Leaves::Ground;
	const TSet<FName> SetFalling = { Fall::Rate, Fall::Colour, Fall::Crown, Fall::Wind, Fall::Gust, Fall::Ground };
	const TSet<FName> SetGround = { Lie::Budget, Lie::Radius, Lie::Map, Lie::MapOrigin, Lie::MapSize, Lie::MapBase, Lie::MapRange, Lie::Litter, Lie::Snow };
	const TSet<FName> ReadFalling = UserParameters(*Falling);
	const TSet<FName> ReadGround = UserParameters(*Ground);
	TestTrue(FString::Printf(TEXT("the falling leaves read what is set on them (%s), all of it and no more"), *Listed(ReadFalling)),
		ReadFalling.Num() == SetFalling.Num() && ReadFalling.Includes(SetFalling));
	TestTrue(FString::Printf(TEXT("the ground's read what is set on them (%s), all of it and no more"), *Listed(ReadGround)),
		ReadGround.Num() == SetGround.Num() && ReadGround.Includes(SetGround));

	const UMaterial* Leaf = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityLeaf.M_DreamCityLeaf"));
	TestTrue(TEXT("their leaves' material, both faces, a Niagara mesh's"), Leaf && Leaf->IsTwoSided() && Leaf->GetUsageByFlag(MATUSAGE_NiagaraMeshParticles));

#if WITH_METADATA
	// Each made with the path of the source within its root alone.
	int32 Looked = 0;
	TArray<FString> Carrying;
	for (const TCHAR* Path : { TEXT("/DreamCity/FX/NS_DreamCityFallingLeaves"), TEXT("/DreamCity/FX/NS_DreamCityGroundLeaves"), TEXT("/DreamCity/FX/Modules/DreamCityLeafWind"),
		TEXT("/DreamCity/FX/Modules/DreamCityLeafSpawn"), TEXT("/DreamCity/FX/Modules/DreamCityLeafFall"), TEXT("/DreamCity/FX/Modules/DreamCityGroundLeaf") })
	{
		UPackage* Package = LoadPackage(nullptr, Path, LOAD_None);
		if (!TestNotNull(FString::Printf(TEXT("%s"), Path), Package))
		{
			continue;
		}
		++Looked;
		FMetaData& MetaData = Package->GetMetaData();
		ForEachObjectWithPackage(Package, [&MetaData, &Carrying, Path](UObject* Object)
		{
			if (!MetaData.GetValue(Object, TEXT("DreamFX.SourceFullPath")).IsEmpty())
			{
				Carrying.AddUnique(Path);
			}
			return true;
		});
	}
	TestEqual(TEXT("six looked at"), Looked, 6);
	TestTrue(FString::Printf(TEXT("none with the path of the machine that made it (%s)"), *FString::Join(Carrying, TEXT(", "))), Carrying.IsEmpty());
#endif
	return true;
}

#endif
