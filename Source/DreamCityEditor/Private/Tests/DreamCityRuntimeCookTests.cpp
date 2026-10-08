// Copyright DreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeCookDependenciesTest, "DreamCity.Editor.RuntimeCook.SavedRuntimeMapKeepsExpansionResources",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeCookDependenciesTest::RunTest(const FString& Parameters)
{
	using namespace UE::AssetRegistry;
	// A unique folder prevents the fixture from overwriting project content, including a fixture kept for a cook.
	const FString Folder = TEXT("/Game/DreamCityTests/RuntimeCook/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString MapPath = Folder + TEXT("/RuntimeMap");
	TArray<FString> Files;
	TArray<TStrongObjectPtr<UObject>> Assets;
	UWorld* World = nullptr;
	bool bKeep = false;
	ON_SCOPE_EXIT
	{
		if (World)
		{
			if (!bKeep)
			{
				FAssetRegistryModule::AssetDeleted(World);
				World->GetPackage()->SetDirtyFlag(false);
			}
			World->DestroyWorld(false);
		}
		if (!bKeep)
		{
			for (const TStrongObjectPtr<UObject>& Asset : Assets)
			{
				FAssetRegistryModule::AssetDeleted(Asset.Get());
				Asset->ClearFlags(RF_Public | RF_Standalone);
				Asset->GetPackage()->SetDirtyFlag(false);
			}
			for (const FString& File : Files)
			{
				TestTrue(FString::Printf(TEXT("removed fixture file %s"), *File), IFileManager::Get().Delete(*File, false, true));
			}
			// Only the exact, now-empty GUID directory; never remove a project-content tree recursively.
			IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder), false, false);
		}
	};
	const auto Save = [this, &Files](UObject& Asset, const FString& Extension)
	{
		const FString Filename = FPackageName::LongPackageNameToFilename(Asset.GetPackage()->GetName(), Extension);
		Files.Add(Filename);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return TestTrue(FString::Printf(TEXT("saved %s"), *Asset.GetPathName()), UPackage::SavePackage(Asset.GetPackage(), &Asset, *Filename, Args));
	};

	UStaticMesh* SourceMesh = LoadObject<UStaticMesh>(nullptr, DreamCity::BoxMesh);
	UMaterialInterface* SourceMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!TestNotNull(TEXT("the fixture's source mesh"), SourceMesh) || !TestNotNull(TEXT("the fixture's source material"), SourceMaterial))
	{
		return false;
	}
	UStaticMesh* Mesh = DuplicateObject<UStaticMesh>(SourceMesh, CreatePackage(*(Folder + TEXT("/RuntimeMesh"))), TEXT("RuntimeMesh"));
	UMaterialInterface* Material = DuplicateObject<UMaterialInterface>(SourceMaterial, CreatePackage(*(Folder + TEXT("/RuntimeMaterial"))), TEXT("RuntimeMaterial"));
	UDreamCityData* Data = NewObject<UDreamCityData>(CreatePackage(*(Folder + TEXT("/City"))), TEXT("City"), RF_Public | RF_Standalone);
	Assets.Emplace(Mesh);
	Assets.Emplace(Material);
	Assets.Emplace(Data);
	Mesh->SetFlags(RF_Public | RF_Standalone);
	Material->SetFlags(RF_Public | RF_Standalone);
	// No baked geometry or actor holds these assets. Their only incoming references are strings in expansion data.
	FDreamCityGrammarIR& Grammar = Data->Expansion.Grammars.AddDefaulted_GetRef();
	Grammar.Name = TEXT("Runtime");
	FDreamCityGrammarRule& Rule = Grammar.Rules.AddDefaulted_GetRef();
	Rule.Tail = EDreamCityRuleTail::Terminal;
	Rule.Terminal.Asset = Mesh->GetPathName();
	Rule.Terminal.Material = FName(*Material->GetPathName());
	Data->Expansion.Sort();
	// Do not call RebuildRuntimeAssets: the real package save must invoke PreSave and harvest the soft references.
	if (!Save(*Mesh, FPackageName::GetAssetPackageExtension()) || !Save(*Material, FPackageName::GetAssetPackageExtension())
		|| !Save(*Data, FPackageName::GetAssetPackageExtension()))
	{
		return false;
	}

	World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("RuntimeMap"), CreatePackage(*MapPath));
	if (!TestNotNull(TEXT("the runtime-only map"), World))
	{
		return false;
	}
	World->SetFlags(RF_Public | RF_Standalone);
	AActor* Holder = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("the runtime holder"), Holder))
	{
		return false;
	}
	UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder, TEXT("RuntimeCity"));
	Runtime->City = Data;
	Holder->SetRootComponent(Runtime);
	Holder->AddInstanceComponent(Runtime);
	Runtime->RegisterComponent();
	if (!Save(*World, FPackageName::GetMapPackageExtension()))
	{
		return false;
	}

	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanFilesSynchronous(Files, true);
	TArray<FAssetDependency> CityDependencies;
	TestTrue(TEXT("the saved city's dependencies were read from disk"), Registry.GetDependencies(FAssetIdentifier(Data->GetPackage()->GetFName()), CityDependencies, EDependencyCategory::Package));
	for (const UObject* Resource : { static_cast<UObject*>(Mesh), static_cast<UObject*>(Material) })
	{
		const FName PackageName = Resource->GetPackage()->GetFName();
		const FAssetDependency* Dependency = CityDependencies.FindByPredicate([PackageName](const FAssetDependency& Each) { return Each.AssetId.PackageName == PackageName; });
		TestTrue(FString::Printf(TEXT("%s is a soft game dependency in the saved package"), *PackageName.ToString()), Dependency
			&& EnumHasAnyFlags(Dependency->Properties, EDependencyProperty::Game)
			&& !EnumHasAnyFlags(Dependency->Properties, EDependencyProperty::Hard));
	}
	TArray<FAssetDependency> MapDependencies;
	TestTrue(TEXT("the saved map's dependencies were read from disk"), Registry.GetDependencies(FAssetIdentifier(FName(*MapPath)), MapDependencies, EDependencyCategory::Package));
	TestTrue(TEXT("the map has a hard game dependency on the city"), MapDependencies.ContainsByPredicate([Data](const FAssetDependency& Each)
	{
		return Each.AssetId.PackageName == Data->GetPackage()->GetFName() && EnumHasAllFlags(Each.Properties, EDependencyProperty::Hard | EDependencyProperty::Game);
	}));
	TestFalse(TEXT("the map does not directly reference either resource"), MapDependencies.ContainsByPredicate([Mesh, Material](const FAssetDependency& Each)
	{
		return Each.AssetId.PackageName == Mesh->GetPackage()->GetFName() || Each.AssetId.PackageName == Material->GetPackage()->GetFName();
	}));
	bKeep = !HasAnyErrors() && FParse::Param(FCommandLine::Get(), TEXT("DreamCityKeepCookFixture"));
	if (bKeep)
	{
		const FString Report = FString::Printf(TEXT("DreamCity cook fixture retained: -Map=%s; mesh=%s; material=%s"), *MapPath, *Mesh->GetPathName(), *Material->GetPathName());
		AddInfo(Report);
		UE_LOG(LogDreamCity, Display, TEXT("%s"), *Report);
	}
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
