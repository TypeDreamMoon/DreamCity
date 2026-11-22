// Copyright DreamMoon. All Rights Reserved.

// A city's navigation built only where its cells changed (Navigation.md, Building it): a chunk's fingerprint changes with
// its own cells and its eight neighbours', with the mesh's generation settings and bounds, and with nothing else; a chunk
// actor's tag gives its fingerprint back; and a cell's own fingerprint follows what of it the navigation is built from, told
// in its descriptor once it is kept.

#include "DreamCityCellActor.h"
#include "DreamCityNavigationBuilder.h"
#include "DreamCityNavMarks.h"

#include "Algo/Reverse.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "NavMesh/RecastNavMesh.h"
#include "PropertyPairsMap.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNavigationBuilderTests
{
	constexpr double Grid = 12800.0;

	/** Cells a grid's chunk each, x by y, their actors at the chunks' middles, each of its own fingerprint. */
	TArray<DreamCityEditor::Navigation::FCellRecord> CellsOf(const int32 Across, const int32 Down)
	{
		TArray<DreamCityEditor::Navigation::FCellRecord> Cells;
		for (int32 Y = 0; Y < Down; ++Y)
		{
			for (int32 X = 0; X < Across; ++X)
			{
				Cells.Add({ FVector2D((X + 0.5) * Grid, (Y + 0.5) * Grid), static_cast<uint64>(1000 + X * 10 + Y) });
			}
		}
		return Cells;
	}

	/** The chunks whose fingerprints differ between two builds' of the same chunks. */
	TSet<FIntPoint> Changed(const TMap<FIntPoint, uint64>& Before, const TMap<FIntPoint, uint64>& After)
	{
		TSet<FIntPoint> Out;
		for (const TPair<FIntPoint, uint64>& Chunk : After)
		{
			if (Before.FindRef(Chunk.Key) != Chunk.Value)
			{
				Out.Add(Chunk.Key);
			}
		}
		return Out;
	}

	/** An editor world to place actors in, gone at the end of the scope that holds it. */
	struct FScratchWorld
	{
		UWorld* World = nullptr;

		FScratchWorld()
		{
			UWorld::InitializationValues Values;
			Values.CreateNavigation(false);
			Values.CreateAISystem(false);
			Values.ShouldSimulatePhysics(false);
			Values.AllowAudioPlayback(false);
			// A package of its own each time: one an earlier test's world was in may not be gone yet.
			const FString Package = FString::Printf(TEXT("/Temp/DreamCityNavigationBuilder/Map_%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
			World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*Package), true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
		}

		~FScratchWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			World->GetOutermost()->SetDirtyFlag(false);
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavigationChunksTest, "DreamCity.Navigation.Build.AChunkIsBuiltAgainWhereItsCellsOrTheirNeighboursChanged",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavigationChunksTest::RunTest(const FString& Parameters)
	{
		namespace Navigation = DreamCityEditor::Navigation;
		TArray<Navigation::FCellRecord> Cells = CellsOf(5, 5);
		const TMap<FIntPoint, uint64> First = Navigation::ChunkFingerprints(Cells, Grid, 7);
		TestEqual(TEXT("a chunk for each cell"), First.Num(), 25);
		TestTrue(TEXT("the chunk a cell's actor stands in"), First.Contains(FIntPoint(0, 0)) && First.Contains(FIntPoint(4, 4)) && !First.Contains(FIntPoint(5, 5)));
		TestTrue(TEXT("a chunk at a cell's middle is the cell's"), Navigation::ChunkAt(FVector2D(-0.5 * Grid, 2.5 * Grid), Grid) == FIntPoint(-1, 2));

		// The same cells, in another order: the same fingerprints.
		TArray<Navigation::FCellRecord> Shuffled = Cells;
		Algo::Reverse(Shuffled);
		TestTrue(TEXT("the same cells in another order, the same fingerprints"), Changed(First, Navigation::ChunkFingerprints(Shuffled, Grid, 7)).IsEmpty());

		// A cell in the middle changed: its chunk and the eight round it, no other.
		Cells[2 * 5 + 2].Fingerprint = 1;
		const TSet<FIntPoint> Middle = Changed(First, Navigation::ChunkFingerprints(Cells, Grid, 7));
		TestEqual(TEXT("a cell in the middle changed: nine chunks"), Middle.Num(), 9);
		bool bRound = true;
		for (const FIntPoint& Chunk : Middle)
		{
			bRound &= FMath::Abs(Chunk.X - 2) <= 1 && FMath::Abs(Chunk.Y - 2) <= 1;
		}
		TestTrue(TEXT("those round it"), bRound);
		Cells[2 * 5 + 2].Fingerprint = 1000 + 2 * 10 + 2;

		// A cell in a corner: its chunk and the three beside it.
		Cells[0].Fingerprint = 2;
		TestEqual(TEXT("a cell in a corner changed: four chunks"), Changed(First, Navigation::ChunkFingerprints(Cells, Grid, 7)).Num(), 4);
		Cells[0].Fingerprint = 1000;

		// A cell gone: its neighbours built again, and no chunk of its own.
		TArray<Navigation::FCellRecord> Fewer = Cells;
		Fewer.RemoveAt(4 * 5 + 4);
		const TMap<FIntPoint, uint64> Shrunk = Navigation::ChunkFingerprints(Fewer, Grid, 7);
		TestTrue(TEXT("a cell gone: no chunk of its own"), !Shrunk.Contains(FIntPoint(4, 4)));
		TestEqual(TEXT("its three neighbours built again"), Changed(First, Shrunk).Num(), 3);

		// The mesh built otherwise: every chunk.
		TestEqual(TEXT("other settings: every chunk"), Changed(First, Navigation::ChunkFingerprints(Cells, Grid, 8)).Num(), 25);

		// A chunk actor's tag gives its fingerprint back, whatever its digits.
		for (const uint64 Fingerprint : { First[FIntPoint(1, 1)], uint64(1), uint64(0x1234567890123456), uint64(0xffffffffffffffff) })
		{
			const TArray<FName> Tags = { FName(TEXT("Other")), Navigation::ChunkTag(Fingerprint), FName(TEXT("Another_12")) };
			const TOptional<uint64> Back = Navigation::ChunkFingerprintOf(Tags);
			TestTrue(*FString::Printf(TEXT("the tag of %016llx gives it back"), Fingerprint), Back.IsSet() && Back.GetValue() == Fingerprint);
		}
		TestFalse(TEXT("no tag of a fingerprint: none"), Navigation::ChunkFingerprintOf({ FName(TEXT("Other")) }).IsSet());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavigationSettingsTest, "DreamCity.Navigation.Build.TheMeshsGenerationSettingsAndBoundsAreInEveryChunk",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavigationSettingsTest::RunTest(const FString& Parameters)
	{
		namespace Navigation = DreamCityEditor::Navigation;
		FScratchWorld Scratch;
		ARecastNavMesh* Mesh = Scratch.World->SpawnActor<ARecastNavMesh>();
		if (!TestNotNull(TEXT("a navigation mesh"), Mesh))
		{
			return false;
		}
		const TArray<FBox> Bounds = { FBox(FVector(-1000.0), FVector(1000.0)) };
		const uint64 First = Navigation::SettingsFingerprint(*Mesh, Bounds);
		TestEqual(TEXT("the same settings, the same number"), Navigation::SettingsFingerprint(*Mesh, Bounds), First);

		Mesh->bDrawPolyEdges = !Mesh->bDrawPolyEdges;
		TestEqual(TEXT("how it is drawn: the same"), Navigation::SettingsFingerprint(*Mesh, Bounds), First);

		Mesh->TileSizeUU *= 2.0f;
		TestNotEqual(TEXT("its tiles: another"), Navigation::SettingsFingerprint(*Mesh, Bounds), First);
		Mesh->TileSizeUU *= 0.5f;
		Mesh->AgentRadius += 5.0f;
		TestNotEqual(TEXT("its agent: another"), Navigation::SettingsFingerprint(*Mesh, Bounds), First);
		Mesh->AgentRadius -= 5.0f;
		TestEqual(TEXT("as it was: the same"), Navigation::SettingsFingerprint(*Mesh, Bounds), First);

		TestNotEqual(TEXT("its bounds: another"), Navigation::SettingsFingerprint(*Mesh, { FBox(FVector(-1000.0), FVector(2000.0)) }), First);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavigationCellTest, "DreamCity.Navigation.Build.ACellsFingerprintFollowsWhatItsNavigationIsBuiltFrom",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavigationCellTest::RunTest(const FString& Parameters)
	{
		FScratchWorld Scratch;
		ADreamCityCellActor* Cell = Scratch.World->SpawnActor<ADreamCityCellActor>();
		if (!TestNotNull(TEXT("a cell"), Cell))
		{
			return false;
		}
		const uint64 Bare = Cell->NavigationFingerprint();
		TestEqual(TEXT("the same cell, the same number"), Cell->NavigationFingerprint(), Bare);

		Cell->BakedSurfaces = 42;
		const uint64 Surfaced = Cell->NavigationFingerprint();
		TestNotEqual(TEXT("its surfaces: another"), Surfaced, Bare);

		FDreamCityCellNavigation Marks;
		FDreamCityNavMark Road;
		Road.Points = { FVector2D(0.0, 0.0), FVector2D(100.0, 0.0), FVector2D(100.0, 100.0) };
		Road.MinZ = -100.0;
		Road.MaxZ = 100.0;
		Marks.Of(EDreamCityNavMarkKind::Road).Add(Road);
		DreamCity::Navigation::SetMarks(*Cell, Cell->GetRootComponent(), Cell->Navigation, Marks);
		const uint64 Marked = Cell->NavigationFingerprint();
		TestNotEqual(TEXT("its marks: another"), Marked, Surfaced);
		Marks.Of(EDreamCityNavMarkKind::Road)[0].Points[1].X = 120.0;
		DreamCity::Navigation::SetMarks(*Cell, Cell->GetRootComponent(), Cell->Navigation, Marks);
		TestNotEqual(TEXT("a mark moved: another"), Cell->NavigationFingerprint(), Marked);

		// Told in its descriptor once kept; not before.
		FPropertyPairsMap Before;
		Cell->GetActorDescProperties(Before);
		FName Told;
		TestFalse(TEXT("not kept: not told"), Before.GetProperty(DreamCity::NavigationActorDescProperty(), &Told));
		Cell->NavigationFrom = 0x00ab0000000000cd;
		FPropertyPairsMap After;
		Cell->GetActorDescProperties(After);
		TestTrue(TEXT("kept: told, sixteen digits"), After.GetProperty(DreamCity::NavigationActorDescProperty(), &Told) && Told.ToString() == TEXT("00ab0000000000cd"));
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
