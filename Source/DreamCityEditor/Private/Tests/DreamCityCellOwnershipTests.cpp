// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellBake.h"

#include "Algo/AllOf.h"
#include "Async/Async.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "MeshDescription.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCellOwnershipTests
{
	TArray<FVector> Vertices(const UStaticMeshComponent& Component)
	{
		TArray<FVector> Result;
		const UStaticMesh* Mesh = Component.GetStaticMesh();
		const FMeshDescription* Description = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (Description)
		{
			const TVertexAttributesConstRef<FVector3f> Positions = FStaticMeshConstAttributes(*Description).GetVertexPositions();
			for (const FVertexID Vertex : Description->Vertices().GetElementIDs())
			{
				Result.Add(Component.GetComponentTransform().TransformPosition(FVector(Positions[Vertex])));
			}
		}
		return Result;
	}

	template <typename T>
	T* FindActor(UWorld& World)
	{
		TActorIterator<T> It(&World);
		return It ? *It : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellOwnershipTest, "DreamCity.Editor.Cells.MapsOwnTheirMeshesAndPreserveSharedLegacyAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellOwnershipTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCellOwnershipTests;
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityOwnership_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellOwnership") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
	const auto CreateWorld = [](const FName Name, UPackage* Package)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, Name, Package);
		// All these worlds are live at once. Give each a context without replacing the editor's current world.
		GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
		return World;
	};
	UWorld* WorldA = CreateWorld(TEXT("MapA"), CreatePackage(*(Mount + TEXT("MapA"))));
	UWorld* WorldB = CreateWorld(TEXT("MapB"), CreatePackage(*(Mount + TEXT("MapB"))));
	UWorld* MigrationWorld = nullptr;
	UWorld* UnsavedWorld = nullptr;
	UWorld* DeepWorld = nullptr;
	ON_SCOPE_EXIT
	{
		for (UWorld* World : { DeepWorld, UnsavedWorld, MigrationWorld, WorldB, WorldA })
		{
			if (World)
			{
				World->DestroyWorld(false);
				GEngine->DestroyWorldContext(World);
				World->GetOutermost()->SetDirtyFlag(false);
			}
		}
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
	const auto SaveMesh = [this](UStaticMesh& Mesh)
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString File = FPackageName::LongPackageNameToFilename(Mesh.GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
		TestTrue(TEXT("saved a fixture mesh"), UPackage::SavePackage(Mesh.GetOutermost(), &Mesh, *File, Args));
		return File;
	};
	FDreamCitySurfaceMesh Surface;
	Surface.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Surface.Indices = { 0, 1, 2 };
	Data->City = TEXT("SharedCity");
	Data->Surfaces.Add(Surface);
	FDreamCityDetachedLot& Detached = Data->Detached.AddDefaulted_GetRef();
	Detached.Lot = FDreamCityId(EDreamCityIdKind::Lot, 1);
	Detached.Surfaces.Add(Surface);
	FDreamCityBakeOptions OptionsA;
	OptionsA.CellSize = 1000.0;
	FDreamCityBakeOptions OptionsB;
	OptionsB.CellSize = 2000.0;
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*WorldA, *Data, OptionsA, Result);
	}
	ADreamCityCellActor* CellA = FindActor<ADreamCityCellActor>(*WorldA);
	ADreamCityLotActor* LotA = FindActor<ADreamCityLotActor>(*WorldA);
	if (!TestNotNull(TEXT("first map's cell"), CellA) || !TestNotNull(TEXT("first map's detached lot"), LotA))
	{
		return false;
	}
	UStaticMesh* MeshA = CellA->Surfaces->GetStaticMesh();
	const auto IsMeshRoot = [&Mount](const UStaticMesh* Mesh, const FString& MapName, const FString& Leaf)
	{
		// <city>_Worlds/<map>_<16 hex digits>/<leaf>
		const FString Prefix = Mount + TEXT("City_Worlds/") + MapName + TEXT("_");
		const FString Path = Mesh ? Mesh->GetOutermost()->GetName() : FString();
		if (!Path.StartsWith(Prefix) || !Path.EndsWith(Leaf) || Path.Len() != Prefix.Len() + 16 + Leaf.Len())
		{
			return false;
		}
		const FString Hash = Path.Mid(Prefix.Len(), 16);
		return Algo::AllOf(Hash, [](const TCHAR Char) { return FChar::IsHexDigit(Char); });
	};
	TestTrue(TEXT("the map's meshes live under its short name and a hash"), IsMeshRoot(MeshA, TEXT("MapA"), TEXT("/Cells/SM_Cell_0_0")));
	TestTrue(TEXT("its detached lot's too"), IsMeshRoot(LotA->Surfaces->GetStaticMesh(), TEXT("MapA"), TEXT("/Lots/SM_Lot_") + Detached.Lot.ToString().Replace(TEXT(":"), TEXT("_"))));
	const TArray<FVector> Original = Vertices(*CellA->Surfaces);
	TestEqual(TEXT("the surface has three world-space vertices"), Original.Num(), 3);
	const FString FileA = SaveMesh(*MeshA);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*WorldB, *Data, OptionsB, Result);
	}
	ADreamCityCellActor* CellB = FindActor<ADreamCityCellActor>(*WorldB);
	ADreamCityLotActor* LotB = FindActor<ADreamCityLotActor>(*WorldB);
	if (!TestNotNull(TEXT("second map's cell"), CellB) || !TestNotNull(TEXT("second map's detached lot"), LotB))
	{
		return false;
	}
	UStaticMesh* MeshB = CellB->Surfaces->GetStaticMesh();
	TestTrue(TEXT("different cell origins have different mesh assets"), MeshA != MeshB);
	TestTrue(TEXT("detached meshes also belong to their map"), LotA->Surfaces->GetStaticMesh() != LotB->Surfaces->GetStaticMesh());
	TestEqual(TEXT("baking the second map leaves the first map's vertices unchanged"), Vertices(*CellA->Surfaces), Original);
	TestEqual(TEXT("the second map uses its own local origin to draw the same world vertices"), Vertices(*CellB->Surfaces), Original);
	const FString FileB = SaveMesh(*MeshB);
	TArray<uint8> BytesB;
	TestTrue(TEXT("read the second map's saved mesh"), FFileHelper::LoadFileToArray(BytesB, *FileB));
	Data->Surfaces.Reset();
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*WorldA, *Data, OptionsA, Result);
		TestEqual(TEXT("only the first map's cell was removed"), Result.Removed, 1);
	}
	TestTrue(TEXT("the second map's mesh remains public"), MeshB->IsAsset());
	TestEqual(TEXT("removing the first map's cell preserves the second map's surface"), Vertices(*CellB->Surfaces), Original);
	// Read a moment as it is saved -- as what watches the disk reads a file just written -- Windows lets none delete it: the
	// file deleted all the same, once let go of.
	TUniquePtr<FArchive> Reading(IFileManager::Get().CreateFileReader(*FileA));
	TestNotNull(TEXT("the first map's mesh file read as it is saved"), Reading.Get());
	TFuture<void> LetGo = Async(EAsyncExecution::Thread, [Held = MoveTemp(Reading)]() mutable
	{
		FPlatformProcess::Sleep(0.3f);
		Held.Reset();
	});
	TestTrue(TEXT("saved the first map's retired mesh package"), UEditorLoadingAndSavingUtils::SavePackages({ MeshA->GetOutermost() }, true));
	LetGo.Wait();
	TestFalse(TEXT("saving removed only the first map's mesh file"), IFileManager::Get().FileExists(*FileA));
	TArray<uint8> Actual;
	TestTrue(TEXT("the second map's file is unchanged"), FFileHelper::LoadFileToArray(Actual, *FileB) && Actual == BytesB);

	// Two maps made by an older version can still share one <city>_Cells mesh. Migrate one without overwriting or
	// retiring that shared export, even when the other map is absent from the current bake. Use a fresh map namespace
	// for this independent case: the removal above is checked with FileExists, without loading its deleted package.
	MigrationWorld = CreateWorld(TEXT("Migration"), CreatePackage(*(Mount + TEXT("Migration"))));
	const FString LegacyPath = Data->GetOutermost()->GetName() + TEXT("_Cells/SM_Cell_0_0");
	UStaticMesh* Legacy = DuplicateObject<UStaticMesh>(MeshB, CreatePackage(*LegacyPath), TEXT("SM_Cell_0_0"));
	Legacy->SetFlags(RF_Public | RF_Standalone);
	const FString LegacyFile = SaveMesh(*Legacy);
	TArray<uint8> LegacyBytes;
	TestTrue(TEXT("read the legacy shared mesh"), FFileHelper::LoadFileToArray(LegacyBytes, *LegacyFile));
	CellB->Surfaces->SetStaticMesh(Legacy);
	const auto LegacyCell = [&]()
	{
		ADreamCityCellActor* Cell = MigrationWorld->SpawnActor<ADreamCityCellActor>(FVector(1000, 1000, 0), FRotator::ZeroRotator);
		Cell->City = Data->GetOutermost()->GetName();
		Cell->Surfaces->SetStaticMesh(Legacy);
		return Cell;
	};
	CellA = LegacyCell();
	Data->Surfaces.Add(Surface);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*MigrationWorld, *Data, OptionsA, Result);
	}
	TestTrue(TEXT("rebaking migrates a map off the legacy mesh"), CellA->Surfaces->GetStaticMesh() != Legacy);
	TestEqual(TEXT("migration leaves the other map's legacy mesh unchanged"), Vertices(*CellB->Surfaces), Original);
	TestTrue(TEXT("migration preserves legacy file bytes"), FFileHelper::LoadFileToArray(Actual, *LegacyFile) && Actual == LegacyBytes);
	// Removing a legacy cell directly must not clear the shared asset's export flags either.
	CellA->Surfaces->SetStaticMesh(Legacy);
	Data->Surfaces.Reset();
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*MigrationWorld, *Data, OptionsA, Result);
	}
	TestTrue(TEXT("legacy retirement cannot privatize another map's mesh"), Legacy->HasAllFlags(RF_Public | RF_Standalone));
	TestFalse(TEXT("legacy retirement does not dirty the shared package"), Legacy->GetOutermost()->IsDirty());
	TestEqual(TEXT("the remaining map still draws the original legacy surface"), Vertices(*CellB->Surfaces), Original);

	UPackage* UnsavedPackage = CreatePackage(*(TEXT("/Temp/DreamCityOwnership_") + Token));
	TestTrue(TEXT("an unsaved map already has a persistent package GUID"), UnsavedPackage->GetPersistentGuid().IsValid());
	UnsavedWorld = CreateWorld(TEXT("Untitled"), UnsavedPackage);
	Data->Surfaces.Add(Surface);
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*UnsavedWorld, *Data, OptionsA, Result);
	}
	ADreamCityCellActor* UnsavedCell = FindActor<ADreamCityCellActor>(*UnsavedWorld);
	if (!TestNotNull(TEXT("an unsaved map can bake a cell"), UnsavedCell))
	{
		return false;
	}
	UStaticMesh* FirstUnsavedMesh = UnsavedCell->Surfaces->GetStaticMesh();
	TestTrue(TEXT("unsaved-map meshes use the city's persistent mount"), FirstUnsavedMesh->GetOutermost()->GetName().StartsWith(Mount));
	const FString UnsavedFile = SaveMesh(*FirstUnsavedMesh);
	TestTrue(TEXT("the unsaved map's mesh is persistable"), IFileManager::Get().FileExists(*UnsavedFile));
	// Simulate a different new package reusing the same /Temp name. The package GUID is the part that differs after
	// closing an untitled map; changing it here tests that namespace without depending on editor map teardown.
	UnsavedPackage->SetPersistentGuid(FGuid::NewGuid());
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*UnsavedWorld, *Data, OptionsB, Result);
	}
	TestTrue(TEXT("another untitled package cannot reuse the first map's mesh"), UnsavedCell->Surfaces->GetStaticMesh() != FirstUnsavedMesh);
	TestTrue(TEXT("reusing an untitled name preserves the previous mesh"), FirstUnsavedMesh->IsAsset() && IFileManager::Get().FileExists(*UnsavedFile));

	// However deep a map lies, the directory its meshes go to keeps only its short name, cut short, and the hash.
	const FString DeepName = TEXT("ANightVariantOfTheHarbourDistrictWithItsLongDescriptiveName");
	DeepWorld = CreateWorld(*DeepName, CreatePackage(*(Mount + TEXT("Regions/Coast/Harbour/Districts/Variants/Night/") + DeepName)));
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*DeepWorld, *Data, OptionsA, Result);
	}
	ADreamCityCellActor* DeepCell = FindActor<ADreamCityCellActor>(*DeepWorld);
	if (TestNotNull(TEXT("a deep map bakes a cell"), DeepCell))
	{
		TestTrue(TEXT("a deep map's mesh path is bounded"), IsMeshRoot(DeepCell->Surfaces->GetStaticMesh(), DeepName.Left(32), TEXT("/Cells/SM_Cell_0_0")));
	}
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
