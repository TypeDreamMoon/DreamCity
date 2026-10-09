// Copyright DreamMoon. All Rights Reserved.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/GarbageCollection.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeRebakeTest, "DreamCity.Runtime.Stream.RebakingASharedAssetKeepsWorkersAndCachedLotsSafe",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeRebakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	UDreamCityData& Data = *Town.Data;
	FDreamCityInstanceGroup& Street = Data.StreetPieces.AddDefaulted_GetRef();
	Street.Instances.Add(FDreamCityId(EDreamCityIdKind::Instance, 900001));
	Street.Lots.Add(FDreamCityId(EDreamCityIdKind::Lot, 900002));
	Street.Transforms.Add(FTransform(FVector(10000, 7500, 300)));
	const TArray<FDreamCityLot> Lots = Data.Lots;
	const FDreamCityExpansion Expansion = Data.Expansion;
	const TArray<FDreamCitySurfaceMesh> Surfaces = Data.Surfaces;
	const TArray<FDreamCityInstanceGroup> StreetPieces = Data.StreetPieces;
	const TArray<FDreamCityDetachedLot> Detached = Data.Detached;
	TMap<FDreamCityId, FTransform> Expected;
	for (const FDreamCityInstanceGroup& Group : Data.Instances)
	{
		for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
		{
			Expected.Add(Group.Instances[Index], Group.Transforms[Index]);
		}
	}
	int32 ExpectedTriangles = 0;
	for (const FDreamCitySurfaceMesh& Surface : Surfaces)
	{
		ExpectedTriangles += Surface.Indices.Num() / 3;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
	Runtime->City = &Data;
	Runtime->CellSize = 5000.0;
	Runtime->LoadingRange = 20000.0;
	Runtime->LotsPerFrame = 1;
	Holder->SetRootComponent(Runtime);
	Runtime->RegisterComponent();
	Runtime->SetSources({ FVector(10000, 7500, 0) });
	const auto Settle = [Runtime]()
	{
		Runtime->WaitForAssets();
		const double Started = FPlatformTime::Seconds();
		do
		{
			Runtime->Update();
			if (Runtime->IsSettled())
			{
				return true;
			}
			FPlatformProcess::Sleep(0.0005f);
		} while (FPlatformTime::Seconds() - Started < 60.0);
		return false;
	};
	const auto CheckOriginal = [this, Runtime, &Expected, ExpectedTriangles, &StreetPieces]()
	{
		int32 Wrong = 0;
		int32 Triangles = 0;
		int32 Streets = 0;
		TSet<FDreamCityId> Seen;
		for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Runtime->GetCells())
		{
			Triangles += Cell.Value.Triangles;
			for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
			{
				for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
				{
					const FTransform* Transform = Expected.Find(Group.Instances[Index]);
					bool bSeen = false;
					Seen.Add(Group.Instances[Index], &bSeen);
					Wrong += Transform && !bSeen && SameBits(*Transform, Group.Baked[Index]) ? 0 : 1;
				}
			}
			for (const FDreamCityCellPieces& Group : Cell.Value.StreetPieces)
			{
				Streets += Group.Instances.Num();
				TestTrue(TEXT("street data also came from the snapshot"), Group.Instances == StreetPieces[0].Instances
					&& Group.Baked.Num() == 1 && Group.Baked[0].Equals(StreetPieces[0].Transforms[0]));
			}
		}
		TestEqual(TEXT("every original piece, excluding the detached lot"), Seen.Num(), Expected.Num());
		TestEqual(TEXT("the original expansion and overrides remain intact"), Wrong, 0);
		TestEqual(TEXT("the original street and building surfaces remain intact"), Triangles, ExpectedTriangles);
		TestEqual(TEXT("the original street instance remains intact"), Streets, 1);
	};
	const auto EmptySource = [&Data]()
	{
		Data.Lots.Empty();
		Data.Expansion = FDreamCityExpansion();
		Data.Surfaces.Empty();
		Data.Instances.Empty();
		Data.StreetPieces.Empty();
		Data.Detached.Empty();
	};

	Runtime->Update();
	if (!TestTrue(TEXT("some lots still wait after the first update"), Runtime->NumQueued() > 0))
	{
		return false;
	}
	// Model the source writes performed by Bake before it publishes its new revision. Reading the old snapshot must
	// remain safe regardless of whether its workers have started, finished, or still wait behind the per-frame budget.
	EmptySource();
	CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
	if (!TestTrue(TEXT("the old revision finishes after its source arrays were replaced"), Settle()))
	{
		return false;
	}
	CheckOriginal();
	++Data.Revision;
	Runtime->Update();
	TestTrue(TEXT("the empty revision settles"), Settle());
	TestTrue(TEXT("no old cells or cached lot indices survive the revision"), Runtime->GetCells().IsEmpty() && Runtime->NumQueued() == 0);

	Data.Lots = Lots;
	Data.Expansion = Expansion;
	Data.Surfaces = Surfaces;
	Data.StreetPieces = StreetPieces;
	Data.Detached = Detached;
	++Data.Revision;
	Runtime->Update();
	TestTrue(TEXT("restoring the city prepares fresh indices and assets"), Settle());
	CheckOriginal();
	// Start another wave of work, then publish an empty rebake immediately, without waiting for those jobs.
	Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0) });
	Runtime->Update();
	Runtime->SetSources({ FVector(10000, 7500, 0) });
	Runtime->Update();
	EmptySource();
	++Data.Revision;
	Runtime->Update();
	TestTrue(TEXT("a rebake drains outstanding jobs before releasing their snapshot"), Settle());
	TestTrue(TEXT("old work cannot be placed into the new revision"), Runtime->GetCells().IsEmpty() && Runtime->NumQueued() == 0);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExpansionSnapshotTest, "DreamCity.Runtime.Stream.EveryReaderOfARevisionSharesOneExpansion",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityExpansionSnapshotTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	UDreamCityData& Data = *Town.Data;
	const TSharedRef<const FDreamCityExpansion> First = Data.GetExpansionSnapshot();
	TestTrue(TEXT("readers of one revision share one copy"), &*Data.GetExpansionSnapshot() == &*First);
	TestTrue(TEXT("a copy, not the asset's own"), &*First != &Data.Expansion);
	const int32 Grammars = First->Grammars.Num();
	if (!TestTrue(TEXT("the town has grammars"), Grammars > 0))
	{
		return false;
	}

	// A bake replaces the asset's expansion and moves the revision on; whoever holds the old copy keeps it whole.
	Data.Expansion = FDreamCityExpansion();
	++Data.Revision;
	const TSharedRef<const FDreamCityExpansion> Second = Data.GetExpansionSnapshot();
	TestTrue(TEXT("a new revision makes a new copy"), &*Second != &*First);
	TestTrue(TEXT("of the new expansion"), Second->Grammars.IsEmpty());
	TestEqual(TEXT("the old copy is unchanged"), First->Grammars.Num(), Grammars);

	// An undo can bring back an older expansion under a revision already copied.
	Data.Expansion = *First;
#if WITH_EDITOR
	Data.PostEditUndo();
	TestEqual(TEXT("an undo makes a new copy at the same revision"), Data.GetExpansionSnapshot()->Grammars.Num(), Grammars);
#endif
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
