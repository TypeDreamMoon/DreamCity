// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellBake.h"

#include "Components/StaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCellUndoTests
{
	ADreamCityCellActor* FindCell(UWorld& World)
	{
		TActorIterator<ADreamCityCellActor> It(&World);
		return It ? *It : nullptr;
	}

	TMap<FString, EObjectFlags> AssetFlags(UPackage& Package)
	{
		TMap<FString, EObjectFlags> Flags;
		ForEachObjectWithPackage(&Package, [&Flags](UObject* Object)
		{
			Flags.Add(Object->GetPathName(), Object->GetFlags() & (RF_Public | RF_Standalone));
			return true;
		});
		return Flags;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellUndoTest, "DreamCity.Editor.Cells.UndoingARemovalMakesItsMeshAnAssetAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellUndoTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCellUndoTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityCellUndo_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellUndo") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*(Mount + TEXT("Map"))));
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		// The transactions below hold the fixture's objects; let them go before the packages are unloaded.
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity cell undo test")));
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		Data.Reset();
		TArray<UPackage*> Packages;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (It->GetName().StartsWith(Mount))
			{
				It->SetDirtyFlag(false);
				Packages.Add(*It);
			}
		}
		UPackageTools::FUnloadPackageParams Unload(Packages);
		Unload.bUnloadDirtyPackages = true;
		Unload.bResetTransBuffer = false;
		UPackageTools::UnloadPackages(Unload);
		FPackageName::UnRegisterMountPoint(Mount, Directory);
		TestTrue(TEXT("removed the exact private fixture directory"), DreamCityEditorTests::DeleteFixtureDirectory(Directory));
	};

	FDreamCitySurfaceMesh Surface;
	Surface.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Surface.Indices = { 0, 1, 2 };
	Data->City = TEXT("UndoCity");
	Data->Surfaces.Add(Surface);
	FDreamCityBakeOptions Options;
	Options.CellSize = 1000.0;
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
	}
	ADreamCityCellActor* Cell = FindCell(*World);
	UStaticMesh* Mesh = Cell ? Cell->Surfaces->GetStaticMesh() : nullptr;
	if (!TestNotNull(TEXT("the baked cell's mesh"), Mesh))
	{
		return false;
	}
	UPackage* MeshPackage = Mesh->GetOutermost();
	{
		// Saved, as a map's cell meshes are before a later bake removes one.
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString File = FPackageName::LongPackageNameToFilename(MeshPackage->GetName(), FPackageName::GetAssetPackageExtension());
		TestTrue(TEXT("saved the cell's mesh"), UPackage::SavePackage(MeshPackage, Mesh, *File, Args));
	}
	const TMap<FString, EObjectFlags> Saved = AssetFlags(*MeshPackage);

	// One transaction removes the cell, as Bake Into Cells in the Details panel does.
	Data->Surfaces.Reset();
	GEditor->BeginTransaction(TEXT("DreamCityTests"), FText::FromString(TEXT("Bake Into Cells")), nullptr);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		TestEqual(TEXT("the bake removes the cell"), Result.Removed, 1);
	}
	GEditor->EndTransaction();
	TestNull(TEXT("the cell is gone"), FindCell(*World));
	TestFalse(TEXT("its mesh is retired"), Mesh->IsAsset());
	TestTrue(TEXT("its package is empty, for saving to delete"), UPackage::IsEmptyPackage(MeshPackage));

	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	Cell = FindCell(*World);
	if (!TestNotNull(TEXT("the undo brings the cell back"), Cell))
	{
		return false;
	}
	TestTrue(TEXT("drawing its mesh"), Cell->Surfaces->GetStaticMesh() == Mesh);
	TestTrue(TEXT("which is an asset again"), Mesh->IsAsset());
	TestFalse(TEXT("so saving keeps its package"), UPackage::IsEmptyPackage(MeshPackage));
	TestTrue(TEXT("every object of the package has its flags back"), AssetFlags(*MeshPackage).OrderIndependentCompareEqual(Saved));

	GEngine->Exec(World, TEXT("TRANSACTION REDO"));
	TestNull(TEXT("the redo removes the cell again"), FindCell(*World));
	TestFalse(TEXT("and retires its mesh again"), Mesh->IsAsset());
	TestTrue(TEXT("its package empty again"), UPackage::IsEmptyPackage(MeshPackage));

	// A bake drawing the cell again revives the retired mesh the same way.
	Data->Surfaces.Add(Surface);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		TestEqual(TEXT("the cell is baked again"), Result.Added, 1);
	}
	Cell = FindCell(*World);
	TestTrue(TEXT("into the same mesh"), Cell && Cell->Surfaces->GetStaticMesh() == Mesh);
	const TMap<FString, EObjectFlags> Revived = AssetFlags(*MeshPackage);
	for (const TPair<FString, EObjectFlags>& Had : Saved)
	{
		// A rebuild may make subobjects of its own; those there before have their flags back.
		const EObjectFlags* Now = Revived.Find(Had.Key);
		TestTrue(FString::Printf(TEXT("%s has the flags it had"), *Had.Key), !Now || *Now == Had.Value);
	}
	TestTrue(TEXT("the mesh is an asset"), Mesh->IsAsset());

	// The listener that gave the mesh back its flags goes with the module: the editor's delegate must not outlive its code.
	TestTrue(TEXT("a retired mesh made the bake listen for undo"), DreamCityEditor::IsListeningForUndo());
	DreamCityEditor::ShutdownCellBake();
	TestFalse(TEXT("and the module's shutdown stops it"), DreamCityEditor::IsListeningForUndo());
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
