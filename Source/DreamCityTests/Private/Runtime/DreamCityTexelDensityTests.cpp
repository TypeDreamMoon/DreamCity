// Copyright DreamMoon. All Rights Reserved.

// Every static mesh drawn has its texel density set for each slot its sections draw with: texture streaming asks it of each,
// and a cooked game whose mesh has it unset ensures (UStaticMesh::GetUVChannelData). A mesh built at runtime has it unset
// unless its maker sets it: the editor sets it as the mesh's resources start -- of zero, for a fast build, whose sections are
// given no density -- and a cooked game, with no editor data, leaves it unset. So the far view's own meshes are looked at as
// built, set and above zero, as their texture coordinates are; and every static mesh asset of the plugin and the project as
// loaded, set, as the cooker saves it. A slot of zero density is no fault of an asset's: its texture coordinates may meet at a
// point (a road's marking, a tunnel's lining, a far car's trim).

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFarComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "StaticMeshResources.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTexelDensityTests
{
	/** Which of Mesh's slots its first LOD draws with has its texel density unset -- or, bAboveZero, of zero -- each as its
	 *  index and why; empty if none. */
	TArray<FString> Unset(const UStaticMesh& Mesh, const bool bAboveZero)
	{
		TArray<FString> Out;
		const FStaticMeshRenderData* RenderData = Mesh.GetRenderData();
		if (!RenderData || RenderData->LODResources.IsEmpty())
		{
			return Out;
		}
		const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
		const TArray<FStaticMaterial>& Slots = Mesh.GetStaticMaterials();
		TSet<int32> Seen;
		for (const FStaticMeshSection& Section : LOD.Sections)
		{
			const int32 Index = Section.MaterialIndex;
			if (Section.NumTriangles == 0 || Seen.Contains(Index))
			{
				continue;
			}
			Seen.Add(Index);
			if (!Slots.IsValidIndex(Index))
			{
				Out.Add(FString::Printf(TEXT("slot %d: none, of %d"), Index, Slots.Num()));
				continue;
			}
			const FMeshUVChannelInfo& Data = Slots[Index].UVChannelData;
			if (!Data.bInitialized)
			{
				Out.Add(FString::Printf(TEXT("slot %d: unset"), Index));
			}
			else if (bAboveZero && LOD.GetNumTexCoords() > 0 && !(Data.LocalUVDensities[0] > 0.0f))
			{
				Out.Add(FString::Printf(TEXT("slot %d: of density %g"), Index, Data.LocalUVDensities[0]));
			}
		}
		return Out;
	}

	/** Every static mesh asset under Root, loaded, its slots drawn with each set: an error for each that is not. */
	void LookUnder(FAutomationTestBase& Test, const FName Root)
	{
		IAssetRegistry& Registry = IAssetRegistry::GetChecked();
		Registry.WaitForCompletion();
		FARFilter Filter;
		Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
		Filter.PackagePaths.Add(Root);
		Filter.bRecursivePaths = true;
		TArray<FAssetData> Found;
		Registry.GetAssets(Filter, Found);
		int32 Looked = 0;
		int32 Bad = 0;
		for (const FAssetData& Asset : Found)
		{
			UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
			if (!Mesh)
			{
				continue;
			}
#if WITH_EDITOR
			if (Mesh->IsCompiling())
			{
				FStaticMeshCompilingManager::Get().FinishCompilation({ Mesh });
			}
#endif
			++Looked;
			const TArray<FString> Problems = Unset(*Mesh, false);
			Bad += Problems.IsEmpty() ? 0 : 1;
			for (const FString& Problem : Problems)
			{
				Test.AddError(FString::Printf(TEXT("%s, %s"), *Asset.GetObjectPathString(), *Problem));
			}
			if (Looked % 256 == 0)
			{
				CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s: %d static meshes looked at, %d with a slot drawn with its texel density unset"), *Root.ToString(), Looked, Bad));
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarTexelDensityTest, "DreamCity.Meshes.TexelDensity.EveryMeshAFarViewBuildsHasOneForEachSlot",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarTexelDensityTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestTrue(TEXT("its masses kept"), !Data->FarMasses.IsEmpty()))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* Far = CityActor->Far;
		if (!TestNotNull(TEXT("the city's far view"), Far))
		{
			return false;
		}
		for (int32 Step = 0; Step < 200 && (Far->IsWorking() || Far->NumBoxes() == 0); ++Step)
		{
			World.Tick(0.05f);
			Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
			FPlatformProcess::Sleep(0.02f);
		}
		if (!TestTrue(TEXT("its boxes built"), !Far->IsWorking() && Far->NumBoxes() > 0))
		{
			return false;
		}
		TSet<const UStaticMesh*> Meshes;
		CityActor->ForEachComponent<UStaticMeshComponent>(false, [&Meshes](const UStaticMeshComponent* Component)
		{
			if (const UStaticMesh* Mesh = Component->GetStaticMesh())
			{
				Meshes.Add(Mesh);
			}
		});
		TestTrue(TEXT("its own meshes drawn: its boxes', its roofs', its ground's, its traffic's"), Meshes.Num() >= 4);
		for (const UStaticMesh* Mesh : Meshes)
		{
			for (const FString& Problem : Unset(*Mesh, true))
			{
				AddError(FString::Printf(TEXT("%s, %s"), *Mesh->GetPathName(), *Problem));
			}
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPluginTexelDensityTest, "DreamCity.Meshes.TexelDensity.EveryStaticMeshOfThePluginHasOneForEachSlot",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityPluginTexelDensityTest::RunTest(const FString& Parameters)
	{
		LookUnder(*this, TEXT("/DreamCity"));
		return true;
	}

	// The project's: its baked cells, its far cars, whatever else it has; as long as it takes to load them all.
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectTexelDensityTest, "DreamCity.Meshes.TexelDensity.EveryStaticMeshOfTheProjectHasOneForEachSlot",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityProjectTexelDensityTest::RunTest(const FString& Parameters)
	{
		LookUnder(*this, TEXT("/Game"));
		return true;
	}
}

#endif
