// Copyright DreamMoon. All Rights Reserved.

// A blockade shut on a navigation mesh the engine builds (Navigation.md, Blockades): two platforms a bridge joins, the bridge
// marked a blockade across its middle. Asked as the mesh does by default, no way over it -- said apart, a search that must reach
// its end failed at once -- and a filter that lets through finds the way over it, its search made as ever; the blockade taken
// away, joined again.

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "DreamCityNavigation.h"
#include "DreamCityReachSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavModifierVolume.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityBlockadeTest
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
	void Slab(UWorld& World, const FBox2D& Area)
	{
		AStaticMeshActor* Slab = World.SpawnActor<AStaticMeshActor>(FVector(Area.GetCenter(), -50.0), FRotator::ZeroRotator);
		Slab->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Slab->SetActorScale3D(FVector(Area.GetSize().X / 100.0, Area.GetSize().Y / 100.0, 1.0));
	}

	/** A brush of Volume Bounds big. */
	template <typename TVolume>
	TVolume* Volume(UWorld& World, const FBox& Bounds)
	{
		TVolume* Made = World.SpawnActor<TVolume>(Bounds.GetCenter(), FRotator::ZeroRotator);
		UCubeBuilder* Cube = NewObject<UCubeBuilder>();
		Cube->X = Bounds.GetSize().X;
		Cube->Y = Bounds.GetSize().Y;
		Cube->Z = Bounds.GetSize().Z;
		UActorFactory::CreateBrushForVolumeActor(Made, Cube);
		return Made;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlockadeTest, "DreamCityHost.Navigation.Blockade.ShutStopsTheDefaultAndAFilterThatLetsThroughGoesOverIt",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityBlockadeTest::RunTest(const FString& Parameters)
	{
		FPlayed Played;
		UWorld& World = *Played.World;
		Slab(World, FBox2D(FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0)));
		Slab(World, FBox2D(FVector2D(3000.0, 0.0), FVector2D(5000.0, 2000.0)));
		Slab(World, FBox2D(FVector2D(1800.0, 800.0), FVector2D(3200.0, 1200.0)));
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!TestNotNull(TEXT("the world's navigation"), Navigation))
		{
			return false;
		}
		ANavMeshBoundsVolume* Bounds = Volume<ANavMeshBoundsVolume>(World, FBox(FVector(-500.0, -500.0, -300.0), FVector(5500.0, 2500.0, 500.0)));
		Navigation->OnNavigationBoundsUpdated(Bounds);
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
		// The blockade across the bridge's middle.
		ANavModifierVolume* Blockade = Volume<ANavModifierVolume>(World, FBox(FVector(2450.0, 700.0, -100.0), FVector(2550.0, 1300.0, 300.0)));
		Blockade->SetAreaClass(UDreamCityNavAreaBlockade::StaticClass());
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
		TestFalse(TEXT("shut: said apart"), Reach->MayReach(OnWest, OnEast));

		// As the mesh does by default: no way, failed at once.
		FPathFindingQuery Default(&World, *Mesh, OnWest, OnEast);
		Default.SetAllowPartialPaths(false);
		int32 Visited = -1;
		const int64 FailedBefore = Reach->NumFailedAtOnce();
		TestTrue(TEXT("by default: no way, failed at once"), !Navigation->TestPathSync(Default, EPathFindingMode::Regular, &Visited) && Visited == 0
			&& Reach->NumFailedAtOnce() == FailedBefore + 1);

		// A filter that lets through: over it, its search made as ever.
		FPathFindingQuery Through(&World, *Mesh, OnWest, OnEast, UNavigationQueryFilter::GetQueryFilter(*Mesh, &World, UDreamCityNavFilterThroughBlockades::StaticClass()));
		Through.SetAllowPartialPaths(false);
		const int64 FailedThen = Reach->NumFailedAtOnce();
		const FPathFindingResult Over = Navigation->FindPathSync(Through);
		TestTrue(TEXT("let through: a way over it"), Over.IsSuccessful() && !Over.IsPartial());
		TestEqual(TEXT("its search not failed at once"), Reach->NumFailedAtOnce(), FailedThen);
		// The public, through no locked door, by no blockade.
		FPathFindingQuery Public(&World, *Mesh, OnWest, OnEast, UNavigationQueryFilter::GetQueryFilter(*Mesh, &World, UDreamCityNavFilterPublic::StaticClass()));
		Public.SetAllowPartialPaths(false);
		TestFalse(TEXT("the public: no way"), Navigation->TestPathSync(Public));

		// Taken away: joined again.
		Blockade->Destroy();
		Navigation->OnNavigationBoundsUpdated(Bounds);
		for (int32 Frame = 0; Frame < 600 && (Navigation->IsNavigationBuildInProgress() || !Reach->IsWhole(*Mesh) || Frame < 5); ++Frame)
		{
			Played.Tick();
		}
		TestTrue(TEXT("taken away: joined, and a way by default"), Reach->MayReach(OnWest, OnEast) && Navigation->TestPathSync(Default));
		return true;
	}
}

#endif
