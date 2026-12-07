// Copyright DreamMoon. All Rights Reserved.

// A blockade shut on a navigation mesh the engine builds (Navigation.md, Blockades): two platforms a bridge joins, the bridge
// marked a blockade across its middle. Asked as the mesh does by default, no way over it -- said apart, a search that must reach
// its end failed at once -- and a filter that lets through finds the way over it, its search made as ever; the blockade taken
// away, joined again. And the leaks of a city laid over such ground: found where no blockade stops a way, and a road's way in
// left unsaid only up to the blockade standing, not to one farther on that does not.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "DreamCityData.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavLeaks.h"
#include "DreamCityReachSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavModifierVolume.h"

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

	/** A lot over Area, its ground at 0, of Region. */
	FDreamCityLot LotOver(const FBox2D& Area, const FName Region, const int32 Number)
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Int(Number).Build();
		Lot.Polygon = { Area.Min, FVector2D(Area.Max.X, Area.Min.Y), Area.Max, FVector2D(Area.Min.X, Area.Max.Y) };
		Lot.Region = Region;
		return Lot;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeaksTest, "DreamCityHost.Navigation.Leaks.AWayOutOfARegionOpenIntoOneShutIsFoundAndNoneWhereABlockadeStopsIt",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityLeaksTest::RunTest(const FString& Parameters)
	{
		FPlayed Played;
		UWorld& World = *Played.World;
		const FBox2D West(FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0));
		const FBox2D East(FVector2D(3000.0, 0.0), FVector2D(5000.0, 2000.0));
		Slab(World, West);
		Slab(World, East);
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
		ANavModifierVolume* Blockade = Volume<ANavModifierVolume>(World, FBox(FVector(2450.0, 700.0, -100.0), FVector(2550.0, 1300.0, 300.0)));
		Blockade->SetAreaClass(UDreamCityNavAreaBlockade::StaticClass());
		Navigation->Build();
		Mesh->EnsureBuildCompletion();
		Played.Play();

		// The west a region open, the east one shut: each platform a lot of its region; the bridge no lot's, as a street.
		UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage());
		City->Lots = { LotOver(West, TEXT("West"), 1), LotOver(East, TEXT("East"), 2) };
		City->Regions.SetNum(2);
		City->Regions[0].Id = TEXT("West");
		City->Regions[1].Id = TEXT("East");
		const auto IsOpen = [](const FName Region) { return Region == TEXT("West"); };
		TestEqual(TEXT("the blockade across the bridge: no leak"), DreamCity::Navigation::FindLeaks(*Mesh, *City, IsOpen).Num(), 0);

		// Taken away: the bridge a way out of the west into the east, found, the gap on the east's ground.
		Blockade->Destroy();
		Navigation->OnNavigationBoundsUpdated(Bounds);
		for (int32 Frame = 0; Frame < 600 && (Navigation->IsNavigationBuildInProgress() || Frame < 5); ++Frame)
		{
			Played.Tick();
		}
		const TArray<FDreamCityNavLeak> Leaks = DreamCity::Navigation::FindLeaks(*Mesh, *City, IsOpen);
		if (!TestEqual(TEXT("no blockade: one leak"), Leaks.Num(), 1))
		{
			return false;
		}
		TestTrue(TEXT("from the west into the east"), Leaks[0].FromRegion == TEXT("West") && Leaks[0].ToRegion == TEXT("East"));
		TestTrue(TEXT("a way found between them"), Leaks[0].Way.Num() >= 2);
		TestTrue(FString::Printf(TEXT("the gap on the bridge, where the way comes onto the east (%s)"), *Leaks[0].Gap.ToCompactString()), Leaks[0].Gap.X >= 2400.0 && Leaks[0].Gap.X <= 3300.0);
		// Every region open: nothing leaks out of what is shut.
		TestEqual(TEXT("all open: none"), DreamCity::Navigation::FindLeaks(*Mesh, *City, [](FName) { return true; }).Num(), 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeaksStandingTest, "DreamCityHost.Navigation.Leaks.ARoadsWayInIsUnsaidOnlyUpToTheBlockadeStandingNotOneFartherOn",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityLeaksStandingTest::RunTest(const FString& Parameters)
	{
		// A platform of A's, and a road of B's off it, 25 m, two blockades across it: A's into B's 5 m along, not there -- gone
		// round -- and B's into C's 23 m along, there on the mesh.
		FPlayed Played;
		UWorld& World = *Played.World;
		const FBox2D West(FVector2D(0.0, 0.0), FVector2D(2000.0, 2000.0));
		Slab(World, West);
		Slab(World, FBox2D(FVector2D(1900.0, 700.0), FVector2D(4500.0, 1300.0)));
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!TestNotNull(TEXT("the world's navigation"), Navigation))
		{
			return false;
		}
		ANavMeshBoundsVolume* Bounds = Volume<ANavMeshBoundsVolume>(World, FBox(FVector(-500.0, -500.0, -300.0), FVector(5000.0, 2500.0, 500.0)));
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
		ANavModifierVolume* Far = Volume<ANavModifierVolume>(World, FBox(FVector(4250.0, 600.0, -100.0), FVector(4350.0, 1400.0, 300.0)));
		Far->SetAreaClass(UDreamCityNavAreaBlockade::StaticClass());
		Navigation->Build();
		Mesh->EnsureBuildCompletion();
		Played.Play();

		UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage());
		City->Lots = { LotOver(West, TEXT("A"), 1) };
		City->Regions.SetNum(3);
		City->Regions[0].Id = TEXT("A");
		City->Regions[1].Id = TEXT("B");
		City->Regions[2].Id = TEXT("C");
		FDreamCitySubEdge& Road = City->Network.SubEdges.AddDefaulted_GetRef();
		Road.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Int(1).Build();
		Road.Points = { FVector(2000.0, 1000.0, 0.0), FVector(4500.0, 1000.0, 0.0) };
		Road.Width = 400.0;
		Road.Sidewalk = 100.0;
		City->RoadRegions.Add(Road.Id, TEXT("B"));
		// A block of B's beside it, well away, so that the road is on a side of one.
		FDreamCityBlock& Block = City->Blocks.AddDefaulted_GetRef();
		Block.Region = TEXT("B");
		Block.Shape.AddDefaulted_GetRef().Outer.Points = { FVector2D(9000.0, 9000.0), FVector2D(9100.0, 9000.0), FVector2D(9100.0, 9100.0), FVector2D(9000.0, 9100.0) };
		Block.Sides.AddDefaulted_GetRef().SubEdge = 0;
		const auto Across = [&City, &Road](const double X, const FName Inside, const FName Outside, const int32 Number)
		{
			FDreamCityBlockade& Blockade = City->Blockades.AddDefaulted_GetRef();
			Blockade.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Int(Number).Build();
			Blockade.Kind = EDreamCityBlockadeKind::Road;
			Blockade.Way = Road.Id;
			Blockade.Inside = Inside;
			Blockade.Outside = Outside;
			Blockade.Location = FVector(X, 1000.0, 0.0);
			Blockade.Across = FVector2D(1.0, 0.0);
			Blockade.Width = 600.0f;
			Blockade.MaxZ = 300.0f;
		};
		Across(2500.0, TEXT("A"), TEXT("B"), 1);
		Across(4300.0, TEXT("B"), TEXT("C"), 2);

		// A alone: the first stands, the second not -- B's shut on both its sides. The way round the first onto B's road found,
		// short of the second -- not left unsaid as far as the second, which does not stand.
		const TArray<FDreamCityNavLeak> Leaks = DreamCity::Navigation::FindLeaks(*Mesh, *City, [](const FName Region) { return Region == TEXT("A"); });
		if (TestEqual(TEXT("A alone: the way round the blockade standing, one leak"), Leaks.Num(), 1))
		{
			TestTrue(TEXT("from A into B"), Leaks[0].FromRegion == TEXT("A") && Leaks[0].ToRegion == TEXT("B"));
			TestTrue(FString::Printf(TEXT("the gap on the road, short of the second (%s)"), *Leaks[0].Gap.ToCompactString()),
				Leaks[0].Gap.X >= 2000.0 && Leaks[0].Gap.X <= 4300.0);
		}
		// A and B: the second stands, the road B's, open; the second on the mesh, nothing past it.
		TestEqual(TEXT("A and B: none"), DreamCity::Navigation::FindLeaks(*Mesh, *City, [](const FName Region) { return Region != TEXT("C"); }).Num(), 0);
		return true;
	}
}

#endif
