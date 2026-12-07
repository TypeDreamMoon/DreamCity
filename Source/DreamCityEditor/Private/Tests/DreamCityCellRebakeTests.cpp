// Copyright DreamMoon. All Rights Reserved.

// Baking a city again leaves alone what is as it was: a cell whose surfaces and pieces are the same is not touched, its
// mesh not built again and its pieces not laid again; a cell where something changed is baked again, and only what
// changed of it.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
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
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCellRebakeTests
{
	/** A flat triangle of ground at X, cm. */
	FDreamCitySurfaceMesh Ground(const float X)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = EDreamCitySurfaceKind::Ground;
		Surface.Positions = { FVector3f(X + 100, 100, 0), FVector3f(X + 400, 100, 0), FVector3f(X + 100, 400, 0) };
		Surface.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
		Surface.Indices = { 0, 1, 2 };
		return Surface;
	}

	ADreamCityCellActor* CellAt(UWorld& World, const FIntPoint& At)
	{
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			if (It->Cell == At)
			{
				return *It;
			}
		}
		return nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellRebakeTest, "DreamCity.Editor.Cells.BakingAgainLeavesTheCellsThatDidNotChangeAlone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellRebakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCellRebakeTests;
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityRebake_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellRebake") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*(Mount + TEXT("Map"))));
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		World->GetOutermost()->SetDirtyFlag(false);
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

	// Two cells of 10 m: ground and two boxes in the first, ground and a box in the second.
	Data->City = TEXT("Rebake");
	Data->Surfaces = { Ground(0.0f), Ground(1000.0f) };
	FDreamCityInstanceGroup& Boxes = Data->Instances.AddDefaulted_GetRef();
	Boxes.Transforms = { FTransform(FVector(300, 600, 0)), FTransform(FVector(600, 600, 0)), FTransform(FVector(1500, 600, 0)) };
	Boxes.Instances = { FDreamCityId(EDreamCityIdKind::Instance, 1), FDreamCityId(EDreamCityIdKind::Instance, 2), FDreamCityId(EDreamCityIdKind::Instance, 3) };
	Boxes.Lots = { FDreamCityId(EDreamCityIdKind::Lot, 1), FDreamCityId(EDreamCityIdKind::Lot, 1), FDreamCityId(EDreamCityIdKind::Lot, 2) };
	FDreamCityBakeOptions Options;
	Options.CellSize = 1000.0;
	const auto Bake = [this, &World, &Data, &Options]()
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		return Result;
	};
	const FDreamCityBakeResult First = Bake();
	TestEqual(TEXT("two cells, both new"), First.Added, 2);
	ADreamCityCellActor* Left = CellAt(*World, FIntPoint(0, 0));
	ADreamCityCellActor* Right = CellAt(*World, FIntPoint(1, 0));
	if (!TestNotNull(TEXT("the first cell"), Left) || !TestNotNull(TEXT("the second cell"), Right)
		|| !TestTrue(TEXT("both have a mesh and their boxes"), Left->Surfaces->GetStaticMesh() && Right->Surfaces->GetStaticMesh()
			&& Left->Pieces.Num() == 1 && Right->Pieces.Num() == 1))
	{
		return false;
	}
	const UStaticMesh* LeftMesh = Left->Surfaces->GetStaticMesh();
	const UInstancedStaticMeshComponent* LeftBoxes = Left->Pieces[0].Component;
	const UInstancedStaticMeshComponent* RightBoxes = Right->Pieces[0].Component;
	// As if saved: nothing to save now.
	for (TObjectIterator<UPackage> It; It; ++It)
	{
		if (It->GetName().StartsWith(Mount))
		{
			It->SetDirtyFlag(false);
		}
	}
	const auto Dirty = [&Mount]()
	{
		int32 Count = 0;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			Count += It->GetName().StartsWith(Mount) && It->IsDirty() ? 1 : 0;
		}
		return Count;
	};
	// The same city again: both cells are left alone, and nothing is left to save.
	const FDreamCityBakeResult Same = Bake();
	TestEqual(TEXT("baked the same again, both cells unchanged"), Same.Unchanged, 2);
	TestEqual(TEXT("and none new"), Same.Added, 0);
	TestEqual(TEXT("nothing to save"), Dirty(), 0);
	TestTrue(TEXT("the same mesh and boxes"), Left->Surfaces->GetStaticMesh() == LeftMesh && Left->Pieces[0].Component == LeftBoxes
		&& Right->Pieces[0].Component == RightBoxes);

	// A box of the second cell moves: the second cell is baked again, only its boxes, and the first is left alone.
	Data->Instances[0].Transforms[2] = FTransform(FVector(1700, 600, 0));
	const UStaticMesh* RightMesh = Right->Surfaces->GetStaticMesh();
	const FDreamCityBakeResult Moved = Bake();
	TestEqual(TEXT("a box moved, one cell unchanged"), Moved.Unchanged, 1);
	TestTrue(TEXT("the first cell is not touched"), !LeftMesh->GetPackage()->IsDirty() && Left->Pieces[0].Component == LeftBoxes);
	TestTrue(TEXT("the second cell's box is where it went"), Right->Pieces.Num() == 1 && Right->Pieces[0].Component
		&& Right->Pieces[0].Component->GetInstanceCount() == 1 && Right->Pieces[0].Baked[0].GetLocation().Equals(FVector(1700, 600, 0)));
	TestFalse(TEXT("and its ground mesh is not built again"), RightMesh->GetPackage()->IsDirty());

	// The second cell's ground changes: its mesh is built again, its boxes left as they are.
	Data->Surfaces[1] = Ground(1200.0f);
	const UInstancedStaticMeshComponent* RightBoxesNow = Right->Pieces[0].Component;
	const FDreamCityBakeResult Reground = Bake();
	TestEqual(TEXT("the ground changed, one cell unchanged"), Reground.Unchanged, 1);
	TestTrue(TEXT("the second cell's mesh is built again"), RightMesh->GetPackage()->IsDirty());
	TestTrue(TEXT("and its boxes are the ones it had"), Right->Pieces[0].Component == RightBoxesNow);
	TestTrue(TEXT("and the first cell is still not touched"), !LeftMesh->GetPackage()->IsDirty() && Left->Pieces[0].Component == LeftBoxes);

	// The city asks for its cells' distance fields at half: every cell is built again, its distance field coarser than a mesh's
	// and finer than none; then for none.
	const auto Fineness = [Left]() { return Left->Surfaces->GetStaticMesh()->GetSourceModel(0).BuildSettings.DistanceFieldResolutionScale; };
	TestEqual(TEXT("a distance field as any mesh's"), Fineness(), 1.0f);
	Data->DistanceFields = EDreamCityDistanceFields::Half;
	const FDreamCityBakeResult Halved = Bake();
	TestEqual(TEXT("half as fine, no cell left as it was"), Halved.Unchanged, 0);
	TestTrue(FString::Printf(TEXT("built coarser (%.3f)"), Fineness()), Fineness() > 0.0f && Fineness() < 1.0f);
	Data->DistanceFields = EDreamCityDistanceFields::Off;
	Bake();
	TestEqual(TEXT("and none at all"), Fineness(), 0.0f);
	return true;
}

#endif
