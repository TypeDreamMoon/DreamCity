// Copyright DreamMoon. All Rights Reserved.

// The plugin's master materials, as committed: each reads the night from the collection by an identity the collection
// committed with them has. A master made again with a collection made again would otherwise point at a parameter the
// collection on disk does not have, and fail to compile in the game -- every piece of the kits drawn in the default
// material -- while the editor's own tests, which never compile it, pass.

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityNight.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitMastersNightTest, "DreamCity.Editor.KitMeshes.EveryMasterReadsTheNightTheCollectionHas",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitMastersNightTest::RunTest(const FString& Parameters)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ TEXT("/DreamCity/Materials") }, /*bForceRescan=*/false);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TEXT("/DreamCity/Materials"), Assets, /*bRecursive=*/true);
	int32 Read = 0;
	for (const FAssetData& Asset : Assets)
	{
		const UMaterial* Material = Asset.IsInstanceOf(UMaterial::StaticClass()) ? Cast<UMaterial>(Asset.GetAsset()) : nullptr;
		if (!Material)
		{
			continue;
		}
		for (const UMaterialExpression* Expression : Material->GetExpressions())
		{
			const UMaterialExpressionCollectionParameter* Night = Cast<UMaterialExpressionCollectionParameter>(Expression);
			if (!Night)
			{
				continue;
			}
			++Read;
			// Loaded, the expression takes its name from the collection by its identity: None where the collection has none.
			const FName Found = Night->Collection ? Night->Collection->GetParameterName(Night->ParameterId) : NAME_None;
			TestEqual(FString::Printf(TEXT("%s reads the night from %s by an identity it has"), *Material->GetName(),
				Night->Collection ? *Night->Collection->GetName() : TEXT("nothing")), Found, DreamCity::Night::Parameter);
		}
	}
	TestTrue(FString::Printf(TEXT("the masters that light up at night read it (%d)"), Read), Read >= 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
