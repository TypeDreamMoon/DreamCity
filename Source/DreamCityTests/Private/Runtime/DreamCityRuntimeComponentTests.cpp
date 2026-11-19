// Copyright DreamMoon. All Rights Reserved.

// A city grown at run time, cell by cell around its streaming sources: what its cells hold is what the bake made, piece
// for piece and to the bit; cells out of range go; no update places more lots than it may. And what the island's busiest
// cell costs the game thread as it streams in, update by update -- the number Docs/Runtime.md quotes.

#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityBuildings.h"
#include "DreamCityFarCells.h"
#include "DreamCityLog.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRuntimeComponentTests
{
	using namespace DreamCityTests;

	/** A game world holding one actor whose root grows the city. */
	struct FGrowingWorld
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		UDreamCityRuntimeComponent* Runtime = nullptr;

		explicit FGrowingWorld(UDreamCityData& City, const double CellSize, const double LoadingRange, const int32 LotsPerFrame)
		{
			AActor* Holder = World->SpawnActor<AActor>();
			Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
			Runtime->City = &City;
			Runtime->CellSize = CellSize;
			Runtime->LoadingRange = LoadingRange;
			Runtime->LotsPerFrame = LotsPerFrame;
			Holder->SetRootComponent(Runtime);
			Runtime->RegisterComponent();
		}

		~FGrowingWorld()
		{
			World->DestroyWorld(false);
		}

		/** Updates until everything in range is grown, as frames would; false if it never is. */
		bool Settle(const double TimeoutSeconds = 60.0)
		{
			const double Started = FPlatformTime::Seconds();
			Runtime->Update();
			while (!Runtime->IsSettled())
			{
				if (FPlatformTime::Seconds() - Started > TimeoutSeconds)
				{
					return false;
				}
				FPlatformProcess::Sleep(0.0005f);
				Runtime->Update();
			}
			return true;
		}
	};

	int32 Triangles(TConstArrayView<FDreamCitySurfaceMesh> Surfaces)
	{
		int32 Count = 0;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			Count += Surface.Indices.Num() / 3;
		}
		return Count;
	}
}

using namespace DreamCityRuntimeComponentTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeCellsTest, "DreamCity.Runtime.Stream.CellsGrowAroundTheirSourcesAsTheBakeGrewThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeCellsTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;

	// 50 m cells over the 200 m by 150 m town, every one of them in range of its middle; three lots an update.
	constexpr double CellSize = 5000.0;
	constexpr int32 LotsPerFrame = 3;
	FGrowingWorld Growing(*Town.Data, CellSize, 20000.0, LotsPerFrame);
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	if (!TestTrue(TEXT("the town grows and settles"), Growing.Settle()))
	{
		return false;
	}
	const FDreamCityRuntimeStats& Stats = Growing.Runtime->GetStats();
	TestTrue(FString::Printf(TEXT("no update placed more than %d lots (at most %d)"), LotsPerFrame, Stats.MostLots), Stats.MostLots <= LotsPerFrame);
	TestTrue(FString::Printf(TEXT("so it took updates (%d)"), Stats.Updates), Stats.Updates * LotsPerFrame >= Stats.LotsPlaced);

	// Every piece the bake made, where it made it, with its mesh and lot, in the cell of its lot; none of the lot let go of.
	struct FBakedPiece
	{
		FString Mesh;
		FTransform Transform;
		FDreamCityId Lot;
	};
	TMap<FDreamCityId, FBakedPiece> Baked;
	for (const FDreamCityInstanceGroup& Group : Data.Instances)
	{
		for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
		{
			Baked.Add(Group.Instances[Index], { Group.Mesh, Group.Transforms[Index], Group.Lots[Index] });
		}
	}
	int32 Pieces = 0;
	int32 Wrong = 0;
	int32 Drawn = 0;
	int32 DrawnTriangles = 0;
	TSet<FDreamCityId> Seen;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
	{
		DrawnTriangles += Cell.Value.Triangles;
		for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
		{
			Drawn += Group.Component ? Group.Component->GetInstanceCount() : 0;
			for (int32 Index = 0; Index < Group.Instances.Num(); ++Index, ++Pieces)
			{
				const FBakedPiece* Piece = Baked.Find(Group.Instances[Index]);
				const int32 Lot = Data.FindLot(Group.Lots[Index]);
				bool bAlready = false;
				Seen.Add(Group.Instances[Index], &bAlready);
				const bool bRight = Piece && !bAlready && Piece->Mesh == Group.Mesh && Piece->Lot == Group.Lots[Index] && SameBits(Piece->Transform, Group.Baked[Index])
					&& Lot != INDEX_NONE && UDreamCityRuntimeComponent::CellOfLot(Data.Lots[Lot], CellSize) == Cell.Key;
				Wrong += bRight ? 0 : 1;
			}
		}
	}
	TestEqual(TEXT("every piece the bake made"), Pieces, Data.InstanceCount());
	TestEqual(TEXT("each once, where the bake put it, with its mesh and lot, in its lot's cell"), Wrong, 0);
	TestTrue(FString::Printf(TEXT("the pieces whose meshes load are drawn (%d)"), Drawn), Drawn > 0 && Drawn <= Pieces);
	TestEqual(TEXT("the streets, the ground and the buildings' polygons, triangle for triangle"), DrawnTriangles, Triangles(Data.Surfaces));
	// What is solid is walked on; the decals -- the streets' paint -- are drawn apart, as the bake draws them.
	bool bWalkedOn = true;
	bool bDecalsApart = true;
	int32 DecalMeshes = 0;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
	{
		for (const UDynamicMeshComponent* Surface : Cell.Value.Surfaces)
		{
			bool bDecals = false;
			bool bSolid = false;
			for (int32 Slot = 0; Surface && Slot < Surface->GetNumMaterials(); ++Slot)
			{
				const UMaterialInterface* Material = Surface->GetMaterial(Slot);
				(Material && Material->IsDeferredDecal() ? bDecals : bSolid) = true;
			}
			if (bDecals)
			{
				++DecalMeshes;
				bDecalsApart &= !bSolid && Surface->GetCollisionEnabled() == ECollisionEnabled::NoCollision && !Surface->CastShadow && !Surface->GetEnableRaytracing()
					&& !Surface->bAffectDistanceFieldLighting;
				continue;
			}
			bWalkedOn &= Surface && Surface->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Surface->CollisionType == CTF_UseComplexAsSimple;
		}
	}
	TestTrue(TEXT("and walked on: what is solid blocks, as the mesh it is"), bWalkedOn);
	TestTrue(FString::Printf(TEXT("the streets' paint drawn apart (%d meshes of it)"), DecalMeshes), DecalMeshes > 0);
	TestTrue(TEXT("on meshes of decals alone, which nothing collides with, cast no shadow and traced rays and distance fields do not know"), bDecalsApart);

	// Out of range, everything goes; back in range, each lot is queued once however often it is asked for.
	Growing.Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Growing.Runtime->Update();
	TestEqual(TEXT("no cells far from the town"), Growing.Runtime->GetCells().Num(), 0);
	TestTrue(TEXT("and nothing queued"), Growing.Runtime->IsSettled() && Growing.Runtime->NumQueued() == 0);
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0), FVector(10100.0, 7500.0, 0.0) });
	Growing.Runtime->ResetStats();
	Growing.Runtime->Update();
	Growing.Runtime->Update();
	int32 Lots = 0;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
	{
		Lots += Cell.Value.Lots.Num();
	}
	TestEqual(TEXT("each lot queued once, by two sources, over two updates"), Growing.Runtime->NumQueued() + Growing.Runtime->GetStats().LotsPlaced, Lots);
	TestTrue(TEXT("and grown again"), Growing.Settle());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeCellSizeTest, "DreamCity.Runtime.Stream.AnotherCellSizeCutsTheCityAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeCellSizeTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;
	FGrowingWorld Growing(*Town.Data, 5000.0, 20000.0, 8);
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	if (!TestTrue(TEXT("the town grows in 50 m cells"), Growing.Settle()))
	{
		return false;
	}

	// Changed while it grows: the city is cut again, every piece once, in its lot's cell of the new size.
	constexpr double Wider = 8000.0;
	Growing.Runtime->CellSize = Wider;
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	if (!TestTrue(TEXT("and again in 80 m cells"), Growing.Settle()))
	{
		return false;
	}
	int32 Pieces = 0;
	int32 Wrong = 0;
	TSet<FDreamCityId> Seen;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
	{
		for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
		{
			for (int32 Index = 0; Index < Group.Instances.Num(); ++Index, ++Pieces)
			{
				bool bAlready = false;
				Seen.Add(Group.Instances[Index], &bAlready);
				const int32 Lot = Data.FindLot(Group.Lots[Index]);
				Wrong += !bAlready && Lot != INDEX_NONE && UDreamCityRuntimeComponent::CellOfLot(Data.Lots[Lot], Wider) == Cell.Key ? 0 : 1;
			}
		}
	}
	TestEqual(TEXT("every piece the bake made"), Pieces, Data.InstanceCount());
	TestEqual(TEXT("each once, in its lot's cell of the new size"), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimePiecesBudgetTest, "DreamCity.Runtime.Stream.AnUpdatePlacesFewHeavyLotsAsManyLightOnes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimePiecesBudgetTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	// Eight lots an update by count, but a piece's worth by weight: each update places one lot, whole.
	FGrowingWorld Growing(*Town.Data, 5000.0, 20000.0, 8);
	Growing.Runtime->PiecesPerFrame = 1;
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	if (!TestTrue(TEXT("the town grows and settles"), Growing.Settle()))
	{
		return false;
	}
	const FDreamCityRuntimeStats& Stats = Growing.Runtime->GetStats();
	TestEqual(TEXT("no update placed more than one lot"), Stats.MostLots, 1);
	int32 Pieces = 0;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
	{
		for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
		{
			Pieces += Group.Instances.Num();
		}
	}
	TestEqual(TEXT("and every piece is placed, each lot whole"), Pieces, Town.Data->InstanceCount());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeAddBudgetTest, "DreamCity.Runtime.Stream.PlacedPiecesAreAddedAFewAnUpdate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeAddBudgetTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	// Fifty pieces added an update: a building heavier than that is added over several, each piece in its turn.
	FGrowingWorld Growing(*Town.Data, 5000.0, 20000.0, 8);
	Growing.Runtime->PiecesPerFrame = 50;
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	if (!TestTrue(TEXT("the town grows and settles"), Growing.Settle()))
	{
		return false;
	}
	const FDreamCityRuntimeStats& Stats = Growing.Runtime->GetStats();
	TestTrue(FString::Printf(TEXT("no update added more than fifty pieces (at most %d)"), Stats.MostPieces), Stats.MostPieces > 0 && Stats.MostPieces <= 50);
	// The town's meshes are made up and do not load, but for the boxes slots without one are drawn as: every piece of a
	// mesh that loads is drawn once all are added.
	int32 Placed = 0;
	int32 Drawable = 0;
	int32 Drawn = 0;
	for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
	{
		for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
		{
			Placed += Group.Instances.Num();
			Drawable += Group.Component ? Group.Instances.Num() : 0;
			Drawn += Group.Component ? Group.Component->GetInstanceCount() : 0;
		}
	}
	TestEqual(TEXT("every piece is placed"), Placed, Town.Data->InstanceCount());
	TestEqual(TEXT("and, settled, every piece of a mesh that loads drawn"), Drawn, Drawable);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeBudgetTest, "DreamCity.Runtime.Stream.TheIslandsBusiestCellStreamsInAFewLotsAFrame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeBudgetTest::RunTest(const FString& Parameters)
{
	// The library's island, with its real meshes.
	FDreamCityProjectSources Sources;
	Sources.Meshes = &DreamCity::Project::AssetMeshes();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")), Sources);
	if (!TestFalse(TEXT("the island compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, &DreamCity::Project::MeshExists);

	// Its busiest cell, of the bake's size.
	constexpr double CellSize = 12800.0;
	TMap<FIntPoint, TArray<int32>> LotsByCell;
	for (int32 Index = 0; Index < Data->Lots.Num(); ++Index)
	{
		if (Data->Expansion.FindGrammar(Data->Lots[Index].Grammar))
		{
			LotsByCell.FindOrAdd(UDreamCityRuntimeComponent::CellOfLot(Data->Lots[Index], CellSize)).Add(Index);
		}
	}
	FIntPoint Busiest = FIntPoint::ZeroValue;
	for (const TPair<FIntPoint, TArray<int32>>& Cell : LotsByCell)
	{
		if (!LotsByCell.Contains(Busiest) || Cell.Value.Num() > LotsByCell[Busiest].Num())
		{
			Busiest = Cell.Key;
		}
	}
	const TArray<int32>& Lots = LotsByCell.FindRef(Busiest);
	if (!TestTrue(TEXT("a cell with lots"), Lots.Num() > 0))
	{
		return false;
	}

	// What growing its lots costs, all of them at once on one thread, and the dearest one alone.
	double All = 0;
	double Dearest = 0;
	int32 Pieces = 0;
	for (const int32 Lot : Lots)
	{
		const double Started = FPlatformTime::Seconds();
		const FDreamCityBuilding Building = DreamCity::GrowBuilding(Data->Lots[Lot], Data->Expansion);
		const double Seconds = FPlatformTime::Seconds() - Started;
		All += Seconds;
		Dearest = FMath::Max(Dearest, Seconds);
		Pieces += Building.Pieces.Num();
	}

	// The cell streaming in, from a source at its middle with nothing else in range: the city prepared and its assets
	// loaded first, as a level load would, then update by update until it is grown.
	constexpr int32 LotsPerFrame = 4;
	FGrowingWorld Growing(*Data, CellSize, 0.0, LotsPerFrame);
	Growing.Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	Growing.Runtime->ResetStats();
	Growing.Runtime->SetSources({ FVector((Busiest.X + 0.5) * CellSize, (Busiest.Y + 0.5) * CellSize, 0.0) });
	if (!TestTrue(TEXT("the cell grows and settles"), Growing.Settle()))
	{
		return false;
	}
	const FDreamCityRuntimeStats& Stats = Growing.Runtime->GetStats();
	const FDreamCityRuntimeCell* Cell = Growing.Runtime->GetCells().Find(Busiest);
	int32 Placed = 0;
	for (const FDreamCityCellPieces& Group : Cell ? Cell->Pieces : TArray<FDreamCityCellPieces>())
	{
		Placed += Group.Instances.Num();
	}
	TestEqual(TEXT("the cell holds every piece of its lots"), Placed, Pieces);
	TestTrue(FString::Printf(TEXT("no update placed more than %d lots (at most %d)"), LotsPerFrame, Stats.MostLots), Stats.MostLots <= LotsPerFrame);
	int32 Drawn = 0;
	for (const FDreamCityCellPieces& Group : Cell ? Cell->Pieces : TArray<FDreamCityCellPieces>())
	{
		Drawn += Group.Component ? Group.Component->GetInstanceCount() : 0;
	}
	TestEqual(TEXT("and draws every one of them, its meshes being real"), Drawn, Pieces);
	const int32 Budget = Growing.Runtime->PiecesPerFrame;
	TestTrue(FString::Printf(TEXT("no update added more than %d pieces (at most %d)"), Budget, Stats.MostPieces), Stats.MostPieces > 0 && Stats.MostPieces <= Budget);
	const FDreamCityRuntimeStats Grown = Stats;

	// The cell dropped: its instanced meshes hidden at once, their pieces taken out a budget an update, then gone.
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Meshes;
	for (const FDreamCityCellPieces& Group : Cell ? Cell->Pieces : TArray<FDreamCityCellPieces>())
	{
		if (Group.Component)
		{
			Meshes.Add(Group.Component.Get());
		}
	}
	Growing.Runtime->ResetStats();
	Growing.Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Growing.Runtime->Update();
	TestFalse(TEXT("the cell is dropped"), Growing.Runtime->GetCells().Contains(Busiest));
	// Small ones empty within the first update's budget and go in it; the rest wait, hidden.
	const auto Gone = [](const TWeakObjectPtr<UInstancedStaticMeshComponent>& Mesh) { return !Mesh.IsValid() || Mesh->IsBeingDestroyed(); };
	TestTrue(TEXT("and its instanced meshes hidden at once, or gone"), Algo::AllOf(Meshes, [&Gone](const TWeakObjectPtr<UInstancedStaticMeshComponent>& Mesh) { return Gone(Mesh) || !Mesh->IsVisible(); }));
	// Out of the navigation, whole, before a piece is taken out: each one taken out of a mesh that bears on it would update
	// the navigation round it.
	TestTrue(TEXT("and out of the navigation"), Algo::AllOf(Meshes, [&Gone](const TWeakObjectPtr<UInstancedStaticMeshComponent>& Mesh) { return Gone(Mesh) || !Mesh->CanEverAffectNavigation(); }));
	TestTrue(TEXT("some still waiting to be emptied"), Algo::AnyOf(Meshes, [&Gone](const TWeakObjectPtr<UInstancedStaticMeshComponent>& Mesh) { return !Gone(Mesh); }));
	if (TestTrue(TEXT("their pieces are taken out and they go"), Growing.Settle()))
	{
		TestTrue(TEXT("every one destroyed"), Algo::AllOf(Meshes, Gone));
		TestTrue(FString::Printf(TEXT("no update took out more than %d pieces (at most %d)"), Budget, Stats.MostPieces), Stats.MostPieces <= Budget);
	}

	// And what its asset keeps for growing them, in bulk.
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	FDreamCityExpansion Expansion = Data->Expansion;
	Expansion.Serialize(Writer);

	const FString Report = FString::Printf(TEXT("The island's grammars and kits: %d bytes. Its busiest %.0f m cell, (%d, %d): %d lots, %d pieces. Growing them all at once on one thread: %.2f ms; ")
		TEXT("the dearest lot: %.2f ms. Streamed in at %d lots and %d pieces an update: felt in %d updates, the dearest %.2f ms on the game thread (%d lots placed%s), %.2f ms in all. ")
		TEXT("Dropped: felt in %d updates, the dearest %.2f ms, %.2f ms in all."),
		Bytes.Num(), CellSize / 100.0, Busiest.X, Busiest.Y, Lots.Num(), Pieces, All * 1000.0, Dearest * 1000.0, LotsPerFrame, Budget, Grown.Busy, Grown.PeakSeconds * 1000.0, Grown.PeakLots,
		Grown.bPeakStreets ? TEXT(", its streets drawn") : TEXT(""), Grown.TotalSeconds * 1000.0, Stats.Busy, Stats.PeakSeconds * 1000.0, Stats.TotalSeconds * 1000.0);
	AddInfo(Report);
	UE_LOG(LogDreamCity, Display, TEXT("%s"), *Report);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeProxiesTest, "DreamCity.Runtime.Stream.FarCellsAreDrawnAsProxiesUntilTheyGrow",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeProxiesTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;

	// 50 m cells; only the two the source stands between grow, the rest of the town is far.
	constexpr double CellSize = 5000.0;
	FGrowingWorld Growing(*Town.Data, CellSize, 1.0, 4);
	Growing.Runtime->FarRange = 30000.0;
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();
	if (!TestTrue(TEXT("the near cells grow"), Growing.Settle()))
	{
		return false;
	}
	// A proxy an update: as many more as it takes.
	for (int32 Update = 0; Update < 32; ++Update)
	{
		Growing.Runtime->Update();
	}

	TSet<FIntPoint> WithLots;
	for (const FDreamCityLot& Lot : Data.Lots)
	{
		if (!Data.IsDetached(Lot.Id))
		{
			WithLots.Add(UDreamCityRuntimeComponent::CellOfLot(Lot, CellSize));
		}
	}
	const TMap<FIntPoint, FDreamCityRuntimeCell>& Cells = Growing.Runtime->GetCells();
	const TMap<FIntPoint, TObjectPtr<UDynamicMeshComponent>>& Proxies = Growing.Runtime->GetProxies();
	int32 Grown = 0;
	int32 Drawn = 0;
	int32 Wrong = 0;
	for (const FIntPoint& Cell : WithLots)
	{
		const FDreamCityRuntimeCell* Near = Cells.Find(Cell);
		if (Near && Near->IsGrown())
		{
			++Grown;
			Wrong += Proxies.Contains(Cell) ? 1 : 0;
			continue;
		}
		const TObjectPtr<UDynamicMeshComponent>* Proxy = Proxies.Find(Cell);
		const bool bDrawn = Proxy && *Proxy && (*Proxy)->GetMesh()->TriangleCount() > 0;
		Drawn += bDrawn ? 1 : 0;
		Wrong += bDrawn ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the near cells grown (%d), every other cell with lots a proxy of its masses (%d)"), Grown, Drawn), Grown >= 1 && Drawn >= 4);
	TestEqual(TEXT("no grown cell drawn twice, no far cell missing"), Wrong, 0);
	// The near cells were drawn too while they grew, and their proxies went once they had.
	const int32 Made = Growing.Runtime->GetStats().Proxies;
	TestTrue(FString::Printf(TEXT("a proxy made an update for each far cell and each near one before it grew (%d)"), Made), Made >= Drawn && Made <= Drawn + Grown);

	// Out of range, everything goes.
	Growing.Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Growing.Runtime->Update();
	TestTrue(TEXT("far away, no cells and no proxies"), Growing.Runtime->GetCells().IsEmpty() && Growing.Runtime->GetProxies().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeFarCellsTest, "DreamCity.Runtime.Stream.ProxiesDrawTheFarCellsMadeAtTheirCellSize",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeFarCellsTest::RunTest(const FString& Parameters)
{
	// The small town, its panels slots with no mesh: every cell's buildings drawn far.
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(SmallFiles()));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });
	constexpr double CellSize = 5000.0;
	DreamCity::Project::MakeFarCells(*Data, CellSize, 60);
	if (!TestTrue(TEXT("far cells made"), Data->FarCells.Num() > 4))
	{
		return false;
	}

	// Every proxy is its cell's far mesh, triangle for triangle, where it is in the world.
	const auto CheckProxies = [this, &Data](const double Size, const bool bFar)
	{
		FGrowingWorld Growing(*Data, Size, 1.0, 4);
		Growing.Runtime->FarRange = 30000.0;
		Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
		for (int32 Update = 0; Update < 40; ++Update)
		{
			Growing.Runtime->Update();
		}
		int32 Proxies = 0;
		int32 Wrong = 0;
		for (const TPair<FIntPoint, TObjectPtr<UDynamicMeshComponent>>& Each : Growing.Runtime->GetProxies())
		{
			const UDynamicMeshComponent* Proxy = Each.Value;
			const FDreamCitySurfaceMesh* Far = Data->FindFarCell(Each.Key, Size);
			if (!Proxy || bFar != (Far != nullptr))
			{
				++Wrong;
				continue;
			}
			++Proxies;
			if (!Far)
			{
				continue;
			}
			TSet<FVector> Corners;
			for (const FVector3f& Position : Far->Positions)
			{
				Corners.Add(FVector(Position));
			}
			Wrong += Proxy->GetMesh()->TriangleCount() == Far->Indices.Num() / 3 ? 0 : 1;
			for (const int32 Vertex : Proxy->GetMesh()->VertexIndicesItr())
			{
				Wrong += Corners.Contains(FVector(FVector3f(Proxy->GetComponentTransform().TransformPosition(Proxy->GetMesh()->GetVertex(Vertex))))) ? 0 : 1;
			}
		}
		TestTrue(FString::Printf(TEXT("proxies at %.0f m (%d)"), Size / 100.0, Proxies), Proxies >= 4);
		TestEqual(FString::Printf(TEXT("at %.0f m, each %s"), Size / 100.0, bFar ? TEXT("its far cell") : TEXT("the lots' masses")), Wrong, 0);
	};
	CheckProxies(CellSize, true);
	// At another size there are none to draw: the lots' masses are.
	CheckProxies(4000.0, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRuntimeWorldSpaceTest,"DreamCity.Runtime.Stream.OwnerTransformsDoNotMoveTheCityAwayFromItsWorldCoordinates",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRuntimeWorldSpaceTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	FGrowingWorld Growing(*Town.Data, 5000.0, 20000.0, 3);
	AActor* Holder = Growing.Runtime->GetOwner();
	Holder->SetActorTransform(FTransform(FRotator(15, 37, -8), FVector(120000, -80000, 6000), FVector(1.5, 0.75, 2.0)));
	Growing.Runtime->FarRange = 30000.0;
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->WaitForAssets();

	// A proxy is made before the lots are placed. Its world vertices must still be the lot's footprint and height.
	const auto CheckProxies = [this, &Growing, &Town]()
	{
		int32 Vertices = 0;
		int32 Wrong = 0;
		for (const TPair<FIntPoint, TObjectPtr<UDynamicMeshComponent>>& Each : Growing.Runtime->GetProxies())
		{
			TSet<FVector> Expected;
			for (const FDreamCityLot& Lot : Town.Data->Lots)
			{
				if (UDreamCityRuntimeComponent::CellOfLot(Lot, Growing.Runtime->CellSize) == Each.Key)
				{
					for (const FVector2D& Corner : Lot.Polygon)
					{
						Expected.Add(FVector(FVector3f(FVector(Corner, Lot.BaseZ))));
						Expected.Add(FVector(FVector3f(FVector(Corner, Lot.BaseZ + Lot.Values.FindRef(DreamCity::LotValues::Height)))));
					}
				}
			}
			if (const UDynamicMeshComponent* Proxy = Each.Value)
			{
				for (const int32 Vertex : Proxy->GetMesh()->VertexIndicesItr())
				{
					++Vertices;
					Wrong += Expected.Contains(Proxy->GetComponentTransform().TransformPosition(Proxy->GetMesh()->GetVertex(Vertex))) ? 0 : 1;
				}
			}
		}
		TestTrue(TEXT("proxies have vertices to check"), Vertices > 0);
		TestEqual(TEXT("proxy vertices stay on the lots in world space"), Wrong, 0);
	};
	CheckProxies();
	Holder->SetActorTransform(FTransform(FRotator(-12, -60, 19), FVector(-70000, 45000, -2000), FVector(0.5, 2.0, 1.25)));
	CheckProxies();

	TSet<FVector> ExpectedSurfaces;
	for (const FDreamCitySurfaceMesh& Surface : Town.Data->Surfaces)
	{
		for (const FVector3f& Position : Surface.Positions)
		{
			ExpectedSurfaces.Add(FVector(Position));
		}
	}
	const auto CheckGrown = [this, &Growing, &ExpectedSurfaces]()
	{
		int32 Vertices = 0;
		int32 Pieces = 0;
		int32 WrongVertices = 0;
		int32 WrongPieces = 0;
		for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Cell : Growing.Runtime->GetCells())
		{
			for (const UDynamicMeshComponent* Surface : Cell.Value.Surfaces)
			{
				for (const int32 Vertex : Surface->GetMesh()->VertexIndicesItr())
				{
					++Vertices;
					WrongVertices += ExpectedSurfaces.Contains(Surface->GetComponentTransform().TransformPosition(Surface->GetMesh()->GetVertex(Vertex))) ? 0 : 1;
				}
			}
			for (const FDreamCityCellPieces& Group : Cell.Value.Pieces)
			{
				if (Group.Component)
				{
					for (int32 Index = 0; Index < Group.Baked.Num(); ++Index)
					{
						++Pieces;
						FTransform World;
						WrongPieces += Group.Component->GetInstanceTransform(Index, World, true) && World.Equals(Group.Baked[Index], 0.01) ? 0 : 1;
					}
				}
			}
		}
		TestTrue(TEXT("surfaces and loaded instances were drawn"), Vertices > 0 && Pieces > 0);
		TestEqual(TEXT("surface world vertices are the bake's vertices"), WrongVertices, 0);
		TestEqual(TEXT("instance world transforms are the bake's transforms"), WrongPieces, 0);
	};
	if (!TestTrue(TEXT("the transformed holder's city settles"), Growing.Settle()))
	{
		return false;
	}
	CheckGrown();
	Holder->SetActorTransform(FTransform(FRotator(20, 80, -30), FVector(30000, 60000, 9000), FVector(2.0, 1.5, 0.5)));
	CheckGrown();

	// Newly streamed components use the same coordinates as those already drawn when the holder moved.
	Growing.Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
	Growing.Runtime->Update();
	Growing.Runtime->SetSources({ FVector(10000.0, 7500.0, 0.0) });
	if (TestTrue(TEXT("the city grows again under the moved holder"), Growing.Settle()))
	{
		CheckGrown();
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
