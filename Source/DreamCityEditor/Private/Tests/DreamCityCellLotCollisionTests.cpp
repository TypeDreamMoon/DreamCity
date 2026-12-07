// Copyright DreamMoon. All Rights Reserved.

// A baked cell's lots' collision (Runtime.md, A lot's collision): the pieces of a lot that stand still merged into bodies of the
// lot's own, and what the streets place into its stretch of road's, their instanced meshes colliding with nothing; a piece
// whose slot says so with a body of its own; each piece found again by a hit on its lot's body; and a cell baked again as it
// was left alone, or for its pieces colliding otherwise now.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "DreamCityLotCollision.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCellLotCollisionTests
{
	const FDreamCityCellPieces* GroupOf(const TArray<FDreamCityCellPieces>& Groups, const FDreamCityId& Piece)
	{
		return Groups.FindByPredicate([&Piece](const FDreamCityCellPieces& Each) { return Each.Instances.Contains(Piece); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellLotCollisionTest, "DreamCity.Collision.Cells.ALotsStillPiecesAreBakedIntoBodiesOfTheLotsOwn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellLotCollisionTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCellLotCollisionTests;
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityLotCollision_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/LotCollision") / Token) + TEXT("/");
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

	// One cell of 100 m. A wall of three panels, the engine's cube made 4 m by 20 cm by 4 m, on lot 1; a box on lot 1 whose
	// slot says it has its own; and a post the streets placed.
	Data->City = TEXT("LotCollision");
	const FVector Panel(4.0, 0.2, 4.0);
	FDreamCityInstanceGroup& Wall = Data->Instances.AddDefaulted_GetRef();
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Wall.Transforms.Add(FTransform(FQuat::Identity, FVector(1000.0 + 400.0 * Index, 1000.0, 200.0), Panel));
		Wall.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 1 + Index));
		Wall.Lots.Add(FDreamCityId(EDreamCityIdKind::Lot, 1));
	}
	FDreamCityInstanceGroup& Own = Data->Instances.AddDefaulted_GetRef();
	Own.Collision = EDreamCityCollision::Own;
	Own.Transforms.Add(FTransform(FVector(1000.0, 2000.0, 50.0)));
	Own.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 10));
	Own.Lots.Add(FDreamCityId(EDreamCityIdKind::Lot, 1));
	FDreamCityInstanceGroup& Post = Data->StreetPieces.AddDefaulted_GetRef();
	Post.Transforms.Add(FTransform(FVector(1000.0, 500.0, 50.0)));
	Post.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 20));
	Post.Lots.Add(FDreamCityId(EDreamCityIdKind::Edge, 1));
	FDreamCityBakeOptions Options;
	Options.CellSize = 10000.0;
	const auto Bake = [&World, &Data, &Options]()
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
		return Result;
	};
	const FDreamCityBakeResult First = Bake();
	ADreamCityCellActor* Cell = nullptr;
	for (TActorIterator<ADreamCityCellActor> It(World); It; ++It)
	{
		Cell = *It;
	}
	if (!TestNotNull(TEXT("the cell"), Cell))
	{
		return false;
	}
	TestEqual(TEXT("a body of lot 1's and one of the post's stretch of road"), First.LotBodies, 2);
	const FDreamCityCellPieces* Walls = GroupOf(Cell->Pieces, FDreamCityId(EDreamCityIdKind::Instance, 1));
	const FDreamCityCellPieces* Owned = GroupOf(Cell->Pieces, FDreamCityId(EDreamCityIdKind::Instance, 10));
	const FDreamCityCellPieces* Posts = GroupOf(Cell->StreetPieces, FDreamCityId(EDreamCityIdKind::Instance, 20));
	if (!TestNotNull(TEXT("the wall"), Walls) || !TestNotNull(TEXT("the box"), Owned) || !TestNotNull(TEXT("the post"), Posts))
	{
		return false;
	}
	TestTrue(TEXT("the wall merged, drawn colliding with nothing"), Walls->Collision == EDreamCityCollision::Merged
		&& Walls->Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestTrue(TEXT("the box its own, as its slot says"), Owned->Collision == EDreamCityCollision::Own && Owned->Component->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	TestTrue(TEXT("the post merged into its stretch of road's, colliding with nothing"), Posts->Collision == EDreamCityCollision::Merged
		&& Posts->Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	if (TestEqual(TEXT("a component a body"), Cell->LotCollision.Num(), 2) && TestNotNull(TEXT("there"), Cell->LotCollision[0].Get())
		&& TestNotNull(TEXT("and there"), Cell->LotCollision[1].Get()))
	{
		const UDreamCityLotCollisionComponent& Lot = *Cell->LotCollision[0];
		TestTrue(TEXT("of the city"), Lot.City == FName(*Data->GetOutermost()->GetName()));
		TestTrue(TEXT("its body one box, the three panels made one"), Lot.Body && Lot.Body->AggGeom.BoxElems.Num() == 1 && Lot.Body->AggGeom.GetElementCount() == 1);
		TestEqual(TEXT("standing for all three"), Lot.Table.Pieces.Num(), 3);
		TestTrue(TEXT("nothing of it to cook"), Lot.Body && Lot.Body->bNeverNeedsCookedCollisionData);
		// The navigation is made of the lot's body, not of the panels again.
		TestTrue(TEXT("the lot's body is part of the navigation"), Lot.IsNavigationRelevant());
		TestFalse(TEXT("the panels' instanced mesh, colliding with nothing, is not"), Walls->Component->IsNavigationRelevant());
		TestTrue(TEXT("on the cell, under its root"), Lot.GetOwner() == Cell && Lot.GetAttachParent() == Cell->GetRootComponent());
		// A hit on the third panel's face, as the engine would tell it.
		FHitResult Hit;
		Hit.Component = const_cast<UDreamCityLotCollisionComponent*>(&Lot);
		Hit.ElementIndex = 0;
		Hit.ImpactPoint = FVector(1850.0, 990.0, 250.0);
		TestTrue(TEXT("found again by a hit on it"), DreamCity::Collision::PieceOf(Hit) == FDreamCityId(EDreamCityIdKind::Instance, 3));
	}

	const FDreamCityBakeResult Same = Bake();
	TestEqual(TEXT("baked again as it was, left alone"), Same.Unchanged, 1);

	// The wall's slot says it has its own: no body of the lot's left, the wall colliding as it did.
	Data->Instances[0].Collision = EDreamCityCollision::Own;
	const FDreamCityBakeResult Again = Bake();
	TestEqual(TEXT("baked again for its pieces colliding otherwise"), Again.Unchanged, 0);
	TestTrue(TEXT("the road's body alone left"), Cell->LotCollision.Num() == 1 && Cell->LotCollision[0] && Cell->LotCollision[0]->Table.Lot == FDreamCityId(EDreamCityIdKind::Edge, 1));
	Walls = GroupOf(Cell->Pieces, FDreamCityId(EDreamCityIdKind::Instance, 1));
	TestTrue(TEXT("the wall its own"), Walls && Walls->Collision == EDreamCityCollision::Own && Walls->Component->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	return true;
}

#endif
