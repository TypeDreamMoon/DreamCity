// Copyright DreamMoon. All Rights Reserved.

// A lot's merged collision in a world being played (Runtime.md, A lot's collision): a hit on it tells its piece by the shape it
// hit and where; a piece hidden alone in it is no longer there to hit, and there again as it is put back; one merged into a
// box of several cannot be put off alone, and stays.

#include "Components/SceneComponent.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityLotCollision.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCollisionPieceTests
{
	FHitResult Across(const UWorld& World, const FVector& Where)
	{
		FHitResult Hit;
		World.LineTraceSingleByChannel(Hit, Where - FVector(0.0, 500.0, 0.0), Where + FVector(0.0, 500.0, 0.0), ECC_WorldStatic);
		return Hit;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionPieceTest, "DreamCity.Collision.Pieces.APieceHiddenAloneInItsLotsBodyIsNotThereToHit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionPieceTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityCollisionPieceTests;
	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(CreatePackage(TEXT("/Temp/DreamCityCollisionPieces/City")), TEXT("City"), RF_Transient));

	// Two wall panels side by side, one box; and a window standing out of the wall beside them, a box of its own.
	FKAggregateGeom Panel;
	FKBoxElem Wall(400.0f, 20.0f, 400.0f);
	Wall.Center = FVector(0.0, 0.0, 200.0);
	Panel.BoxElems.Add(Wall);
	const FDreamCityMeshShapes Walls = DreamCity::Collision::ShapesOf(Panel, false, nullptr);
	TArray<FTransform> WallsAt = { FTransform(FVector(0.0)), FTransform(FVector(400.0, 0.0, 0.0)) };
	TArray<FDreamCityId> WallPieces = { FDreamCityId(EDreamCityIdKind::Instance, 1), FDreamCityId(EDreamCityIdKind::Instance, 2) };
	const FDreamCityId Lot(EDreamCityIdKind::Lot, 1);
	TArray<FDreamCityId> WallLots = { Lot, Lot };
	FKAggregateGeom Pane;
	FKBoxElem Glass(200.0f, 10.0f, 200.0f);
	Glass.Center = FVector(0.0, 0.0, 100.0);
	Pane.BoxElems.Add(Glass);
	const FDreamCityMeshShapes Windows = DreamCity::Collision::ShapesOf(Pane, false, nullptr);
	TArray<FTransform> WindowAt = { FTransform(FVector(1000.0, 0.0, 0.0)) };
	TArray<FDreamCityId> WindowPiece = { FDreamCityId(EDreamCityIdKind::Instance, 3) };
	TArray<FDreamCityId> WindowLot = { Lot };
	const FDreamCityMergeGroup Groups[] = { { &Walls, WallsAt, WallPieces, WallLots }, { &Windows, WindowAt, WindowPiece, WindowLot } };
	const TArray<FDreamCityLotBody> Bodies = DreamCity::Collision::MergeLots(Groups, FTransform::Identity);
	if (!TestEqual(TEXT("one body"), Bodies.Num(), 1) || !TestEqual(TEXT("of the wall's box and the window's"), Bodies[0].Shapes.BoxElems.Num(), 2))
	{
		return false;
	}

	DreamCityTests::FPhysicsWorld World;
	AActor* Cell = World.Get().SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Cell, TEXT("Root"));
	Cell->SetRootComponent(Root);
	Root->RegisterComponent();
	TArray<TObjectPtr<UDreamCityLotCollisionComponent>> Collision;
	DreamCity::Collision::SetLotCollision(*Cell, Root, Collision, Bodies, City->GetOutermost()->GetFName());
	World.Tick(0.02f);

	const FDreamCityId Window = WindowPiece[0];
	const FHitResult OnWall = Across(World.Get(), FVector(450.0, 0.0, 100.0));
	TestTrue(TEXT("the wall hit, the second panel"), OnWall.bBlockingHit && DreamCity::Collision::PieceOf(OnWall) == WallPieces[1]);
	const FHitResult OnWindow = Across(World.Get(), FVector(1000.0, 0.0, 100.0));
	TestTrue(TEXT("the window hit, as itself"), OnWindow.bBlockingHit && DreamCity::Collision::PieceOf(OnWindow) == Window);

	// Put off as the interaction would, with no hook of its own: the window's shape is its alone.
	TestTrue(TEXT("the window put off alone"), DreamCity::Drawn::SetPieceCollision(*City, Window, false));
	World.Tick(0.02f);
	TestFalse(TEXT("nothing there to hit"), Across(World.Get(), FVector(1000.0, 0.0, 100.0)).bBlockingHit);
	TestTrue(TEXT("the window put back"), DreamCity::Drawn::SetPieceCollision(*City, Window, true));
	World.Tick(0.02f);
	TestTrue(TEXT("there again"), Across(World.Get(), FVector(1000.0, 0.0, 100.0)).bBlockingHit);

	// A panel is in a box of two: it cannot be put off alone, and the wall stays.
	TestFalse(TEXT("a panel of a merged box cannot be put off alone"), DreamCity::Drawn::SetPieceCollision(*City, WallPieces[0], false));
	World.Tick(0.02f);
	TestTrue(TEXT("the wall there still"), Across(World.Get(), FVector(0.0, 0.0, 100.0)).bBlockingHit);
	TestFalse(TEXT("a piece of no lot's body is not found"), DreamCity::Drawn::SetPieceCollision(*City, FDreamCityId(EDreamCityIdKind::Instance, 99), false));

	// The same two panels kept apart (Collision = Apart), shop fronts a room opens, a lot further on: a box each, one put off alone,
	// its neighbour there still.
	TArray<FTransform> FrontsAt = { FTransform(FVector(0.0, 3000.0, 0.0)), FTransform(FVector(400.0, 3000.0, 0.0)) };
	TArray<FDreamCityId> FrontPieces = { FDreamCityId(EDreamCityIdKind::Instance, 11), FDreamCityId(EDreamCityIdKind::Instance, 12) };
	const FDreamCityId Other(EDreamCityIdKind::Lot, 2);
	TArray<FDreamCityId> FrontLots = { Other, Other };
	const FDreamCityMergeGroup Fronts[] = { { &Walls, FrontsAt, FrontPieces, FrontLots, /*bApart=*/true } };
	TArray<TObjectPtr<UDreamCityLotCollisionComponent>> Kept;
	DreamCity::Collision::SetLotCollision(*Cell, Root, Kept, DreamCity::Collision::MergeLots(Fronts, FTransform::Identity), City->GetOutermost()->GetFName());
	World.Tick(0.02f);
	TestTrue(TEXT("a front kept apart put off alone"), DreamCity::Drawn::SetPieceCollision(*City, FrontPieces[0], false));
	World.Tick(0.02f);
	TestFalse(TEXT("nothing there to hit where it stood"), Across(World.Get(), FVector(0.0, 3000.0, 100.0)).bBlockingHit);
	TestTrue(TEXT("its neighbour there still"), Across(World.Get(), FVector(400.0, 3000.0, 100.0)).bBlockingHit);
	TestTrue(TEXT("put back"), DreamCity::Drawn::SetPieceCollision(*City, FrontPieces[0], true));
	World.Tick(0.02f);
	TestTrue(TEXT("there again"), Across(World.Get(), FVector(0.0, 3000.0, 100.0)).bBlockingHit);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
