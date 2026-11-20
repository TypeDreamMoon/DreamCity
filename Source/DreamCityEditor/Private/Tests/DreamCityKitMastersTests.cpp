// Copyright DreamMoon. All Rights Reserved.

// The plugin's master materials and material functions, as committed: each reads the time of day -- the night, the hour -- and
// the weather from the collection by identities the collection committed with them has. A master made again with a collection
// made again would otherwise point at a parameter the collection on disk does not have, and fail to compile in the game --
// every piece of the kits drawn in the default material -- while the editor's own tests, which never compile it, pass.

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityNight.h"
#include "KitMeshes/DreamCityKitMaterials.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionFunctionInput.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialExpressionMaterialFunctionCall.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitFunctionIdsTest, "DreamCity.Editor.KitMeshes.AFunctionMadeAgainKeepsWhatCalledItConnected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitFunctionIdsTest::RunTest(const FString& Parameters)
{
	// A material calls a function and finds its inputs by their identities. The library's functions are made anew each time
	// the kits are made, so one made again keeps its inputs' and outputs' identities (KeepIds) -- or a material that called it
	// before, a pack's own or a copy of one, would be left with nothing on them: the weather's colour black.
	using namespace DreamCity::KitMeshes;
	UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
	if (!TestNotNull(TEXT("the collection"), Collection))
	{
		return false;
	}
	UPackage* Package = GetTransientPackage();
	UMaterialFunction* Before = CreateWeatherFunction(Package, MakeUniqueObjectName(Package, UMaterialFunction::StaticClass(), TEXT("WeatherBefore")), Collection);
	UMaterial* Material = NewObject<UMaterial>(Package, MakeUniqueObjectName(Package, UMaterial::StaticClass(), TEXT("CallsTheWeather")));
	UMaterialExpressionMaterialFunctionCall* Call = CastChecked<UMaterialExpressionMaterialFunctionCall>(
		UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMaterialFunctionCall::StaticClass()));
	Call->SetMaterialFunction(Before);
	UMaterialExpression* Colour = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant3Vector::StaticClass());
	TestTrue(TEXT("the material feeds the weather a colour"), UMaterialEditingLibrary::ConnectMaterialExpressions(Colour, FString(), Call, TEXT("BaseColor")));
	TestTrue(TEXT("and takes its colour back"), UMaterialEditingLibrary::ConnectMaterialProperty(Call, TEXT("BaseColor"), MP_BaseColor));
	const auto Fed = [Call](const FName Name)
	{
		const FFunctionExpressionInput* Input = Call->FunctionInputs.FindByPredicate([Name](const FFunctionExpressionInput& Each) { return Each.ExpressionInput && Each.ExpressionInput->InputName == Name; });
		return Input ? Input->Input.Expression : nullptr;
	};
	const auto Takes = [Material, Call]()
	{
		const FExpressionInput& Out = Material->GetEditorOnlyData()->BaseColor;
		const int32 Index = Call->FunctionOutputs.IndexOfByPredicate([](const FFunctionExpressionOutput& Each) { return Each.ExpressionOutput && Each.ExpressionOutput->OutputName == TEXT("BaseColor"); });
		return Out.Expression == Call && Out.OutputIndex == Index;
	};

	// The call as it is loaded once its function was saved again: its function the new one, its inputs and outputs found again
	// by their identities (switching a call to another function in the editor matches them by name instead).
	const auto Reload = [Call](UMaterialFunction* Function)
	{
		Call->MaterialFunction = Function;
		Call->UpdateFromFunctionResource();
	};

	// Made again and given what it had: the call still feeds it the colour and takes its colour.
	UMaterialFunction* Again = CreateWeatherFunction(Package, MakeUniqueObjectName(Package, UMaterialFunction::StaticClass(), TEXT("WeatherAgain")), Collection);
	KeepIds(*Again, IdsOf(*Before));
	Reload(Again);
	TestTrue(TEXT("made again with its identities, the call still feeds it the colour"), Fed(TEXT("BaseColor")) == Colour);
	TestTrue(TEXT("and still takes its colour"), Takes());

	// Made again with new ones, as it was before it kept them: the colour fed to it is lost.
	UMaterialFunction* Anew = CreateWeatherFunction(Package, MakeUniqueObjectName(Package, UMaterialFunction::StaticClass(), TEXT("WeatherAnew")), Collection);
	Reload(Anew);
	TestTrue(TEXT("made again with new identities, the call loses what it fed it"), Fed(TEXT("BaseColor")) == nullptr);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
