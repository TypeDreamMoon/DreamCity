// Copyright DreamMoon. All Rights Reserved.

// A city's regions and blockades as its .dct gives them, baked, kept to by the world (Navigation.md, Regions; City.md, Regions):
// the world's zones closing what stands between a region open and one shut and marking it on a navigation mesh the engine
// builds over the city -- a road turning off, the ground between the fronts facing a road, a walkway, a station's ways out --
// the crowd's walk edges across them shut, the ground open put together, and the leaks the mesh still lets through said.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityNavLeaks.h"
#include "DreamCityProject.h"
#include "DreamCityRegionState.h"
#include "DreamCityRegions.h"
#include "DreamCityTransit.h"
#include "DreamCityZonesSubsystem.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

namespace DreamCityRegionsNavTest
{
	/** The town the blockades are tried on (DreamCityBlockadeTests): four avenues north to south 100 m apart and one east to west
	 *  across them, west of the middle one Old, opening first, east of it New; New's block south of the cross road and east of
	 *  the middle avenue a park; and a walkway 6 m up across the middle avenue north of the cross road. */
	const TCHAR* const BlockadeTown = TEXT(R"DCT(city Blockaded(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Cross  = line((-310m, 0m), (310m, 0m), Class = Avenue);
        Left   = line((-100m, -160m), (-100m, 160m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        Right  = line((100m, -160m), (100m, 160m), Class = Avenue);
        Walk   = line((-60m, 75m, 6m), (60m, 75m, 6m), Class = Skyway, Level = 1);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
        class Skyway { Width = 3m; Sidewalk = 0m; Foot = true; }
    }
    district West { Where = block.x < 0m; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    district East { Where = else; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; Reserve = { Park: 1(Where = 0m - block.y - block.x) }; }
    region New { Outline = polygon((0m, -150m), (300m, -150m), (300m, 150m), (0m, 150m)); Opens = 2; }
    region Old { Where = block.x < 0m; Opens = 1; }
}
)DCT");

	/** Two avenues north to south, 200 m apart, and a metro 12 m up across both, Middle halfway between them and Over over the
	 *  east avenue, a stair and an escalator each side, no halls; West the block west of the west avenue, opening first, East the
	 *  rest. */
	const TCHAR* const StationTown = TEXT(R"DCT(city Stations(Seed = 41)
{
    Boundary = rect(Size = (620m, 300m), Center = (150m, 0m));
    network {
        West = line((0m, -160m), (0m, 160m), Class = Avenue);
        East = line((200m, -160m), (200m, 160m), Class = Avenue);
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
    region West { Where = block.x < 50m; Opens = 1; }
    region East { Where = block.x >= 50m; Opens = 2; }
}
)DCT");

	/** A town's one file, read from memory. */
	class FFiles final : public IDreamCityTextFiles
	{
	public:
		FFiles(const TCHAR* InName, const TCHAR* InText) : Name(InName), Text(InText) {}

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			if (File.EndsWith(Name))
			{
				OutText = Text;
				return true;
			}
			return false;
		}

	private:
		const TCHAR* Name;
		const TCHAR* Text;
	};

	/** A town compiled, built and baked into data of its own; null where it does not compile. */
	struct FTown
	{
		FDreamCityBuiltCity Built;
		TStrongObjectPtr<UDreamCityData> Data;
	};

	bool MakeTown(FAutomationTestBase& Test, const TCHAR* File, const TCHAR* Text, FTown& Out)
	{
		const FFiles Files(File, Text);
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(FString(TEXT("Cities/")) + File, Sources);
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return false;
		}
		Out.Built = DreamCity::Project::BuildCity(City);
		Out.Data.Reset(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Out.Built, *Out.Data, [](const FString&) { return false; });
		return true;
	}

	/** A world played as a game's, its navigation system a game's, a floor at 0 over Floor. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		explicit FPlayed(const FBox2D& Floor)
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
				.EnableTraceCollision(true).CreateNavigation(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
			AStaticMeshActor* Slab = World->SpawnActor<AStaticMeshActor>(FVector(Floor.GetCenter(), -50.0), FRotator::ZeroRotator);
			Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Slab->SetActorScale3D(FVector(Floor.GetSize().X / 100.0, Floor.GetSize().Y / 100.0, 1.0));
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

		/** Played on until the navigation is built again, at least a few frames. */
		void Settle() const
		{
			UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
			for (int32 Frame = 0; Frame < 1200 && (Frame < 5 || (Navigation && Navigation->IsNavigationBuildInProgress())); ++Frame)
			{
				World->Tick(LEVELTICK_All, 1.0f / 60.0f);
				++GFrameCounter;
			}
		}
	};

	/** A city's navigation mesh over Bounds -- tiles of 8 m, voxels of 20 by 10 cm, as a city's map has -- built now, and made
	 *  again as the game runs. */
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

	/** Each lot's building as its walls, 5 m high, round its outline -- the fronts a fence stands between -- but a lot of open
	 *  ground's: the town's lots have no grammar to grow them. */
	void Wall(UWorld& World, const UDreamCityData& City)
	{
		AActor* Walls = World.SpawnActor<AActor>();
		UInstancedStaticMeshComponent* Pieces = NewObject<UInstancedStaticMeshComponent>(Walls);
		Pieces->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Walls->SetRootComponent(Pieces);
		Pieces->RegisterComponent();
		static const TSet<FName> OpenGround = { TEXT("Park"), TEXT("Plaza"), TEXT("Square") };
		for (const FDreamCityLot& Lot : City.Lots)
		{
			if (OpenGround.Contains(Lot.Use))
			{
				continue;
			}
			for (int32 Index = 0; Index < Lot.Polygon.Num(); ++Index)
			{
				const FVector2D From = Lot.Polygon[Index];
				const FVector2D To = Lot.Polygon[(Index + 1) % Lot.Polygon.Num()];
				const double Length = FVector2D::Distance(From, To);
				if (Length < 1.0)
				{
					continue;
				}
				const FRotator Facing(0.0, FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X)), 0.0);
				Pieces->AddInstance(FTransform(Facing, FVector((From + To) * 0.5, Lot.BaseZ + 250.0), FVector(Length / 100.0, 0.3, 5.0)), /*bWorldSpace*/ true);
			}
		}
	}

	/** How many of the world's drawn cells' marks are blockades'. */
	int32 BlockadeMarks(const UWorld& World)
	{
		int32 Count = 0;
		for (const UDreamCityRuntimeNavComponent* Component : TObjectRange<UDreamCityRuntimeNavComponent>())
		{
			if (Component->GetWorld() == &World && Component->IsRegistered())
			{
				Count += Component->Marks.FilterByPredicate([](const FDreamCityRuntimeNavMark& Mark) { return Mark.Area.Get() == UDreamCityNavAreaBlockade::StaticClass(); }).Num();
			}
		}
		return Count;
	}

	const TCHAR* KindOf(const EDreamCityBlockadeKind Kind)
	{
		switch (Kind)
		{
		case EDreamCityBlockadeKind::Road: return TEXT("road");
		case EDreamCityBlockadeKind::Walkway: return TEXT("walkway");
		case EDreamCityBlockadeKind::Fence: return TEXT("fence");
		case EDreamCityBlockadeKind::Gate: return TEXT("gate");
		default: return TEXT("?");
		}
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRegionsNavTest, "DreamCityHost.Navigation.Regions.ATownsBlockadesAsBakedCloseMarkAndShutTheCrowdAndItsLeaksAreSaid",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityRegionsNavTest::RunTest(const FString& Parameters)
	{
		FTown Town;
		if (!MakeTown(*this, TEXT("Blockaded.dct"), BlockadeTown, Town))
		{
			return false;
		}
		const UDreamCityData& City = *Town.Data;
		TMap<EDreamCityBlockadeKind, int32> Kinds;
		for (const FDreamCityBlockade& Blockade : City.Blockades)
		{
			++Kinds.FindOrAdd(Blockade.Kind);
		}
		AddInfo(FString::Printf(TEXT("baked: %d regions, %d roads of a region, %d blockades -- %d road, %d fence, %d walkway, %d gate"), City.Regions.Num(),
			City.RoadRegions.Num(), City.Blockades.Num(), Kinds.FindRef(EDreamCityBlockadeKind::Road), Kinds.FindRef(EDreamCityBlockadeKind::Fence),
			Kinds.FindRef(EDreamCityBlockadeKind::Walkway), Kinds.FindRef(EDreamCityBlockadeKind::Gate)));
		if (!TestTrue(TEXT("two regions, roads of them, and a road's, a fence's and a walkway's blockades"), City.Regions.Num() == 2 && !City.RoadRegions.IsEmpty()
			&& Kinds.FindRef(EDreamCityBlockadeKind::Road) > 0 && Kinds.FindRef(EDreamCityBlockadeKind::Fence) > 0 && Kinds.FindRef(EDreamCityBlockadeKind::Walkway) > 0))
		{
			return false;
		}

		// The town drawn, its lots walled, the ground 30 m past its boundary as a map's goes on, its mesh built over all of it.
		const FBox2D Boundary(FVector2D(-30000.0, -15000.0), FVector2D(30000.0, 15000.0));
		FPlayed Played(Boundary.ExpandBy(3000.0));
		UWorld& World = *Played.World;
		ADreamCityActor* Actor = World.SpawnActor<ADreamCityActor>();
		Actor->City = Town.Data.Get();
		Actor->Redraw();
		Wall(World, City);
		ARecastNavMesh* Mesh = BuildMesh(World, FBox(FVector(Boundary.Min - FVector2D(3500.0), -300.0), FVector(Boundary.Max + FVector2D(3500.0), 1500.0)));
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&World);
		if (!TestTrue(TEXT("the town's navigation mesh and the world's zones"), Mesh && Navigation && Zones))
		{
			return false;
		}
		const uint8 BlockadeArea = static_cast<uint8>(Mesh->GetAreaID(UDreamCityNavAreaBlockade::StaticClass()));
		const auto IsOld = [](const FName Region) { return Region == TEXT("Old"); };

		// Every region open: none closed, none marked, no leak.
		TestTrue(TEXT("all open: none closed"), Zones->GetClosedBlockades().IsEmpty() && BlockadeMarks(World) == 0);
		TestEqual(TEXT("all open: no leak"), DreamCity::Navigation::FindLeaks(*Mesh, City, [](FName) { return true; }).Num(), 0);
		const double AllFarthest = Zones->FarthestOpenFrom(FVector::ZeroVector);

		// Old alone open: every blockade -- each between Old and New -- closed, marked, and the mesh made again with them.
		Zones->SetOpenZones({ TEXT("Old") });
		Played.Settle();
		TestEqual(TEXT("Old alone: every blockade closed"), Zones->GetClosedBlockades().Num(), City.Blockades.Num());
		TestEqual(TEXT("Old alone: each marked once"), BlockadeMarks(World), City.Blockades.Num());
		const FDreamCityRegion* Old = City.Regions.FindByPredicate([](const FDreamCityRegion& Region) { return Region.Id == TEXT("Old"); });
		TestTrue(TEXT("Old alone: the open outline Old's"), Old && Zones->GetOpenOutline().Num() == Old->Outline.Num());
		TestTrue(TEXT("Old alone: the farthest open no farther than the whole town's"), Zones->FarthestOpenFrom(FVector::ZeroVector) <= AllFarthest);

		// Each blockade on the mesh where it stands: the ground there the blockade's area; a walkway's where the town draws one.
		const FDreamCityWalkGraph Walks(Town.Built.Layout.Traffic);
		// Asked as a filter that lets through does: the default finds no ground in a blockade.
		const FSharedConstNavQueryFilter Through = UNavigationQueryFilter::GetQueryFilter(*Mesh, &World, UDreamCityNavFilterThroughBlockades::StaticClass());
		TMap<EDreamCityBlockadeKind, int32> Edges;
		for (const FDreamCityBlockade& Blockade : City.Blockades)
		{
			const FString What = FString::Printf(TEXT("the %s blockade at %s"), KindOf(Blockade.Kind), *Blockade.Location.ToCompactString());
			FNavLocation On;
			const bool bOn = Navigation->ProjectPointToNavigation(Blockade.Location, On, FVector(30.0, 30.0, 150.0), Mesh, Through);
			if (bOn)
			{
				TestEqual(*(What + TEXT(": on the mesh, the blockade's area")), static_cast<int32>(Mesh->GetPolyAreaID(On.NodeRef)), static_cast<int32>(BlockadeArea));
			}
			else
			{
				TestTrue(*(What + TEXT(": on the mesh")), Blockade.Kind == EDreamCityBlockadeKind::Walkway);
				AddInfo(What + TEXT(": not on the mesh"));
			}
			Edges.FindOrAdd(Blockade.Kind) += Walks.EdgesAcross(Blockade.Location, FVector(Blockade.Across, 0.0), Blockade.Width, Blockade.MinZ, Blockade.MaxZ).Num();
		}
		AddInfo(FString::Printf(TEXT("the crowd's walk edges shut across them: %d by the road's, %d by fences, %d by the walkway's"),
			Edges.FindRef(EDreamCityBlockadeKind::Road), Edges.FindRef(EDreamCityBlockadeKind::Fence), Edges.FindRef(EDreamCityBlockadeKind::Walkway)));
		TestTrue(TEXT("the crowd's walk edges along the road turning off shut across its blockade"), Edges.FindRef(EDreamCityBlockadeKind::Road) > 0);

		// What leaks still: each said.
		const TArray<FDreamCityNavLeak> Leaks = DreamCity::Navigation::FindLeaks(*Mesh, City, IsOld, 64);
		TestEqual(TEXT("Old alone, the ground running on past the city: no leak"), Leaks.Num(), 0);
		for (const FDreamCityNavLeak& Leak : Leaks)
		{
			AddInfo(FString::Printf(TEXT("leak %s -> %s: from %s, through %s, to %s, a way of %d points"), *Leak.FromRegion.ToString(), *Leak.ToRegion.ToString(),
				*Leak.From.ToCompactString(), *Leak.Gap.ToCompactString(), *Leak.To.ToCompactString(), Leak.Way.Num()));
			// None where a blockade stands: by a road turning off, or along a fence.
			for (const FDreamCityBlockade& Blockade : City.Blockades)
			{
				const FVector2D Along = FVector2D(-Blockade.Across.Y, Blockade.Across.X);
				const FVector2D Off = FVector2D(Leak.Gap) - FVector2D(Blockade.Location);
				TestFalse(FString::Printf(TEXT("no leak through the %s blockade at %s"), KindOf(Blockade.Kind), *Blockade.Location.ToCompactString()),
					FMath::Abs(Off | Along) < Blockade.Width * 0.5 - 100.0 && FMath::Abs(Off | Blockade.Across) < 150.0
					&& Leak.Gap.Z > Blockade.MinZ && Leak.Gap.Z < Blockade.MaxZ);
			}
		}

		// Every region open again: none closed, none marked, no leak.
		Zones->OpenAllZones();
		Played.Settle();
		TestTrue(TEXT("all open again: none closed, none marked"), Zones->GetClosedBlockades().IsEmpty() && BlockadeMarks(World) == 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationGatesNavTest, "DreamCityHost.Navigation.Regions.AStationsWaysOutShutWithItsRegionOrByItsNameOnTheMesh",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityStationGatesNavTest::RunTest(const FString& Parameters)
	{
		FTown Town;
		if (!MakeTown(*this, TEXT("Stations.dct"), StationTown, Town))
		{
			return false;
		}
		const UDreamCityData& City = *Town.Data;
		TMap<FDreamCityId, const FDreamCityStation*> StationOf;
		for (const FDreamCityStation& Station : City.Transit.Stations)
		{
			StationOf.Add(Station.Id, &Station);
		}
		// With no halls, a gate at the foot of each way out: of the region it lands in, and none beyond. Each said.
		int32 Gates = 0;
		for (const FDreamCityBlockade& Blockade : City.Blockades)
		{
			AddInfo(FString::Printf(TEXT("the %s blockade at %s, %s to %s, %.0f wide across %s, from %.0f to %.0f"), KindOf(Blockade.Kind), *Blockade.Location.ToCompactString(),
				*Blockade.Inside.ToString(), *Blockade.Outside.ToString(), Blockade.Width, *Blockade.Across.ToString(), Blockade.MinZ, Blockade.MaxZ));
			if (Blockade.Kind == EDreamCityBlockadeKind::Gate)
			{
				++Gates;
				TestTrue(FString::Printf(TEXT("the gate at %s a station's, in a region, none beyond"), *Blockade.Location.ToCompactString()),
					StationOf.Contains(Blockade.Way) && !Blockade.Inside.IsNone() && Blockade.Outside.IsNone());
			}
		}
		if (!TestEqual(TEXT("a gate at the foot of each of the eight ways out"), Gates, 8))
		{
			return false;
		}

		FPlayed Played(FBox2D(FVector2D(-16000.0, -15000.0), FVector2D(46000.0, 15000.0)));
		UWorld& World = *Played.World;
		ADreamCityActor* Actor = World.SpawnActor<ADreamCityActor>();
		Actor->City = Town.Data.Get();
		Actor->Redraw();
		ARecastNavMesh* Mesh = BuildMesh(World, FBox(FVector(-16500.0, -15500.0, -300.0), FVector(46500.0, 15500.0, 2000.0)));
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&World);
		if (!TestTrue(TEXT("the town's navigation mesh and the world's zones"), Mesh && Navigation && Zones))
		{
			return false;
		}

		// From the street 3 m out from the foot of each way out up to its platform: a way, but where it is closed.
		const auto Check = [&](const TCHAR* When, const TFunctionRef<bool(const FDreamCityStation&, const FDreamCityStationExit&)> Shut)
		{
			Played.Settle();
			for (const FDreamCityStation& Station : City.Transit.Stations)
			{
				for (const FDreamCityStationExit& Exit : Station.Exits)
				{
					const bool bShut = Shut(Station, Exit);
					const FString Name = FString::Printf(TEXT("%s: %s's way out at %s"), When, *Station.Name.ToString(), *Exit.Ground.ToCompactString());
					FNavLocation Street;
					FNavLocation Top;
					if (!TestTrue(*(Name + TEXT(" on the mesh")), Navigation->ProjectPointToNavigation(Exit.Ground + Exit.Facing.GetSafeNormal2D() * 300.0, Street, FVector(100.0, 100.0, 250.0), Mesh)
						&& Navigation->ProjectPointToNavigation(Exit.Top, Top, FVector(150.0, 150.0, 250.0), Mesh)))
					{
						continue;
					}
					const UNavigationPath* Path = Navigation->FindPathToLocationSynchronously(&World, Street.Location, Top.Location, nullptr);
					const bool bWhole = Path && Path->IsValid() && !Path->IsPartial();
					TestEqual(*(Name + (bShut ? TEXT(": shut, no way up") : TEXT(": open, a way up"))), bWhole, !bShut);
				}
			}
		};
		const auto RegionOfGate = [&City](const FDreamCityStationExit& Exit)
		{
			const FDreamCityBlockade* Gate = City.Blockades.FindByPredicate([&Exit](const FDreamCityBlockade& Each) { return Each.Location.Equals(Exit.Ground, 1.0); });
			return Gate ? Gate->Inside : NAME_None;
		};
		Check(TEXT("all open"), [](const FDreamCityStation&, const FDreamCityStationExit&) { return false; });

		// Middle shut by its name: its four, and no other.
		Zones->SetStationShut(TEXT("Middle"), true);
		TestEqual(TEXT("Middle shut: its four closed"), Zones->GetClosedBlockades().Num(), 4);
		Check(TEXT("Middle shut"), [](const FDreamCityStation& Station, const FDreamCityStationExit&) { return Station.Name == TEXT("Middle"); });

		// Let be again, and East shut: each landing in the east closed with it, the west's not.
		Zones->SetStationShut(TEXT("Middle"), false);
		Zones->SetOpenZones({ TEXT("West") });
		int32 East = 0;
		for (const FDreamCityBlockade& Blockade : City.Blockades)
		{
			East += Blockade.Kind == EDreamCityBlockadeKind::Gate && Blockade.Inside == TEXT("East");
			TestEqual(FString::Printf(TEXT("West alone: the %s blockade at %s closed with its regions"), KindOf(Blockade.Kind), *Blockade.Location.ToCompactString()),
				DreamCity::Regions::IsBlockadeClosed(World, Blockade.Id), Blockade.Inside == TEXT("East") || Blockade.Outside == TEXT("East"));
		}
		AddInfo(FString::Printf(TEXT("ways out landing in East: %d"), East));
		Check(TEXT("West alone"), [&RegionOfGate](const FDreamCityStation&, const FDreamCityStationExit& Exit) { return RegionOfGate(Exit) == TEXT("East"); });

		Zones->OpenAllZones();
		TestTrue(TEXT("all open again: none closed"), Zones->GetClosedBlockades().IsEmpty());
		return true;
	}
}

#endif
