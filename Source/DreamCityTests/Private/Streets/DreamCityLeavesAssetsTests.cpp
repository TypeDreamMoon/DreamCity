// Copyright DreamMoon. All Rights Reserved.

// What draws the fallen leaves near the view (DreamCityLeaves.h): the plugin's two Niagara systems, made from its DFX text,
// read every user parameter the component sets on them by its name and no other, and their leaves' material is a Niagara
// mesh's. None of the systems or their modules carries the path of the machine that made them. And on a city in a world the
// component draws them: a tree's falling leaves in autumn, and the ground's with its window of the maps given to them as
// their texture's data interface reads it; nothing in summer.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLeaves.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceTexture.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesDrawnTest, "DreamCity.Leaves.ACitysLeavesAreDrawnInAutumnAndNotInSummer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesDrawnTest::RunTest(const FString& Parameters)
{
	// A street tree 3 m from the view, and a sidewalk of the ground's map round it.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	FDreamCityPoint& Tree = Data->Points.AddDefaulted_GetRef();
	Tree.Tags = { DreamCity::PointTags::Tree, TEXT("Deciduous") };
	Tree.Location = FVector(300.0, 0.0, 0.0);
	Tree.Size = FVector2D(400.0, 760.0);
	Tree.Id = FDreamCityId(EDreamCityIdKind::Instance, 0x0123456789ABCDEFull);
	FDreamCityGroundLeavesMap Map;
	Map.Cell = FIntPoint(0, 0);
	Map.Base = 15.0f;
	Map.Step = 0.1f;
	Map.Heights.Init(0, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	Map.Litter.Init(0, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	for (int32 Y = 0; Y < 20; ++Y)
	{
		for (int32 X = 0; X < 20; ++X)
		{
			Map.Litter[Y * DreamCity::GroundLeaves::Pixels + X] = 128;
		}
	}
	Data->SetGroundLeaves({ Map });
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its leaves"), City->Leaves.Get()))
	{
		return false;
	}
	City->City = Data;
	UDreamCityLeavesComponent& Leaves = *City->Leaves;
	Leaves.MaxTrees = 4;
	Leaves.GroundBudget = 100;
	Leaves.GroundRadius = 1000.0f;
	// The systems drawing them, registered with the city; with no renderer here none runs, so whether one is meant to is the
	// component's to say.
	const auto Systems = [City](const UNiagaraSystem* Asset)
	{
		TArray<UNiagaraComponent*> Found;
		TInlineComponentArray<UNiagaraComponent*> All(City);
		for (UNiagaraComponent* Each : All)
		{
			if (Each->GetAsset() == Asset && Each->IsRegistered())
			{
				Found.Add(Each);
			}
		}
		return Found;
	};

	// In autumn, its leaves falling from the tree and lying on the sidewalk.
	UDreamCityWeatherLibrary::SetSeason(&World.Get(), 2.5f, false);
	UDreamCityWeatherLibrary::SetLitter(&World.Get(), 0.8f);
	Leaves.Refresh(FVector(0.0, 0.0, 170.0), FVector(1.0, 0.0, 0.0));
	TestEqual(TEXT("the tree read"), Leaves.Trees().Num(), 1);
	TestEqual(TEXT("its leaves falling"), Leaves.TreesFalling(), 1);
	TestEqual(TEXT("from a system of its own"), Systems(Leaves.FallingLeaves.Get()).Num(), 1);
	TestEqual(TEXT("as many leaves lying as the budget"), Leaves.GroundLying(), 100);
	TestTrue(TEXT("on the window round the view"), Leaves.GroundWindow() == FIntPoint(-1, -1));
	TestEqual(TEXT("its pixels gathering leaves"), Leaves.GroundPixelsGathering(), 400);
	const TArray<UNiagaraComponent*> Ground = Systems(Leaves.GroundLeaves.Get());
	if (TestEqual(TEXT("one system lays them"), Ground.Num(), 1))
	{
		const FNiagaraVariable Variable(FNiagaraTypeDefinition(UNiagaraDataInterfaceTexture::StaticClass()), DreamCity::Leaves::Ground::Map);
		const FNiagaraParameterStore& Store = Ground[0]->GetOverrideParameters();
		const int32 Index = Store.IndexOf(Variable);
		const UNiagaraDataInterfaceTexture* Texture = Index != INDEX_NONE ? Cast<UNiagaraDataInterfaceTexture>(Store.GetDataInterface(Index)) : nullptr;
		TestTrue(TEXT("the window given to it as its texture's data interface reads it"), Texture && Texture->Texture != nullptr);
	}

	// In summer, nothing.
	UDreamCityWeatherLibrary::SetSeason(&World.Get(), 1.0f, true);
	Leaves.Refresh(FVector(0.0, 0.0, 170.0), FVector(1.0, 0.0, 0.0));
	TestEqual(TEXT("no leaves falling in summer"), Leaves.TreesFalling(), 0);
	TestEqual(TEXT("none lying"), Leaves.GroundLying(), 0);
	return true;
}

#endif
