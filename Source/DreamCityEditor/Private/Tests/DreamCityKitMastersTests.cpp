// Copyright DreamMoon. All Rights Reserved.

// The plugin's master materials and material functions, as committed: each reads the time of day -- the night, the hour -- and
// the weather from the collection by identities the collection committed with them has. A master made again with a collection
// made again would otherwise point at a parameter the collection on disk does not have, and fail to compile in the game --
// every piece of the kits drawn in the default material -- while the editor's own tests, which never compile it, pass.

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityNight.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialFunction.h"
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
	int32 Night = 0;
	int32 Hour = 0;
	for (const FAssetData& Asset : Assets)
	{
		TConstArrayView<TObjectPtr<UMaterialExpression>> Expressions;
		if (const UMaterial* Material = Asset.IsInstanceOf(UMaterial::StaticClass()) ? Cast<UMaterial>(Asset.GetAsset()) : nullptr)
		{
			Expressions = Material->GetExpressions();
		}
		else if (const UMaterialFunction* Function = Asset.IsInstanceOf(UMaterialFunction::StaticClass()) ? Cast<UMaterialFunction>(Asset.GetAsset()) : nullptr)
		{
			Expressions = Function->GetExpressions();
		}
		for (const UMaterialExpression* Expression : Expressions)
		{
			const UMaterialExpressionCollectionParameter* Read = Cast<UMaterialExpressionCollectionParameter>(Expression);
			if (!Read)
			{
				continue;
			}
			// Loaded, the expression takes its name from the collection by its identity: None where the collection has none.
			const FName Found = Read->Collection ? Read->Collection->GetParameterName(Read->ParameterId) : NAME_None;
			TestTrue(FString::Printf(TEXT("%s reads %s from %s by an identity it has"), *Asset.AssetName.ToString(), *Read->ParameterName.ToString(),
				Read->Collection ? *Read->Collection->GetName() : TEXT("nothing")), Found != NAME_None && Found == Read->ParameterName);
			Night += Found == DreamCity::Night::Parameter ? 1 : 0;
			Hour += Found == DreamCity::Night::HourParameter ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the masters that light up at night read the night (%d)"), Night), Night >= 2);
	TestTrue(FString::Printf(TEXT("and the hour, as the window function does (%d)"), Hour), Hour >= 3);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
