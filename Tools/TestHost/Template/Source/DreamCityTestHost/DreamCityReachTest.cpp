// Copyright DreamMoon. All Rights Reserved.

// What of a navigation mesh joins what, on a mesh the engine builds (UDreamCityReachSubsystem, Navigation.md): two platforms
// no way joins, apart; a search between them that must reach its end failed at once, every node unopened, and one that may
// end partway made as ever; a bridge laid between them, never said apart while the mesh is made again over it, one once it
// is; the bridge taken away, apart again. On an engine's own Recast mesh, nothing set on it.

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "DreamCityReachSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityReachTest
{
	/** A world played as a game's, its navigation system a game's, nothing in it. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		FPlayed()
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
				.EnableTraceCollision(true).CreateNavigation(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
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
			World->EndPlay(EEndPlayReason::Quit);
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReachTest, "DreamCityHost.Navigation.Reach.PlatformsApartFailAtOnceAndABridgeJoinsThemNeverSaidApartMeanwhile",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityReachTest::RunTest(const FString& Parameters)
	{
		FPlayed Played;
		UWorld& World = *Played.World;
		const FBox2D West(FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0));
		const FBox2D East(FVector2D(3000.0, 0.0), FVector2D(5000.0, 2000.0));
		Slab(World, West);
		Slab(World, East);
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!TestNotNull(TEXT("the world's navigation"), Navigation))
		{
			return false;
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
}

#endif
