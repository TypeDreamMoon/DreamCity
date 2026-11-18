// Copyright DreamMoon. All Rights Reserved.

// The plugin's master materials, as committed: each reads the night and the weather from the collection by identities the
// collection committed with them has. A master made again with a collection made again would otherwise point at a parameter the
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitMastersNightTest, "DreamCity.Editor.KitMeshes.EveryMasterReadsWhatTheCollectionHasByItsIdentity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitMastersNightTest::RunTest(const FString& Parameters)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ TEXT("/DreamCity/Materials") }, /*bForceRescan=*/false);
	TArray<FAssetData> Assets;
	Registry.GetAssetsByPath(TEXT("/DreamCity/Materials"), Assets, /*bRecursive=*/true);
	int32 Read = 0;
	int32 Nights = 0;
	for (const FAssetData& Asset : Assets)
	{
		const UMaterial* Material = Asset.IsInstanceOf(UMaterial::StaticClass()) ? Cast<UMaterial>(Asset.GetAsset()) : nullptr;
		if (!Material)
		{
			continue;
		}
		for (const UMaterialExpression* Expression : Material->GetExpressions())
		{
			const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression);
			if (!Parameter)
			{
				continue;
			}
			++Read;
			// Loaded, the expression takes its name from the collection by its identity: None where the collection has none.
			const FName Found = Parameter->Collection ? Parameter->Collection->GetParameterName(Parameter->ParameterId) : NAME_None;
			TestTrue(FString::Printf(TEXT("%s reads %s from %s by an identity it has"), *Material->GetName(), *Parameter->ParameterName.ToString(),
				Parameter->Collection ? *Parameter->Collection->GetName() : TEXT("nothing")), !Found.IsNone() && Found == Parameter->ParameterName);
			Nights += Found == DreamCity::Night::Parameter ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the masters that light up at night read it (%d of %d)"), Nights, Read), Nights >= 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
