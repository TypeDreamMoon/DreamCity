// Copyright DreamMoon. All Rights Reserved.

// A raised station's ways out on a navigation mesh the engine builds over the city as drawn (Transit.md, Stations' ways out):
// from where each lands on the street to where it leaves the platform 12 m up, and back down, a way found whole -- up its
// stair or its escalator -- for every way out of both stations.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityTransit.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "UObject/StrongObjectPtr.h"

namespace DreamCityStationNavTest
{
	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both, a station halfway between and another over the
	 *  east avenue, with a stair and an escalator each side: the station data's town, its halls left out. */
	const TCHAR* const StationTown = TEXT(R"DCT(city Stations(Seed = 41)
{
    Boundary = rect(Size = (620m, 300m), Center = (150m, 0m));
    network {
        West = line((0m, -140m), (0m, 140m), Class = Avenue);
        East = line((200m, -140m), (200m, 140m), Class = Avenue);
        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Platform = 90m; PlatformWidth = 3.5m; Stairs = StationStair; Escalator = StationEscalator; }
            Line = line((-150m, 30m, 12m), (450m, 30m, 12m), Class = Metro, Level = 1);
            station Middle { Line = Line; At = 100m; }
            station Over { Line = Line; At = 350m; }
        }
        class Avenue           { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        class StationStair     { Width = 2.4m; Sidewalk = 0m; Foot = true; }
        class StationEscalator { Width = 1.2m; Sidewalk = 0m; Foot = true; Moving = 0.5; }
    }
    district Town { Fill = none; }
}
)DCT");

	/** The town's one file, read from memory. */
	class FFiles final : public IDreamCityTextFiles
	{
	public:
		virtual bool Read(const FString& File, FString& OutText) const override
		{
			if (File.EndsWith(TEXT("Stations.dct")))
			{
				OutText = StationTown;
				return true;
			}
			return false;
		}
	};

	/** A world played as a game's, its navigation system a game's, a floor at 0 under Area. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		explicit FPlayed(const FBox& Area)
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
				.EnableTraceCollision(true).CreateNavigation(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
			const FVector Size = Area.GetSize() + FVector(20000.0);
			AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(Area.GetCenter().X, Area.GetCenter().Y, -50.0), FRotator::ZeroRotator);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->SetActorScale3D(FVector(Size.X / 100.0, Size.Y / 100.0, 1.0));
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
	};

	/** A city's navigation mesh over Bounds -- tiles of 8 m, voxels of 20 by 10 cm, as a city's map has -- built now. */
	ARecastNavMesh* BuildMesh(UWorld& World, const FBox& Bounds)
	{
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!Navigation)
		{
			return nullptr;
		}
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
		// Built as the game runs: a mesh made static is never built in a game's world.
		const FProperty* Generation = ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"));
		if (Generation && Generation->GetElementSize() == sizeof(ERuntimeGenerationType))
		{
			*Generation->ContainerPtrToValuePtr<ERuntimeGenerationType>(Mesh) = ERuntimeGenerationType::Dynamic;
		}
		Mesh->TileSizeUU = 800.0f;
		for (FNavMeshResolutionParam& Resolution : Mesh->NavMeshResolutionParams)
		{
			Resolution.CellSize = 20.0f;
			Resolution.CellHeight = 10.0f;
		}
		Mesh->FinishSpawning(FTransform::Identity);
		Navigation->Build();
		Mesh->EnsureBuildCompletion();
		return Mesh;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationNavTest, "DreamCityHost.Navigation.Stations.EachWayOutJoinsTheStreetToThePlatformOnTheMesh",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityStationNavTest::RunTest(const FString& Parameters)
	{
		const FFiles Files;
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Stations.dct"), Sources);
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		int32 Exits = 0;
		for (const FDreamCityStation& Station : Data->Transit.Stations)
		{
			Exits += Station.Exits.Num();
		}
		if (!TestEqual(TEXT("a stair and an escalator each side of each station"), Exits, 8))
		{
			return false;
		}

		// The city drawn -- its streets, its viaduct, its platforms and their stairs -- and its mesh built over all of it.
		const FBox Area = Data->Bounds.IsValid ? Data->Bounds : FBox(FVector(-16000.0, -15000.0, -100.0), FVector(46000.0, 15000.0, 2000.0));
		FPlayed Played(Area);
		ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
		Actor->City = Data.Get();
		Actor->Redraw();
		ARecastNavMesh* Mesh = BuildMesh(*Played.World, FBox(Area.Min - FVector(500.0, 500.0, 300.0), Area.Max + FVector(500.0, 500.0, 2000.0)));
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Played.World);
		if (!TestTrue(TEXT("the city's navigation mesh"), Mesh && Navigation))
		{
			return false;
		}

		// Each way out: from the street up to the platform, and back down, a way found whole.
		const FVector Extent(150.0, 150.0, 250.0);
		for (const FDreamCityStation& Station : Data->Transit.Stations)
		{
			for (const FDreamCityStationExit& Exit : Station.Exits)
			{
				const FString Name = FString::Printf(TEXT("%s's %s on side %d"), *Station.Name.ToString(), Exit.Kind == EDreamCityStationExitKind::Stair ? TEXT("stair")
					: Exit.Kind == EDreamCityStationExitKind::Escalator ? TEXT("escalator") : TEXT("lift"), Exit.Side);
				FNavLocation Ground;
				FNavLocation Top;
				const bool bGround = Navigation->ProjectPointToNavigation(Exit.Ground, Ground, Extent, Mesh);
				const bool bTop = Navigation->ProjectPointToNavigation(Exit.Top, Top, Extent, Mesh);
				if (!TestTrue(FString::Printf(TEXT("%s: on the mesh at the street (%s) and at the platform (%s)"), *Name, *Exit.Ground.ToCompactString(), *Exit.Top.ToCompactString()),
					bGround && bTop))
				{
					continue;
				}
				for (const bool bUp : { true, false })
				{
					const FVector From = bUp ? Ground.Location : Top.Location;
					const FVector To = bUp ? Top.Location : Ground.Location;
					const UNavigationPath* Path = Navigation->FindPathToLocationSynchronously(Played.World, From, To, nullptr);
					const bool bWhole = Path && Path->IsValid() && !Path->IsPartial();
					const FVector Reached = Path && !Path->PathPoints.IsEmpty() ? Path->PathPoints.Last() : From;
					TestTrue(FString::Printf(TEXT("%s: a way %s found whole (it came to %s)"), *Name, bUp ? TEXT("up") : TEXT("down"), *Reached.ToCompactString()), bWhole);
				}
			}
		}
		return true;
	}
}

#endif
