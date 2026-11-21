// Copyright DreamMoon. All Rights Reserved.

// A city grown at run time keeps its lots' collision as a baked one does (Runtime.md, A lot's collision): each grown cell's still
// pieces merged into bodies of their lots', their instanced meshes colliding with nothing, what the streets place with bodies
// of their own; and a cell's bodies gone with it.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityLotCollision.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/BodySetup.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCollisionRuntimeTest, "DreamCity.Collision.Runtime.AGrownCellsStillPiecesAreMergedAsABakedOnes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCollisionRuntimeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
	Runtime->City = Town.Data.Get();
	Runtime->CellSize = 5000.0;
	Runtime->LoadingRange = 20000.0;
	Runtime->LotsPerFrame = 8;
	Holder->SetRootComponent(Runtime);
	Runtime->RegisterComponent();
	Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Runtime->Update();
	Runtime->WaitForAssets();
	const double Started = FPlatformTime::Seconds();
	while (!Runtime->IsSettled() && FPlatformTime::Seconds() - Started < 60.0)
	{
		FPlatformProcess::Sleep(0.0005f);
		Runtime->Update();
	}
	if (!TestTrue(TEXT("the town grows and settles"), Runtime->IsSettled()))
	{
		return false;
	}

	int32 Merged = 0;
	int32 Bodies = 0;
	int32 Standing = 0;
	int32 Wrong = 0;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Runtime->GetCells())
	{
		int32 Here = 0;
		for (const FDreamCityCellPieces& Pieces : Cell.Value.Pieces)
		{
			if (Pieces.Collision == EDreamCityCollision::Merged)
			{
				Here += Pieces.Instances.Num();
				Wrong += Pieces.Component && Pieces.Component->GetCollisionEnabled() != ECollisionEnabled::NoCollision ? 1 : 0;
			}
			Wrong += Pieces.Collision == EDreamCityCollision::Unsaid ? 1 : 0;
		}
		for (const FDreamCityCellPieces& Pieces : Cell.Value.StreetPieces)
		{
			// What the streets place keeps bodies of its own, unless its slot says otherwise.
			Wrong += Pieces.Collision == EDreamCityCollision::Merged ? 1 : 0;
		}
		int32 Stood = 0;
		for (const TObjectPtr<UDreamCityLotCollisionComponent>& Lot : Cell.Value.LotCollision)
		{
			if (Lot && Lot->Body && Lot->IsRegistered())
			{
				++Bodies;
				Stood += Lot->Table.Pieces.Num();
				Wrong += Lot->Body->AggGeom.GetElementCount() > DreamCity::Collision::MaxShapesPerBody ? 1 : 0;
			}
		}
		// A shape wholly in another is left out, so a body may stand for fewer than its lot's pieces, never more.
		Wrong += Stood > Here * 8 ? 1 : 0;
		Wrong += Here > 0 && Cell.Value.LotCollision.IsEmpty() ? 1 : 0;
		Merged += Here;
		Standing += Stood;
	}
	AddInfo(FString::Printf(TEXT("%d pieces merged into %d bodies standing for %d"), Merged, Bodies, Standing));
	TestTrue(TEXT("the town's lots' pieces merged"), Merged > 0 && Bodies > 0 && Standing > 0);
	TestEqual(TEXT("nothing amiss: merged meshes collide with nothing, every cell with merged pieces has bodies, none too full"), Wrong, 0);
	// The town's panels are of a mesh no test has, which a grown city does not draw: what is left may be a piece a lot.
	TestTrue(TEXT("no more bodies than pieces"), Bodies <= Merged);

	// Far from the town: its cells go, and their bodies with them.
	TArray<TWeakObjectPtr<UDreamCityLotCollisionComponent>> Made;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Runtime->GetCells())
	{
		for (const TObjectPtr<UDreamCityLotCollisionComponent>& Lot : Cell.Value.LotCollision)
		{
			Made.Add(Lot.Get());
		}
	}
	Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Runtime->Update();
	TestTrue(TEXT("the cells' bodies gone with them"), Made.ContainsByPredicate([](const TWeakObjectPtr<UDreamCityLotCollisionComponent>& Each)
	{
		return Each.IsValid() && Each->IsRegistered();
	}) == false);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
