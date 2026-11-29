// Copyright DreamMoon. All Rights Reserved.

// What of a navigation mesh joins what, on a mesh the engine builds (UDreamCityReachSubsystem, Navigation.md): two platforms
// no way joins, apart; a search between them that must reach its end failed at once, every node unopened, and one that may
// end partway made as ever; a bridge laid between them, never said apart while the mesh is made again over it, one once it
// is; the bridge taken away, apart again. On an engine's own Recast mesh, nothing set on it.

#include "Misc/AutomationTest.h"

// Built with the editor alone: its bounds made by the editor's brush builder. A game's target builds none of it.
#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "DreamCityReachSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"

namespace DreamCityReachTest
{
	/** What a mesh searches by, read as the subsystem reads it: through a navigation made from it. Never made. */
	struct FSearchOf : public ANavigationData
	{
		static FFindPathPtr ANavigationData::*FindPath() { return &FSearchOf::FindPathImplementation; }
	};

	/** Whether a mesh searches through the world's pieces first, or as the engine's own does. */
	bool SearchesByReach(const ARecastNavMesh& Mesh)
	{
		return Mesh.*FSearchOf::FindPath() == &UDreamCityReachSubsystem::FindPathReached;
	}

	bool SearchesAsTheEngine(const ARecastNavMesh& Mesh)
	{
		return Mesh.*FSearchOf::FindPath() == &ARecastNavMesh::FindPath;
	}

	/** A world of a kind -- a game's, as played in the editor, or the editor's own -- its navigation system its kind's, nothing
	 *  in it. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		explicit FPlayed(const EWorldType::Type Type = EWorldType::Game)
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(Type != EWorldType::Editor)
				.EnableTraceCollision(true).CreateNavigation(false);
			World = UWorld::CreateWorld(Type, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(Type).SetCurrentWorld(World);
			FNavigationSystem::AddNavigationSystemToWorld(*World, Type == EWorldType::Editor ? FNavigationSystemRunMode::EditorMode
				: Type == EWorldType::PIE ? FNavigationSystemRunMode::PIEMode : FNavigationSystemRunMode::GameMode);
		}

		void Play() const
		{
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}

		~FPlayed()
		{
			World->BeginTearingDown();
			if (World->HasBegunPlay())
			{
				World->EndPlay(EEndPlayReason::Quit);
			}
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		void Tick() const
		{
			World->Tick(LEVELTICK_All, 1.0f / 60.0f);
			++GFrameCounter;
		}
	};

	/** A slab of the engine's cube, its top at 0, over Area. */
	AStaticMeshActor* Slab(UWorld& World, const FBox2D& Area)
	{
		AStaticMeshActor* Slab = World.SpawnActor<AStaticMeshActor>(FVector(Area.GetCenter(), -50.0), FRotator::ZeroRotator);
		Slab->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Slab->SetActorScale3D(FVector(Area.GetSize().X / 100.0, Area.GetSize().Y / 100.0, 1.0));
		return Slab;
	}

	/** Two platforms 10 m apart in World, a Recast mesh of the engine's own class over them, built: the mesh. */
	ARecastNavMesh* Platforms(UWorld& World)
	{
		Slab(World, FBox2D(FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0)));
		Slab(World, FBox2D(FVector2D(3000.0, 0.0), FVector2D(5000.0, 2000.0)));
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!Navigation)
		{
			return nullptr;
		}
		const FBox Bounds(FVector(-500.0, -500.0, -300.0), FVector(5500.0, 2500.0, 500.0));
		ANavMeshBoundsVolume* Volume = World.SpawnActor<ANavMeshBoundsVolume>(Bounds.GetCenter(), FRotator::ZeroRotator);
		UCubeBuilder* Cube = NewObject<UCubeBuilder>();
		Cube->X = Bounds.GetSize().X;
		Cube->Y = Bounds.GetSize().Y;
		Cube->Z = Bounds.GetSize().Z;
		UActorFactory::CreateBrushForVolumeActor(Volume, Cube);
		Navigation->OnNavigationBoundsUpdated(Volume);
		FActorSpawnParameters Spawn;
		Spawn.bDeferConstruction = true;
		ARecastNavMesh* Mesh = World.SpawnActor<ARecastNavMesh>(Spawn);
		const FProperty* Generation = ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"));
		if (Generation && Generation->GetElementSize() == sizeof(ERuntimeGenerationType))
		{
			*Generation->ContainerPtrToValuePtr<ERuntimeGenerationType>(Mesh) = ERuntimeGenerationType::Dynamic;
		}
		Mesh->TileSizeUU = 800.0f;
		Mesh->FinishSpawning(FTransform::Identity);
		Navigation->Build();
		Mesh->EnsureBuildCompletion();
		return Mesh;
	}

	/** A search from one platform to the other that must reach its end: whether a way was found, and how many nodes it opened. */
	TPair<bool, int32> Across(UWorld& World, const ARecastNavMesh& Mesh)
	{
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FPathFindingQuery Whole(&World, Mesh, FVector(1000.0, 1000.0, 10.0), FVector(4000.0, 1000.0, 10.0));
		Whole.SetAllowPartialPaths(false);
		int32 Visited = -1;
		const bool bFound = Navigation && Navigation->TestPathSync(Whole, EPathFindingMode::Regular, &Visited);
		return TPair<bool, int32>(bFound, Visited);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReachTest, "DreamCityHost.Navigation.Reach.PlatformsApartFailAtOnceAndABridgeJoinsThemNeverSaidApartMeanwhile",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityReachTest::RunTest(const FString& Parameters)
	{
		FPlayed Played;
		UWorld& World = *Played.World;
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		ARecastNavMesh* Mesh = Platforms(World);
		if (!TestNotNull(TEXT("the world's navigation"), Navigation) || !TestNotNull(TEXT("its mesh"), Mesh))
		{
			return false;
		}
		Played.Play();

		UDreamCityReachSubsystem* Reach = UDreamCityReachSubsystem::Get(&World);
		if (!TestNotNull(TEXT("the world's reach"), Reach))
		{
			return false;
		}
		const auto Settle = [&](const int32 MostFrames)
		{
			for (int32 Frame = 0; Frame < MostFrames && (Navigation->IsNavigationBuildInProgress() || !Reach->IsWhole(*Mesh)); ++Frame)
			{
				Played.Tick();
			}
			return Reach->IsWhole(*Mesh);
		};
		if (!TestTrue(TEXT("worked out whole"), Settle(600)))
		{
			return false;
		}
		const FVector OnWest(1000.0, 1000.0, 10.0);
		const FVector OnEast(4000.0, 1000.0, 10.0);
		TestFalse(TEXT("two platforms no way joins: apart"), Reach->MayReach(OnWest, OnEast));
		TestTrue(TEXT("across one platform: maybe"), Reach->MayReach(OnWest, FVector(1900.0, 100.0, 10.0)));

		// A search that must reach its end: failed at once, no node opened. One that may end partway: made as ever.
		const int64 FailedBefore = Reach->NumFailedAtOnce();
		FPathFindingQuery Whole(&World, *Mesh, OnWest, OnEast);
		Whole.SetAllowPartialPaths(false);
		int32 Visited = -1;
		const bool bFound = Navigation->TestPathSync(Whole, EPathFindingMode::Regular, &Visited);
		TestTrue(TEXT("no way: failed at once, no node opened"), !bFound && Visited == 0 && Reach->NumFailedAtOnce() == FailedBefore + 1);
		const FPathFindingResult Found = Navigation->FindPathSync(Whole);
		TestFalse(TEXT("no way: no path"), Found.IsSuccessful() && !Found.IsPartial());
		FPathFindingQuery Partway(&World, *Mesh, OnWest, OnEast);
		Partway.SetAllowPartialPaths(true);
		const int64 FailedThen = Reach->NumFailedAtOnce();
		const FPathFindingResult Nearest = Navigation->FindPathSync(Partway);
		TestTrue(TEXT("one that may end partway: made as ever, as near as it comes"), Reach->NumFailedAtOnce() == FailedThen && Nearest.IsPartial());

		// A bridge laid between them: never said apart while the mesh is made again over it; one piece once it is.
		AStaticMeshActor* Bridge = Slab(World, FBox2D(FVector2D(1800.0, 800.0), FVector2D(3200.0, 1200.0)));
		bool bSaidApart = false;
		for (int32 Frame = 0; Frame < 600 && (Navigation->IsNavigationBuildInProgress() || !Reach->IsWhole(*Mesh) || Frame < 5); ++Frame)
		{
			Played.Tick();
			bSaidApart |= !Reach->MayReach(OnWest, OnEast);
		}
		TestFalse(TEXT("never said apart while the mesh was made again"), bSaidApart);
		TestTrue(TEXT("the bridge laid: maybe, and a way found"), Reach->MayReach(OnWest, OnEast) && Navigation->TestPathSync(Whole));

		// The bridge taken away: apart again.
		Bridge->Destroy();
		Settle(600);
		Played.Tick();
		Settle(600);
		TestFalse(TEXT("the bridge gone: apart again"), Reach->MayReach(OnWest, OnEast));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReachWorldsTest, "DreamCityHost.Navigation.Reach.EachWorldSetsItsOwnMeshesAndLeavesTheOthersAsTheyAre",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityReachWorldsTest::RunTest(const FString& Parameters)
	{
		// The editor's own world: no reach of its, its mesh searching as the engine's does -- a way sought, nodes opened.
		FPlayed Editor(EWorldType::Editor);
		ARecastNavMesh* EditorMesh = Platforms(*Editor.World);
		// A world played in the editor, and a game's, each its platforms and mesh.
		FPlayed Played(EWorldType::PIE);
		ARecastNavMesh* PlayedMesh = Platforms(*Played.World);
		Played.Play();
		TOptional<FPlayed> Game;
		Game.Emplace(EWorldType::Game);
		ARecastNavMesh* GameMesh = Platforms(*Game->World);
		Game->Play();
		if (!TestTrue(TEXT("three meshes built"), EditorMesh && PlayedMesh && GameMesh))
		{
			return false;
		}
		UDreamCityReachSubsystem* PlayedReach = UDreamCityReachSubsystem::Get(Played.World);
		UDreamCityReachSubsystem* GameReach = UDreamCityReachSubsystem::Get(Game->World);
		TestNull(TEXT("the editor's world: no reach"), UDreamCityReachSubsystem::Get(Editor.World));
		if (!TestTrue(TEXT("each played world its own reach"), PlayedReach && GameReach && PlayedReach != GameReach))
		{
			return false;
		}
		for (int32 Frame = 0; Frame < 600 && !(PlayedReach->IsWhole(*PlayedMesh) && GameReach->IsWhole(*GameMesh)); ++Frame)
		{
			Played.Tick();
			Game->Tick();
		}
		TestTrue(TEXT("each worked out whole"), PlayedReach->IsWhole(*PlayedMesh) && GameReach->IsWhole(*GameMesh));
		TestFalse(TEXT("one world's reach knows nothing of the other's mesh"), PlayedReach->IsWhole(*GameMesh) || GameReach->IsWhole(*PlayedMesh));

		TestTrue(TEXT("the editor's mesh: searching as the engine's"), SearchesAsTheEngine(*EditorMesh));
		TestTrue(TEXT("each played world's mesh: through its pieces"), SearchesByReach(*PlayedMesh) && SearchesByReach(*GameMesh));
		const TPair<bool, int32> InPlayed = Across(*Played.World, *PlayedMesh);
		const TPair<bool, int32> InGame = Across(*Game->World, *GameMesh);
		TestTrue(TEXT("played in the editor: failed at once"), !InPlayed.Key && InPlayed.Value == 0);
		TestTrue(TEXT("a game's: failed at once"), !InGame.Key && InGame.Value == 0);

		// The game's world gone, its reach with it: the world played in the editor fails at once still, by its own; the
		// editor's mesh searches as ever.
		Game.Reset();
		Played.Tick();
		const TPair<bool, int32> After = Across(*Played.World, *PlayedMesh);
		TestTrue(TEXT("another world gone: this one's mesh still fails at once"), !After.Key && After.Value == 0);
		TestTrue(TEXT("another world gone: this one's mesh still through its pieces, the editor's as the engine's"),
			SearchesByReach(*PlayedMesh) && SearchesAsTheEngine(*EditorMesh));
		return true;
	}
}

#endif
