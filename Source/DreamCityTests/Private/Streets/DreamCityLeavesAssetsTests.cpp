// Copyright DreamMoon. All Rights Reserved.

// What draws the fallen leaves near the view (DreamCityLeaves.h): the plugin's three Niagara systems, made from its DFX text,
// read every user parameter the component sets on them by its name and no other; their leaves are flat quads, and their
// material a Niagara mesh's, masked, drawing a leaf with the ground's own code for its fallen leaves -- their shape, their
// browns, their patches -- so a leaf come down lies as the ground's -- each looking down the world's collision for the ground
// under a falling leaf, so it lies where it comes down. None of the systems or their modules carries the path of
// the machine that made them, and the ground's still leaves are its material's alone. And on a city in a world the component
// draws them: a tree's falling leaves in autumn; leaves
// stirred up where a vehicle goes by and where a gust blows, as many as gather there, a vehicle again only after its
// cooldown; none under snow; nothing in summer.

#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLeaves.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialFunction.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceCollisionQuery.h"
#include "NiagaraEmitterHandle.h"
#include "NiagaraScript.h"
#include "NiagaraMeshRendererProperties.h"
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

	/** The lines, trimmed, of the first custom expression whose code holds Holding; none where there is none. */
	TArray<FString> CustomLines(const TConstArrayView<TObjectPtr<UMaterialExpression>> Expressions, const TCHAR* Holding)
	{
		TArray<FString> Lines;
		for (const UMaterialExpression* Expression : Expressions)
		{
			const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression);
			if (Custom && Custom->Code.Contains(Holding))
			{
				Custom->Code.ParseIntoArrayLines(Lines);
				for (FString& Line : Lines)
				{
					Line.TrimStartAndEndInline();
				}
				break;
			}
		}
		return Lines;
	}

	/** The meshes a system's mesh renderers draw, by path. */
	TArray<FString> MeshesOf(const UNiagaraSystem& System)
	{
		TArray<FString> Paths;
		for (const FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			const FVersionedNiagaraEmitterData* Emitter = Handle.GetEmitterData();
			for (const UNiagaraRendererProperties* Renderer : Emitter ? Emitter->GetRenderers() : TArray<UNiagaraRendererProperties*>())
			{
				if (const UNiagaraMeshRendererProperties* Meshes = Cast<UNiagaraMeshRendererProperties>(Renderer))
				{
					for (const FNiagaraMeshRendererMeshProperties& Mesh : Meshes->Meshes)
					{
						Paths.Add(Mesh.Mesh ? Mesh.Mesh->GetPathName() : FString(TEXT("none")));
					}
				}
			}
		}
		return Paths;
	}

	// How many of a system's emitters look down the world's collision for the ground under a falling leaf: a collision query
	// among their particle update script's data interfaces.
	int32 LookingDown(const UNiagaraSystem& System)
	{
		int32 Count = 0;
		for (const FNiagaraEmitterHandle& Handle : System.GetEmitterHandles())
		{
			const FVersionedNiagaraEmitterData* Emitter = Handle.GetEmitterData();
			const UNiagaraScript* Update = Emitter ? Emitter->UpdateScriptProps.Script.Get() : nullptr;
			bool bLooks = false;
			for (const FNiagaraScriptDataInterfaceInfo& Info : Update ? Update->GetCachedDefaultDataInterfaces() : TConstArrayView<FNiagaraScriptDataInterfaceInfo>())
			{
				bLooks |= Info.DataInterface && Info.DataInterface->IsA<UNiagaraDataInterfaceCollisionQuery>();
			}
			Count += bLooks ? 1 : 0;
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesAssetsTest, "DreamCity.Leaves.WhatDrawsThemReadsWhatTheComponentSets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesAssetsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLeavesAssetsTests;
	const UDreamCityLeavesComponent* Defaults = GetDefault<UDreamCityLeavesComponent>();
	const UNiagaraSystem* Falling = Defaults->FallingLeaves.LoadSynchronous();
	const UNiagaraSystem* Stirred = Defaults->StirredLeaves.LoadSynchronous();
	const UNiagaraSystem* Whirled = Defaults->WhirledLeaves.LoadSynchronous();
	if (!TestNotNull(TEXT("the falling leaves' system, as the component draws them by default"), Falling)
		|| !TestNotNull(TEXT("and the stirred leaves'"), Stirred) || !TestNotNull(TEXT("and a whirlwind's"), Whirled))
	{
		return false;
	}
	namespace Fall = DreamCity::Leaves::Falling;
	namespace Up = DreamCity::Leaves::Stirred;
	namespace Round = DreamCity::Leaves::Whirled;
	const TSet<FName> SetFalling = { Fall::Rate, Fall::Colour, Fall::Crown, Fall::Wind, Fall::Gust, Fall::Ground };
	const TSet<FName> SetStirred = { Up::Count, Up::Direction, Up::Strength, Up::Ground, Up::Wind, Up::Gust, Up::Delay, Up::Along, Up::Across };
	const TSet<FName> SetWhirled = { Round::Rate, Round::Ground, Round::Wind, Round::Gust, Round::Hold, Round::Lift, Round::Drift };
	const TSet<FName> ReadFalling = UserParameters(*Falling);
	const TSet<FName> ReadStirred = UserParameters(*Stirred);
	const TSet<FName> ReadWhirled = UserParameters(*Whirled);
	TestTrue(FString::Printf(TEXT("the falling leaves read what is set on them (%s), all of it and no more"), *Listed(ReadFalling)),
		ReadFalling.Num() == SetFalling.Num() && ReadFalling.Includes(SetFalling));
	TestTrue(FString::Printf(TEXT("the stirred leaves read what is set on them (%s), all of it and no more"), *Listed(ReadStirred)),
		ReadStirred.Num() == SetStirred.Num() && ReadStirred.Includes(SetStirred));
	TestTrue(FString::Printf(TEXT("a whirlwind's leaves read what is set on them (%s), all of it and no more"), *Listed(ReadWhirled)),
		ReadWhirled.Num() == SetWhirled.Num() && ReadWhirled.Includes(SetWhirled));
	TestFalse(TEXT("no leaves of their own lie still on the ground: its material draws them"), FPackageName::DoesPackageExist(TEXT("/DreamCity/FX/NS_DreamCityGroundLeaves")));

	const UMaterial* Leaf = LoadObject<UMaterial>(nullptr, TEXT("/DreamCity/Materials/M_DreamCityLeaf.M_DreamCityLeaf"));
	TestTrue(TEXT("their leaves' material, both faces, a Niagara mesh's, masked to the leaf"), Leaf && Leaf->IsTwoSided() && Leaf->GetUsageByFlag(MATUSAGE_NiagaraMeshParticles)
		&& Leaf->GetBlendMode() == BLEND_Masked);
	for (const UNiagaraSystem* System : { Falling, Stirred, Whirled })
	{
		const TArray<FString> Meshes = MeshesOf(*System);
		TestTrue(FString::Printf(TEXT("%s draws its leaves on the engine's flat plane (%s)"), *System->GetName(), *FString::Join(Meshes, TEXT(", "))),
			Meshes.Num() == 1 && Meshes[0] == TEXT("/Engine/BasicShapes/Plane.Plane"));
		// Its leaf looking down the world's collision as it nears its ground, so it lies on a kerb's top, a sidewalk's or a
		// road's as it is where the leaf comes down, not where it was stirred or fell from.
		TestEqual(FString::Printf(TEXT("%s looks down the world's collision for the ground under a falling leaf"), *System->GetName()),
			DreamCityLeavesAssetsTests::LookingDown(*System), 1);
	}
	// The leaf drawn with the ground's own code for its fallen leaves: every line of it that makes a leaf's browns, its patches'
	// tint, its shape and its colour the same in the leaves' material.
	const UMaterialFunction* Season = LoadObject<UMaterialFunction>(nullptr, TEXT("/DreamCity/Materials/MF_DreamCitySeason.MF_DreamCitySeason"));
	const TArray<FString> Ground = Season ? CustomLines(Season->GetExpressions(), TEXT("float cover")) : TArray<FString>();
	const TArray<FString> Drawn = Leaf ? CustomLines(Leaf->GetExpressions(), TEXT("float stalk")) : TArray<FString>();
	int32 Shared = 0;
	TArray<FString> Missing;
	for (const FString& Line : Ground)
	{
		for (const TCHAR* Start : { TEXT("float3 rust"), TEXT("float3 ochre"), TEXT("float3 umber"), TEXT("float3 sere"), TEXT("float3 ember"), TEXT("float3 gold"),
			TEXT("float3 tint"), TEXT("float w"), TEXT("float blade"), TEXT("float stalk"), TEXT("float edge"), TEXT("float3 c ="), TEXT("float rib"), TEXT("c *= tint") })
		{
			if (Line.StartsWith(Start))
			{
				++Shared;
				if (!Drawn.Contains(Line))
				{
					Missing.Add(Line);
				}
			}
		}
	}
	TestEqual(TEXT("the ground's leaf lines found"), Shared, 14);
	// Whether a leaf keeps the colour it is given its colour's alpha says: read whole, the particle colour's RGBA (its sixth
	// output; its first is its colour alone, with no alpha, and the shader would not compile).
	bool bWhole = false;
	for (const UMaterialExpression* Expression : Leaf ? Leaf->GetExpressions() : TConstArrayView<TObjectPtr<UMaterialExpression>>())
	{
		const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression);
		for (const FCustomInput& Input : Custom && Custom->Code.Contains(TEXT("Colour.a")) ? Custom->Inputs : TArray<FCustomInput>())
		{
			bWhole |= Input.InputName == TEXT("Colour") && Input.Input.OutputIndex == 5;
		}
	}
	TestTrue(TEXT("the leaf reads the particle's colour with its alpha"), bWhole);
	TestTrue(FString::Printf(TEXT("each of them the leaves' material's too (missing: %s)"), *FString::Join(Missing, TEXT(" | "))), Missing.IsEmpty() && !Drawn.IsEmpty());

#if WITH_METADATA
	// Each made with the path of the source within its root alone.
	int32 Looked = 0;
	TArray<FString> Carrying;
	for (const TCHAR* Path : { TEXT("/DreamCity/FX/NS_DreamCityFallingLeaves"), TEXT("/DreamCity/FX/NS_DreamCityStirredLeaves"), TEXT("/DreamCity/FX/Modules/DreamCityLeafWind"),
		TEXT("/DreamCity/FX/Modules/DreamCityLeafSpawn"), TEXT("/DreamCity/FX/Modules/DreamCityLeafFall"), TEXT("/DreamCity/FX/Modules/DreamCityLeafStir"),
		TEXT("/DreamCity/FX/Modules/DreamCityLeafWhirl"), TEXT("/DreamCity/FX/NS_DreamCityWhirledLeaves") })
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
	TestEqual(TEXT("eight looked at"), Looked, 8);
	TestTrue(FString::Printf(TEXT("none with the path of the machine that made it (%s)"), *FString::Join(Carrying, TEXT(", "))), Carrying.IsEmpty());
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesDrawnTest, "DreamCity.Leaves.ACitysLeavesFallAndAreStirredUpInAutumnAndNotInSummer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesDrawnTest::RunTest(const FString& Parameters)
{
	// A street tree 3 m from the view, in the middle of a cell whose ground gathers leaves everywhere, a sidewalk's.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	FDreamCityPoint& Tree = Data->Points.AddDefaulted_GetRef();
	Tree.Tags = { DreamCity::PointTags::Tree, TEXT("Deciduous") };
	Tree.Location = FVector(6700.0, 6400.0, 0.0);
	Tree.Size = FVector2D(400.0, 760.0);
	Tree.Id = FDreamCityId(EDreamCityIdKind::Instance, 0x0123456789ABCDEFull);
	FDreamCityGroundLeavesMap Map;
	Map.Cell = FIntPoint(0, 0);
	Map.Base = 15.0f;
	Map.Step = 0.1f;
	// A road 15 cm up from 64 to 71 m along y, none gathering on it but in its gutter, from 69 m to its kerb at 71; past the
	// kerb a sidewalk 15 cm over it, all that gather. Short of 64 m the kerb straight away, no gutter, and a lot's edge, half
	// as many again on its sidewalk, half as many beyond.
	Map.Heights.Init(0, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	Map.Litter.Init(128, DreamCity::GroundLeaves::Pixels * DreamCity::GroundLeaves::Pixels);
	for (int32 Row = 0; Row < DreamCity::GroundLeaves::Pixels; ++Row)
	{
		const bool bRoad = Row >= 64 && Row < 71;
		for (int32 Column = 0; Column < DreamCity::GroundLeaves::Pixels; ++Column)
		{
			const int32 Pixel = Row * DreamCity::GroundLeaves::Pixels + Column;
			Map.Heights[Pixel] = bRoad ? 0 : 150;
			Map.Litter[Pixel] = bRoad ? (Row >= 69 ? 128 : 0) : (Row == 63 ? 191 : (Row < 63 ? 64 : 128));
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
	Leaves.StirPlaces = 8;
	Leaves.StirLeavesAtOnce = 30;
	Leaves.StirRadius = 2000.0f;
	const FVector View(6400.0, 6400.0, 170.0);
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

	// In autumn, its leaves falling from the tree.
	UDreamCityWeatherLibrary::SetSeason(&World.Get(), 2.5f, false);
	UDreamCityWeatherLibrary::SetLitter(&World.Get(), 0.8f);
	Leaves.Refresh(View, FVector(1.0, 0.0, 0.0));
	TestEqual(TEXT("the tree read"), Leaves.Trees().Num(), 1);
	TestEqual(TEXT("its leaves falling"), Leaves.TreesFalling(), 1);
	TestEqual(TEXT("from a system of its own"), Systems(Leaves.FallingLeaves.Get()).Num(), 1);

	// A vehicle going by on the road stirs them up behind it in its gutter -- the band where most gather on the road, out to
	// the kerb, and not the sidewalk past the kerb the other side, where more do -- as many as gather there, flung after it and
	// a little out; the same one again only after its cooldown.
	FDreamCityStir Car;
	Car.At = View + FVector(500.0, 300.0, -155.0);
	Car.Velocity = FVector(1000.0, 0.0, 0.0);
	Car.Kind = EDreamCityStirKind::Vehicle;
	Car.Key = 1;
	const FName Source(TEXT("DreamCityLeavesTest"));
	DreamCity::Leaves::AddStirSource(&World.Get(), Source, [&Car](const UWorld&, const FVector&, double, TArray<FDreamCityStir>& Out) { Out.Add(Car); });
	Leaves.Stir(View, 0.1f);
	TestEqual(TEXT("a vehicle stirred them up"), Leaves.StirredLately(EDreamCityStirKind::Vehicle), 1);
	const TArray<UNiagaraComponent*> Stirred = Systems(Leaves.StirredLeaves.Get());
	if (TestEqual(TEXT("at a system of their own"), Stirred.Num(), 1))
	{
		// Its leaves, times its strength, how many gather there and the fallen leaves lying: 20 x 1 x 1.004 x 0.8.
		const int32 Count = Stirred[0]->GetOverrideParameters().GetParameterValue<int32>(FNiagaraVariable(FNiagaraTypeDefinition::GetIntDef(), TEXT("User.Count")));
		TestTrue(FString::Printf(TEXT("as many as gather there (%d)"), Count), Count == 16 || Count == 17);
		// The gutter's outermost point the steps out reach, 3.75 m off, on the road's ground.
		const FVector At = Stirred[0]->GetComponentLocation();
		TestTrue(FString::Printf(TEXT("behind it in its gutter (%s)"), *At.ToCompactString()),
			FMath::IsNearlyEqual(At.X, Car.At.X - 150.0, 1.0) && FMath::IsNearlyEqual(At.Y, Car.At.Y + 375.0, 1.0) && FMath::IsNearlyEqual(At.Z, 15.0, 0.1));
		const FVector3f Flung = Stirred[0]->GetOverrideParameters().GetParameterValue<FVector3f>(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Direction")));
		TestTrue(FString::Printf(TEXT("flung after it most and a little out (%s)"), *Flung.ToCompactString()), Flung.Y > 0.0 && Flung.X > 3.0f * Flung.Y);
	}
	Leaves.Stir(View, 0.1f);
	TestEqual(TEXT("not again so soon"), Leaves.StirredLately(EDreamCityStirKind::Vehicle), 1);
	DreamCity::Leaves::RemoveStirSource(&World.Get(), Source);

	// A gust blowing at the view as it looks along x: its front sweeps the view's ground, stirring places where leaves gather,
	// every one of them in the view's ground, until it is done. No whirlwind the while, one rising now and then as it may.
	IConsoleVariable* Whirls = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Stir.Whirl"));
	const int32 WhirlsWere = Whirls ? Whirls->GetInt() : -1;
	if (Whirls)
	{
		Whirls->Set(0, ECVF_SetByCode);
	}
	UDreamCityWeatherLibrary::SetWind(&World.Get(), FVector2D(-6.0, 0.0), 0.8f);
	const FVector Ahead(1.0, 0.0, 0.0);
	DreamCity::Leaves::FStirView Seen;
	Seen.At = FVector2D(View);
	Seen.Facing = FVector2D(1.0, 0.0);
	Seen.HalfAngle = 90.0f * 0.5f + 10.0f;
	const DreamCity::Leaves::FStirRules Rules = DreamCity::Leaves::StirRulesNow();
	TSet<FVector> Swept2;
	int32 Unseen = 0;
	bool bWent = false;
	for (int32 Step = 0; Step < 80; ++Step)
	{
		Leaves.Stir(View, 0.1f, Ahead, 90.0f);
		bWent |= Leaves.GustFront().bOn;
		for (const DreamCity::Leaves::FStirred& Each : Leaves.StirredInTheLastSecond())
		{
			if (Each.Kind == EDreamCityStirKind::Gust && Leaves.GustFront().Key == Each.Key && !Swept2.Contains(Each.At))
			{
				Swept2.Add(Each.At);
				Unseen += DreamCity::Leaves::InView(FVector2D(Each.At), Seen, Rules, true) ? 0 : 1;
			}
		}
	}
	const int32 Swept = Swept2.Num();
	TestTrue(TEXT("a front went"), bWent);
	TestFalse(TEXT("and is done"), Leaves.GustFront().bOn);
	// As the budget keeps up: 8 places in the air 3 s each, some 4 s of sweep -- about 10.
	TestTrue(FString::Printf(TEXT("it stirred places as it went, as the budget keeps up (%d)"), Swept), Swept >= 6 && Swept <= 14);
	TestEqual(TEXT("each of them in the view's ground"), Unseen, 0);
	if (Swept > 0)
	{
		const TArray<UNiagaraComponent*> Gusted = Systems(Leaves.StirredLeaves.Get());
		const FNiagaraUserRedirectionParameterStore& Set = Gusted[0]->GetOverrideParameters();
		const float Delay = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Delay")));
		const float Across = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.PatchAcross")));
		TestTrue(FString::Printf(TEXT("a place rising up to 0.3 s after the front reaches it (%.2f), from a strip across the wind (%.0f cm)"), Delay, Across),
			Delay >= 0.0f && Delay <= 0.3f && Across == 150.0f);
	}

	// A whirlwind, where the wind blows hard, made all but sure from the console: one, at an open place of the view's ground --
	// the test's world has nothing in it but its floor, every way clear -- holding its leaves 3.5 to 5 s, a second at least after
	// it has gathered them, and lifting them 2 to 4 m; none once the
	// console turns them off.
	IConsoleVariable* PerMinute = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Stir.WhirlPerMinute"));
	if (TestNotNull(TEXT("how many whirlwinds a minute, on the console"), PerMinute) && TestNotNull(TEXT("and whether any"), Whirls))
	{
		const float PerMinuteWas = PerMinute->GetFloat();
		Whirls->Set(1, ECVF_SetByCode);
		PerMinute->Set(1.0e7f, ECVF_SetByCode);
		UDreamCityWeatherLibrary::SetWind(&World.Get(), FVector2D(6.0, 0.0), 0.0f);
		Leaves.Stir(View, 0.1f, Ahead, 90.0f);
		TestEqual(TEXT("a whirlwind rose"), Leaves.StirredLately(EDreamCityStirKind::Whirl), 1);
		// At a system of its own, none of the places': its own leaves, as many as the effects' quality says as the fallen leaves
		// lie, gathered over its first 2.5 s; drifting on the wind a quarter of its speed, 1 to 2 m/s.
		const TArray<UNiagaraComponent*> Whirled = Systems(Leaves.WhirledLeaves.Get());
		TestEqual(TEXT("at a system of its own"), Whirled.Num(), 1);
		if (Whirled.Num() == 1 && Leaves.StirredLately(EDreamCityStirKind::Whirl) == 1)
		{
			const FNiagaraUserRedirectionParameterStore& Set = Whirled[0]->GetOverrideParameters();
			const float For = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Whirl")));
			const float High = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.WhirlHeight")));
			const float Rate = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Rate")));
			const FVector3f Drift = Set.GetParameterValue<FVector3f>(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Drift")));
			TestTrue(FString::Printf(TEXT("holding them %.1f s, lifting them %.0f cm"), For, High), For >= 3.5f && For <= 5.0f && High >= 200.0f && High <= 400.0f);
			const float Gathered = Rate * DreamCity::Leaves::Whirled::Gathers;
			TestTrue(FString::Printf(TEXT("gathering its own leaves, the quality's times the fallen leaves lying (%.1f of %d)"), Gathered, Leaves.WhirlLeavesNow()),
				FMath::IsNearlyEqual(Gathered, Leaves.WhirlLeavesNow() * 0.8f, 0.5f));
			TestTrue(FString::Printf(TEXT("drifting on the wind (%s)"), *Drift.ToCompactString()), FMath::IsNearlyEqual(Drift.X, 150.0f, 1.0f) && FMath::Abs(Drift.Y) < 1.0f);
			TestTrue(TEXT("in the view's ground"), DreamCity::Leaves::InView(FVector2D(Whirled[0]->GetComponentLocation()), Seen, Rules, true));
			TestEqual(TEXT("none of the places' budget taken"), Leaves.Stirring(), 0);
		}
		Whirls->Set(0, ECVF_SetByCode);
		Leaves.Stir(View, 10.0f, Ahead, 90.0f);
		Leaves.Stir(View, 0.1f, Ahead, 90.0f);
		TestEqual(TEXT("none once the console turns them off"), Leaves.StirredLately(EDreamCityStirKind::Whirl), 0);

		// One a source raises with a wall in the wind's way 5 m on: drifting, in the time it holds its leaves, no farther than
		// the width of its top short of the wall, 1.5 m.
		AStaticMeshActor* Wall = World.Get().SpawnActor<AStaticMeshActor>(View + FVector(1300.0, 0.0, 30.0), FRotator::ZeroRotator);
		Wall->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Wall->SetActorScale3D(FVector(0.2, 4.0, 4.0));
		FDreamCityStir Spin;
		Spin.At = View + FVector(800.0, 0.0, -170.0);
		Spin.Kind = EDreamCityStirKind::Whirl;
		Spin.Key = 3;
		DreamCity::Leaves::AddStirSource(&World.Get(), Source, [&Spin](const UWorld&, const FVector&, double, TArray<FDreamCityStir>& Out) { Out.Add(Spin); });
		Leaves.Stir(View, 0.1f, Ahead, 90.0f);
		DreamCity::Leaves::RemoveStirSource(&World.Get(), Source);
		const TArray<UNiagaraComponent*> Short = Systems(Leaves.WhirledLeaves.Get()).FilterByPredicate([&Spin](const UNiagaraComponent* Each)
		{
			return FVector::DistXY(Each->GetComponentLocation(), Spin.At) < 1.0;
		});
		if (TestEqual(TEXT("a source's whirlwind rose, the wall in its way"), Short.Num(), 1))
		{
			const FNiagaraUserRedirectionParameterStore& Set = Short[0]->GetOverrideParameters();
			const float For = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Whirl")));
			const FVector3f Drift = Set.GetParameterValue<FVector3f>(FNiagaraVariable(FNiagaraTypeDefinition::GetVec3Def(), TEXT("User.Drift")));
			// The wall's face 4.9 m on: 3.4 m of drift in all.
			TestTrue(FString::Printf(TEXT("drifting short of the wall (%s over %.1f s)"), *Drift.ToCompactString(), For),
				FMath::IsNearlyEqual(Drift.X * For, 340.0f, 2.0f) && FMath::Abs(Drift.Y) < 1.0f);
		}
		Wall->Destroy();
		PerMinute->Set(PerMinuteWas, ECVF_SetByCode);
		Whirls->Set(WhirlsWere, ECVF_SetByCode);
	}
	UDreamCityWeatherLibrary::SetWind(&World.Get(), FVector2D::ZeroVector, 0.0f);

	// Under snow, none -- the same vehicle stirring them once it is gone; in summer, nothing.
	FDreamCityWeather Snowing;
	Snowing.Snow = 1.0f;
	UDreamCityWeatherLibrary::SetWeather(&World.Get(), Snowing);
	Car.Key = 2;
	DreamCity::Leaves::AddStirSource(&World.Get(), Source, [&Car](const UWorld&, const FVector&, double, TArray<FDreamCityStir>& Out) { Out.Add(Car); });
	Leaves.Stir(View, 0.1f);
	TestEqual(TEXT("under snow no vehicle stirs any"), Leaves.StirredLately(EDreamCityStirKind::Vehicle), 0);
	UDreamCityWeatherLibrary::SetWeather(&World.Get(), FDreamCityWeather());
	Leaves.Stir(View, 1.0f);
	TestEqual(TEXT("and the snow gone, it does"), Leaves.StirredLately(EDreamCityStirKind::Vehicle), 1);
	DreamCity::Leaves::RemoveStirSource(&World.Get(), Source);
	UDreamCityWeatherLibrary::SetSeason(&World.Get(), 1.0f, true);
	Leaves.Refresh(View, FVector(1.0, 0.0, 0.0));
	TestEqual(TEXT("no leaves falling in summer"), Leaves.TreesFalling(), 0);
	return true;
}

#endif
