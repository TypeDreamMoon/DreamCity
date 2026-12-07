// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellBake.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityWorldCompile.h"
#include "EditorWorldUtils.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "UObject/GarbageCollection.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellPersistenceTest, "DreamCity.Editor.Cells.RemovalWaitsForSave",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellPersistenceTest::RunTest(const FString& Parameters)
{
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityPersistence_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellPersistence") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	// Reopening the saved map below finds its actors through the asset registry, which gathers a new mount in the
	// background. Still gathering it when the map reopens, the partition can miss the cell saved moments before. A
	// project's mounts have long been gathered when anyone rebakes a map: let this one be gathered too.
	IAssetRegistry::GetChecked().WaitForCompletion();
	const FString CityPath = Mount + TEXT("City");
	const FString MapPath = Mount + TEXT("Map");
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*CityPath), TEXT("City"), RF_Public | RF_Standalone));
	TUniquePtr<FScopedEditorWorld> EditorWorld;
	const auto OwnedPackages = [&Mount](UPackage* Except = nullptr)
	{
		TArray<UPackage*> Packages;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (*It != Except && It->GetName().StartsWith(Mount))
			{
				Packages.Add(*It);
			}
		}
		return Packages;
	};
	const auto Unload = [&OwnedPackages](UPackage* Except = nullptr)
	{
		const TArray<UPackage*> Packages = OwnedPackages(Except);
		for (UPackage* Package : Packages)
		{
			Package->SetDirtyFlag(false);
		}
		UPackageTools::FUnloadPackageParams Params(Packages);
		Params.bUnloadDirtyPackages = true;
		Params.bResetTransBuffer = false;
		return UPackageTools::UnloadPackages(Params);
	};
	ON_SCOPE_EXIT
	{
		EditorWorld.Reset();
		Data.Reset();
		Unload();
		FPackageName::UnRegisterMountPoint(Mount, Directory);
		// The exact GUID directory was created above and owns every file underneath it.
		TestTrue(TEXT("removed the private fixture directory"), DreamCityEditorTests::DeleteFixtureDirectory(Directory));
	};
	const auto Save = [this, &OwnedPackages]()
	{
		// Use the editor's ordinary save/delete route, narrowed to the fixture's packages.
		return TestTrue(TEXT("saved only the fixture's dirty packages"), UEditorLoadingAndSavingUtils::SavePackages(OwnedPackages(), true));
	};
	const auto FindCell = [&CityPath](UWorld& World) -> ADreamCityCellActor*
	{
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			if (It->City == CityPath)
			{
				return *It;
			}
		}
		return nullptr;
	};
	FDreamCitySurfaceMesh Surface;
	Surface.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Surface.Indices = { 0, 1, 2 };
	Data->City = TEXT("Persistence");
	Data->Surfaces.Add(Surface);
	Data->MarkPackageDirty();
	UWorld::InitializationValues Values;
	Values.RequiresHitProxies(false).ShouldSimulatePhysics(false).EnableTraceCollision(true)
		.CreateNavigation(false).CreateAISystem(false).AllowAudioPlayback(false).CreatePhysicsScene(true)
		.CreateWorldPartition(true).EnableWorldPartitionStreaming(true);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*MapPath), false,
		ERHIFeatureLevel::Num, &Values, true);
	if (!TestNotNull(TEXT("created a partitioned fixture world"), World))
	{
		return false;
	}
	World->SetFlags(RF_Public | RF_Standalone);
	const FGuid SavedWorldGuid = World->GetOutermost()->GetPersistentGuid();
	EditorWorld = MakeUnique<FScopedEditorWorld>(World, Values);
	FDreamCityBakeOptions Options;
	Options.CellSize = 1000.0;
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		TestEqual(TEXT("created one cell"), Result.Added, 1);
	}
	ADreamCityCellActor* Cell = FindCell(*World);
	if (!TestNotNull(TEXT("the baked cell"), Cell) || !TestNotNull(TEXT("the cell's external package"), Cell->GetExternalPackage()))
	{
		return false;
	}
	const FString MeshPath = Cell->Surfaces->GetStaticMesh()->GetOutermost()->GetName();
	const FString MeshFile = FPackageName::LongPackageNameToFilename(MeshPath, FPackageName::GetAssetPackageExtension());
	FString ActorPackage = Cell->GetExternalPackage()->GetName();
	FString ActorFile = FPackageName::LongPackageNameToFilename(ActorPackage, FPackageName::GetAssetPackageExtension());
	for (AActor* Actor : World->PersistentLevel->Actors)
	{
		if (Actor && Actor->IsPackageExternal())
		{
			Actor->MarkPackageDirty();
		}
	}
	World->MarkPackageDirty();
	if (!Save())
	{
		return false;
	}
	TArray<uint8> MeshBytes;
	TArray<uint8> ActorBytes;
	if (!TestTrue(TEXT("saved the mesh file"), FFileHelper::LoadFileToArray(MeshBytes, *MeshFile))
		|| !TestTrue(TEXT("saved the external actor file"), FFileHelper::LoadFileToArray(ActorBytes, *ActorFile)))
	{
		return false;
	}
	const auto CheckUnchanged = [this, &MeshFile, &ActorFile, &MeshBytes, &ActorBytes]()
	{
		TArray<uint8> Actual;
		TestTrue(TEXT("unsaved bake preserves mesh bytes"), FFileHelper::LoadFileToArray(Actual, *MeshFile) && Actual == MeshBytes);
		TestTrue(TEXT("unsaved bake preserves external actor bytes"), FFileHelper::LoadFileToArray(Actual, *ActorFile) && Actual == ActorBytes);
	};
	const auto RemoveCell = [this, &Data, &Options](UWorld& InWorld)
	{
		Data->Surfaces.Reset();
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(InWorld, *Data, Options, Result);
		TestEqual(TEXT("removed the old cell in memory"), Result.Removed, 1);
	};
	RemoveCell(*World);
	CheckUnchanged();
	UPackage* PendingMesh = FindPackage(nullptr, *MeshPath);
	TestTrue(TEXT("retired mesh is an empty dirty package"), PendingMesh && PendingMesh->IsDirty() && UPackage::IsEmptyPackage(PendingMesh));
	TestTrue(TEXT("the world tracks the dirty removed actor package"), World->PersistentLevel->GetLoadedExternalObjectPackages().Contains(FindPackage(nullptr, *ActorPackage)));
	// Restore without collecting garbage: WriteSurfaces must revive the existing, now-private export.
	Data->Surfaces.Add(Surface);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		TestEqual(TEXT("rebake restores the removed cell"), Result.Added, 1);
	}
	Cell = FindCell(*World);
	if (!TestNotNull(TEXT("restored cell"), Cell) || !TestTrue(TEXT("restored mesh"), Cell->Surfaces->GetStaticMesh() != nullptr))
	{
		return false;
	}
	TestTrue(TEXT("restored mesh is a public standalone asset"), Cell->Surfaces->GetStaticMesh()->HasAllFlags(RF_Public | RF_Standalone));
	const FString PreviousActorFile = ActorFile;
	ActorPackage = Cell->GetExternalPackage()->GetName();
	ActorFile = FPackageName::LongPackageNameToFilename(ActorPackage, FPackageName::GetAssetPackageExtension());
	const FGuid SavedCellGuid = Cell->GetActorGuid();
	if (!Save())
	{
		return false;
	}
	TestFalse(TEXT("saving deletes the retired external actor package"), IFileManager::Get().FileExists(*PreviousActorFile));
	TestTrue(TEXT("saving keeps the restored mesh"), FFileHelper::LoadFileToArray(MeshBytes, *MeshFile));
	TestTrue(TEXT("saving writes the replacement actor"), FFileHelper::LoadFileToArray(ActorBytes, *ActorFile));
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ Mount }, true);
	const FSoftObjectPath MeshObjectPath(MeshPath + TEXT(".SM_Cell_0_0"));
	TestTrue(TEXT("the saved mesh is registered on disk"), Registry.GetAssetByObjectPath(MeshObjectPath, true).IsValid());
	RemoveCell(*World);
	TWeakObjectPtr<UPackage> RetiredMesh(FindPackage(nullptr, *MeshPath));
	Cell = nullptr;
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	TestTrue(TEXT("empty dirty mesh remains available to Save All after GC"), RetiredMesh.IsValid() && RetiredMesh->IsDirty());
	CheckUnchanged();
	// The retired mesh collected, a rebake makes the cell's mesh again, a public asset; removed once more, that mesh is
	// retired too, so a save deletes its file rather than writing it.
	Data->Surfaces.Add(Surface);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		TestEqual(TEXT("a rebake after garbage collection restores the cell"), Result.Added, 1);
	}
	RemoveCell(*World);
	{
		UPackage* Again = FindPackage(nullptr, *MeshPath);
		TestNotNull(TEXT("the mesh made again"), Again);
		TestTrue(TEXT("a mesh made again after garbage collection is dirty"), Again && Again->IsDirty());
		TestTrue(TEXT("a mesh made again after garbage collection is retired again"), Again && UPackage::IsEmptyPackage(Again));
	}
	CheckUnchanged();
	// Discard by closing this world and unloading its dirty packages without saving them.
	EditorWorld.Reset();
	World = nullptr;
	TestTrue(TEXT("unloaded discarded fixture packages"), Unload(Data->GetPackage()));
	CheckUnchanged();
	// Do not rescan here: an early AssetDeleted notification would hide the saved asset in this session.
	TestTrue(TEXT("discard keeps the saved mesh visible to disk-only registry queries"), Registry.GetAssetByObjectPath(MeshObjectPath, true).IsValid());
	EditorWorld = MakeUnique<FScopedEditorWorld>(FStringView(MapPath), Values);
	World = EditorWorld->GetWorld();
	if (!TestNotNull(TEXT("reopened the saved world"), World) || !TestNotNull(TEXT("the reopened world's partition"), World->GetWorldPartition()))
	{
		return false;
	}
	TestEqual(TEXT("reloading keeps the map's mesh ownership GUID"), World->GetOutermost()->GetPersistentGuid(), SavedWorldGuid);
	const FWorldPartitionActorDescInstance* SavedCell = World->GetWorldPartition()->GetActorDescInstance(SavedCellGuid);
	if (!TestNotNull(TEXT("discard restores the saved cell descriptor"), SavedCell))
	{
		return false;
	}
	TestFalse(TEXT("the persisted cell starts unloaded before preview inspection"), SavedCell->IsLoaded());
	FName DescribedCity;
	TestTrue(TEXT("the saved descriptor names the cell's city"), SavedCell->GetProperty(DreamCity::CityActorDescProperty(), &DescribedCity)
		&& DescribedCity.ToString() == CityPath);
	// A loaded actor's package stays in memory until garbage is collected, so its absence shows nothing loaded it.
	const FString SavedCellPackage = SavedCell->GetActorPackage().ToString();
	TestNull(TEXT("the persisted cell's package starts unloaded"), FindPackage(nullptr, *SavedCellPackage));
	FString PreviewError;
	TestTrue(TEXT("preview permits a city absent from the reopened map"), DreamCityEditor::CanPreviewCity(*World, Mount + TEXT("AbsentCity"), PreviewError));
	TestFalse(TEXT("preview rejects cells from the reopened saved map"), DreamCityEditor::CanPreviewCity(*World, CityPath, PreviewError));
	TestNull(TEXT("preview inspection reads descriptors without loading the cell"), FindPackage(nullptr, *SavedCellPackage));
	{
		// A bake of another city leaves this city's cell unloaded too.
		FDreamCityBakeResult Result;
		TStrongObjectPtr<UDreamCityData> Other(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("OtherCity"))), TEXT("OtherCity"), RF_Public | RF_Standalone));
		Other->City = TEXT("OtherCity");
		DreamCityEditor::BakeCells(*World, *Other, Options, Result);
		TestEqual(TEXT("another city's bake loads none of this city's actors"), Result.Loaded.Num(), 0);
		TestNull(TEXT("another city's bake leaves the cell's package unloaded"), FindPackage(nullptr, *SavedCellPackage));
	}
	RemoveCell(*World);
	CheckUnchanged();
	if (!Save())
	{
		return false;
	}
	TestFalse(TEXT("explicit normal save deletes the retired mesh file"), IFileManager::Get().FileExists(*MeshFile));
	TestFalse(TEXT("explicit normal save deletes the retired external actor file"), IFileManager::Get().FileExists(*ActorFile));
	// The commandlet removes cells outside any transaction and saves with SaveAll: nothing holds a removed cell's empty
	// package there, and a garbage collection before the dirty packages are gathered would leave its file on disk.
	Data->Surfaces.Add(Surface);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		TestEqual(TEXT("baked the cell once more"), Result.Added, 1);
	}
	Cell = FindCell(*World);
	if (!TestNotNull(TEXT("the cell baked once more"), Cell) || !Save())
	{
		return false;
	}
	ActorFile = FPackageName::LongPackageNameToFilename(Cell->GetExternalPackage()->GetName(), FPackageName::GetAssetPackageExtension());
	Cell = nullptr;
	TestTrue(TEXT("saved the cell baked once more"), IFileManager::Get().FileExists(*ActorFile));
	EditorWorld.Reset();
	World = nullptr;
	TestTrue(TEXT("unloaded the saved fixture"), Unload(Data->GetPackage()));
	EditorWorld = MakeUnique<FScopedEditorWorld>(FStringView(MapPath), Values);
	World = EditorWorld->GetWorld();
	if (!TestNotNull(TEXT("reopened the world once more"), World))
	{
		return false;
	}
	RemoveCell(*World);
	TestTrue(TEXT("SaveAll saves the fixture"), DreamCityEditor::SaveAll(Mount));
	TestFalse(TEXT("SaveAll deletes the external actor file of a cell removed outside a transaction"), IFileManager::Get().FileExists(*ActorFile));
	TestFalse(TEXT("SaveAll deletes its mesh file"), IFileManager::Get().FileExists(*MeshFile));
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
