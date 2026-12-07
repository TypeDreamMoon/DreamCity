// Copyright DreamMoon. All Rights Reserved.

// A city's cells stay out of HLODs unless a bake names a layer for them: the grid's default layer would copy every piece's
// instance into its HLOD. Baking again with or without a layer changes the cells that are otherwise as they were.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"

#include "Engine/Engine.h"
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
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#include "WorldPartition/HLOD/HLODLayer.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellHLODTest, "DreamCity.Editor.Cells.StayOutOfHLODsUnlessALayerIsNamedForThem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellHLODTest::RunTest(const FString& Parameters)
{
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityHLOD_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellHLOD") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
	TStrongObjectPtr<UHLODLayer> Layer(NewObject<UHLODLayer>(CreatePackage(*(Mount + TEXT("Layer"))), TEXT("Layer"), RF_Public | RF_Standalone));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*(Mount + TEXT("Map"))));
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		World->GetOutermost()->SetDirtyFlag(false);
		Data.Reset();
		Layer.Reset();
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

	// One cell of 10 m with a triangle of ground and a box.
	Data->City = TEXT("HLOD");
	FDreamCitySurfaceMesh& Ground = Data->Surfaces.AddDefaulted_GetRef();
	Ground.Kind = EDreamCitySurfaceKind::Ground;
	Ground.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Ground.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
	Ground.Indices = { 0, 1, 2 };
	FDreamCityInstanceGroup& Boxes = Data->Instances.AddDefaulted_GetRef();
	Boxes.Transforms = { FTransform(FVector(300, 600, 0)) };
	Boxes.Instances = { FDreamCityId(EDreamCityIdKind::Instance, 1) };
	Boxes.Lots = { FDreamCityId(EDreamCityIdKind::Lot, 1) };
	FDreamCityBakeOptions Options;
	Options.CellSize = 1000.0;
	const auto Bake = [&World, &Data, &Options]()
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		return Result;
	};
	const auto Cell = [&World]() -> ADreamCityCellActor*
	{
		for (TActorIterator<ADreamCityCellActor> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	};

	// Baked with no layer named: out of HLODs.
	Bake();
	ADreamCityCellActor* Actor = Cell();
	if (!TestNotNull(TEXT("the cell"), Actor))
	{
		return false;
	}
	TestFalse(TEXT("a cell baked with no layer is not included in HLODs"), static_cast<bool>(Actor->bEnableAutoLODGeneration));
	TestFalse(TEXT("so the HLOD builder leaves it out"), Actor->IsHLODRelevant());
	TestNull(TEXT("and it names no layer"), Actor->GetHLODLayer());

	// A layer named: the cell goes into that layer, though nothing else of it changed.
	Options.HLODLayer = Layer.Get();
	const FDreamCityBakeResult Named = Bake();
	TestEqual(TEXT("naming a layer bakes the cell again"), Named.Unchanged, 0);
	TestTrue(TEXT("a cell baked with a layer named is included in HLODs"), static_cast<bool>(Actor->bEnableAutoLODGeneration));
	TestTrue(TEXT("in that layer"), Actor->GetHLODLayer() == Layer.Get());

	// No layer again: out again, though nothing else of it changed.
	Options.HLODLayer = nullptr;
	const FDreamCityBakeResult Unnamed = Bake();
	TestEqual(TEXT("leaving the layer out bakes the cell again"), Unnamed.Unchanged, 0);
	TestFalse(TEXT("and it is out of HLODs again"), static_cast<bool>(Actor->bEnableAutoLODGeneration));

	// The same again: left alone.
	TestEqual(TEXT("baked the same again, the cell is left alone"), Bake().Unchanged, 1);
	return true;
}

#endif
