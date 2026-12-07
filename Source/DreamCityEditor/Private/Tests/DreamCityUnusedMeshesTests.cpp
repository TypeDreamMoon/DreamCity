// Copyright DreamMoon. All Rights Reserved.

// The meshes baked of a city that no map uses any more go: one no package refers to and nothing has loaded. One a saved
// package refers to stays, and so does one still loaded -- an unsaved map's.

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityData.h"
#include "DreamCityUnusedMeshes.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUnusedMeshesTest, "DreamCity.Editor.Cells.MeshesNoMapUsesAnyMoreGo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityUnusedMeshesTest::RunTest(const FString& Parameters)
{
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityUnused_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/UnusedMeshes") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	const auto Unload = [&Mount](const TFunction<bool(const FString&)>& Which)
	{
		TArray<UPackage*> Packages;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (It->GetName().StartsWith(Mount) && Which(It->GetName()))
			{
				It->SetDirtyFlag(false);
				Packages.Add(*It);
			}
		}
		UPackageTools::FUnloadPackageParams Params(Packages);
		Params.bUnloadDirtyPackages = true;
		Params.bResetTransBuffer = false;
		UPackageTools::UnloadPackages(Params);
	};
	ON_SCOPE_EXIT
	{
		Unload([](const FString&) { return true; });
		FPackageName::UnRegisterMountPoint(Mount, Directory);
		DreamCityEditorTests::DeleteFixtureDirectory(Directory);
	};
	const auto Save = [this](UObject& Asset)
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString File = FPackageName::LongPackageNameToFilename(Asset.GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		TestTrue(FString::Printf(TEXT("saved %s"), *Asset.GetName()), UPackage::SavePackage(Asset.GetOutermost(), &Asset, *File, Args));
		return File;
	};
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the engine's cube"), Cube))
	{
		return false;
	}
	const auto Mesh = [&Cube](const FString& Path)
	{
		UStaticMesh* Made = DuplicateObject<UStaticMesh>(Cube, CreatePackage(*Path), *FPackageName::GetShortName(Path));
		Made->SetFlags(RF_Public | RF_Standalone);
		return Made;
	};
	// A city's meshes: a shared cell mesh of an older bake no map uses, a lot mesh a saved asset refers to, and a mesh of a
	// map baked and not saved, still loaded.
	const FString City = Mount + TEXT("City");
	const FString Unused = City + TEXT("_Cells/SM_Cell_0_0");
	const FString Used = City + TEXT("_Lots/SM_Lot_1");
	const FString Loaded = City + TEXT("_Worlds/Map_0123456789abcdef/Cells/SM_Cell_1_0");
	const FString UnusedFile = Save(*Mesh(Unused));
	const FString UsedFile = Save(*Mesh(Used));
	const FString LoadedFile = Save(*Mesh(Loaded));
	// What refers to it: a city asset whose pieces are drawn with it, as its runtime assets say.
	UDreamCityData* User = NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("User"))), TEXT("User"), RF_Public | RF_Standalone);
	User->Instances.AddDefaulted_GetRef().Mesh = Used;
	Save(*User);
	Unload([&Loaded](const FString& Name) { return Name != Loaded; });
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ Mount.LeftChop(1) }, /*bForceRescan=*/true);
	Registry.WaitForCompletion();

	const TArray<FString> Removed = DreamCityEditor::RemoveUnusedMeshes(City);
	TestEqual(TEXT("one mesh went"), Removed.Num(), 1);
	TestTrue(TEXT("the one no package refers to"), Removed.Contains(Unused) && !IFileManager::Get().FileExists(*UnusedFile));
	TestTrue(TEXT("one a saved asset refers to stays"), IFileManager::Get().FileExists(*UsedFile));
	TestTrue(TEXT("one still loaded stays"), IFileManager::Get().FileExists(*LoadedFile));
	return true;
}

#endif
