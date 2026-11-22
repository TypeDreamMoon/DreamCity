// Copyright DreamMoon. All Rights Reserved.

// A city's map made ready for its navigation (Navigation.md, The map): a navigation mesh partitioned with the world, made
// again at run time only where its areas change, its tiles 8 m; bounds over the city with room round, below and above it;
// the world's navigation in chunks a cell each -- set again, not placed again, the second time; nothing set for a city of
// no bounds; and the project's configuration left as it was.

#include "DreamCityData.h"
#include "DreamCityNavigationWorld.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/ScopeExit.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNavigationWorldTests
{
	template <typename T>
	TArray<T*> AllOf(UWorld& World)
	{
		TArray<T*> Found;
		for (TActorIterator<T> It(&World); It; ++It)
		{
			Found.Add(*It);
		}
		return Found;
	}

	FString ConfiguredGeneration()
	{
		FString Value;
		GConfig->GetString(TEXT("/Script/NavigationSystem.RecastNavMesh"), TEXT("RuntimeGeneration"), Value, GEngineIni);
		return Value;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavigationWorldTest, "DreamCity.Navigation.Map.ACitysMapIsSetUpForItsPartitionedNavigation",
		EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavigationWorldTest::RunTest(const FString& Parameters)
	{
		namespace Navigation = DreamCityEditor::Navigation;
		UWorld::InitializationValues Values;
		Values.CreateWorldPartition(true);
		Values.CreateNavigation(false);
		Values.CreateAISystem(false);
		Values.ShouldSimulatePhysics(false);
		Values.AllowAudioPlayback(false);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(TEXT("/Temp/DreamCityNavigationWorld/Map")), true,
			ERHIFeatureLevel::Num, &Values);
		GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
		TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), TEXT("NavigatedCity"), RF_Transient));
		ON_SCOPE_EXIT
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
			World->GetOutermost()->SetDirtyFlag(false);
		};
		const FString ConfiguredBefore = ConfiguredGeneration();

		// A city of no bounds: nothing set.
		TestFalse(TEXT("nothing set for a city of no bounds"), Navigation::Furnish(*World, *City, 12800.0));
		TestEqual(TEXT("no navigation mesh placed"), AllOf<ARecastNavMesh>(*World).Num(), 0);
		TestEqual(TEXT("no bounds placed"), AllOf<ANavMeshBoundsVolume>(*World).Num(), 0);

		City->Bounds = FBox(FVector(-30000.0, -20000.0, -500.0), FVector(25000.0, 18000.0, 9000.0));
		if (!TestTrue(TEXT("set for a city of bounds"), Navigation::Furnish(*World, *City, 12800.0)))
		{
			return false;
		}
		const TArray<ARecastNavMesh*> Meshes = AllOf<ARecastNavMesh>(*World);
		const TArray<ANavMeshBoundsVolume*> Volumes = AllOf<ANavMeshBoundsVolume>(*World);
		if (!TestEqual(TEXT("a navigation mesh"), Meshes.Num(), 1) || !TestEqual(TEXT("one bounds"), Volumes.Num(), 1))
		{
			return false;
		}
		const ARecastNavMesh& Mesh = *Meshes[0];
		TestTrue(TEXT("partitioned with the world"), static_cast<bool>(Mesh.bIsWorldPartitioned));
		TestTrue(TEXT("made again only where its areas change"), Mesh.GetRuntimeGenerationMode() == ERuntimeGenerationType::DynamicModifiersOnly);
		TestEqual(TEXT("tiles of 8 m, sixteen to a cell"), Mesh.TileSizeUU, Navigation::TileSize);
		TestEqual(TEXT("sixteen tiles to a cell exactly"), FMath::Fmod(12800.0, static_cast<double>(Mesh.TileSizeUU)), 0.0);
		for (const FNavMeshResolutionParam& Resolution : Mesh.NavMeshResolutionParams)
		{
			TestEqual(TEXT("voxels of 20 cm"), Resolution.CellSize, Navigation::VoxelSize);
			TestEqual(TEXT("10 cm high"), Resolution.CellHeight, Navigation::VoxelHeight);
		}
		TestEqual(TEXT("a search opening enough nodes for a way across a few blocks"), Mesh.DefaultMaxSearchNodes, Navigation::SearchNodes);
		TestFalse(TEXT("the mesh loaded with the whole world"), Mesh.GetIsSpatiallyLoaded());

		const FBox Expected(City->Bounds.Min - FVector(Navigation::Margin, Navigation::Margin, Navigation::Below),
			City->Bounds.Max + FVector(Navigation::Margin, Navigation::Margin, Navigation::Above));
		const FBox Bounds = Volumes[0]->GetComponentsBoundingBox(true);
		TestTrue(TEXT("the bounds over the city, with room round, below and above"),
			Bounds.Min.Equals(Expected.Min, 1.0) && Bounds.Max.Equals(Expected.Max, 1.0));
		TestFalse(TEXT("the bounds loaded with the whole world"), Volumes[0]->GetIsSpatiallyLoaded());

		const AWorldSettings& Settings = *World->GetWorldSettings();
		TestTrue(TEXT("a chunk a cell"), Settings.NavigationDataChunkGridSize == 12800u);
		TestTrue(TEXT("the builder loading a square kilometre at a time"), Settings.NavigationDataBuilderLoadingCellSize == Navigation::BuilderLoadingSize);

		// Again, for a city grown larger: the same mesh and bounds, set so, the bounds over it as it is now.
		City->Bounds = FBox(FVector(-40000.0, -20000.0, -500.0), FVector(25000.0, 30000.0, 12000.0));
		Navigation::Furnish(*World, *City, 12800.0);
		TestTrue(TEXT("the same mesh, not another"), AllOf<ARecastNavMesh>(*World).Num() == 1 && AllOf<ARecastNavMesh>(*World)[0] == Meshes[0]);
		TestTrue(TEXT("the same bounds, not another"), AllOf<ANavMeshBoundsVolume>(*World).Num() == 1 && AllOf<ANavMeshBoundsVolume>(*World)[0] == Volumes[0]);
		const FBox Grown = Volumes[0]->GetComponentsBoundingBox(true);
		TestTrue(TEXT("the bounds over the city as it is now"),
			Grown.Min.Equals(City->Bounds.Min - FVector(Navigation::Margin, Navigation::Margin, Navigation::Below), 1.0)
			&& Grown.Max.Equals(City->Bounds.Max + FVector(Navigation::Margin, Navigation::Margin, Navigation::Above), 1.0));

		TestEqual(TEXT("the project's configuration as it was"), ConfiguredGeneration(), ConfiguredBefore);
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
