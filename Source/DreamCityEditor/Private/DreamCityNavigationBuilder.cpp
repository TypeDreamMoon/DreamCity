// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavigationBuilder.h"

#include "AI/NavigationSystemBase.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityNavigationWorld.h"
#include "DreamCityNavMarks.h"
#include "EditorBuildUtils.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "Hash/xxhash.h"
#include "ISourceControlModule.h"
#include "ISourceControlProvider.h"
#include "Logging/MessageLog.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "SourceControlHelpers.h"
#include "StaticMeshCompiler.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "WorldPartition/LoaderAdapter/LoaderAdapterShape.h"
#include "WorldPartition/NavigationData/NavigationDataChunkActor.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDescInstance.h"
#include "WorldPartition/WorldPartitionHandle.h"
#include "WorldPartition/WorldPartitionHelpers.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(DreamCityNavigationBuilder)

#define LOCTEXT_NAMESPACE "DreamCityNavigationBuilder"

namespace DreamCityNavigationBuilderPrivate
{
	/** What a chunk actor's tag of its fingerprint starts with, and its tag of the settings it was built by. */
	const TCHAR* const TagPrefix = TEXT("DreamCityNavigation_");
	const TCHAR* const SettingsTagPrefix = TEXT("DreamCitySettings_");

	/** How a chunk's fingerprint is made: made otherwise, every chunk is built again. */
	constexpr uint32 FingerprintFormat = 1;

	/** A chunk of a grid of GridSize, in plan, at every height. */
	FBox ChunkBox(const FIntPoint& Chunk, const double GridSize)
	{
		return FBox(FVector(Chunk.X * GridSize, Chunk.Y * GridSize, -HALF_WORLD_MAX), FVector((Chunk.X + 1) * GridSize, (Chunk.Y + 1) * GridSize, HALF_WORLD_MAX));
	}

	/** The first navigation mesh of World partitioned with it. */
	ARecastNavMesh* PartitionedMesh(UWorld& World)
	{
		for (TActorIterator<ARecastNavMesh> It(&World); It; ++It)
		{
			if (It->bIsWorldPartitioned)
			{
				return *It;
			}
		}
		return nullptr;
	}

	/** Sixteen hexadecimal digits back into a number; 0 for anything else. */
	uint64 FromHex(const FString& Text)
	{
		return Text.Len() == 16 ? FCString::Strtoui64(*Text, nullptr, 16) : 0;
	}

	/** A tag of Prefix and sixteen hexadecimal digits, and the number the first such of Tags keeps. */
	FName TagOf(const TCHAR* const Prefix, const uint64 Value)
	{
		return FName(*FString::Printf(TEXT("%s%016llx"), Prefix, Value));
	}

	TOptional<uint64> TaggedOf(const TConstArrayView<FName> Tags, const TCHAR* const Prefix)
	{
		for (const FName& Tag : Tags)
		{
			const FString Text = Tag.ToString();
			if (Text.StartsWith(Prefix))
			{
				return FromHex(Text.RightChop(FCString::Strlen(Prefix)));
			}
		}
		return {};
	}

	/** What a build of a map's navigation finds: the chunks its cities' cells want and their fingerprints, each chunk actor's
	 *  fingerprint and settings, and the chunk actors that go. */
	struct FChunkPlan
	{
		int32 Cells = 0;
		TMap<FIntPoint, uint64> Wanted;
		TMap<FIntPoint, DreamCityEditor::Navigation::FChunkBuilt> Had;
		TArray<FGuid> LetGo;
	};

	/** The settings of a Recast navigation mesh that shape its tiles, by name: its voxels and tiles, its agent, how its regions
	 *  and polygons are made and what is filtered. What only says how fast or how much at once it builds, and what is worked out
	 *  from these, is not among them: an editor and a builder set those each its own way. A name the engine has not is passed
	 *  over. */
	const TCHAR* const TileShapingSettings[] = {
		TEXT("NavMeshResolutionParams"), TEXT("TileSizeUU"), TEXT("NavMeshOriginOffset"),
		TEXT("AgentRadius"), TEXT("AgentHeight"), TEXT("AgentMaxSlope"),
		TEXT("MinRegionArea"), TEXT("MergeRegionSize"), TEXT("MaxSimplificationError"), TEXT("SimplificationElevationRatio"),
		TEXT("LedgeSlopeFilterMode"), TEXT("RegionPartitioning"), TEXT("LayerPartitioning"), TEXT("RegionChunkSplits"), TEXT("LayerChunkSplits"),
		TEXT("bSortNavigationAreasByCost"), TEXT("bGenerateNavLinks"), TEXT("NavLinkJumpConfigs"), TEXT("bPerformVoxelFiltering"),
		TEXT("bMarkLowHeightAreas"), TEXT("bUseExtraTopCellWhenMarkingAreas"), TEXT("bFilterLowSpanSequences"), TEXT("bFilterLowSpanFromTileCache"),
	};

	/** What Partition's descriptors say of its cells and chunks, nothing loaded; with bAsLoaded, a cell loaded as it is in
	 *  memory, since a bake changed it. */
	FChunkPlan PlanOf(UWorldPartition& Partition, const double GridSize, const bool bAsLoaded)
	{
		using namespace DreamCityEditor::Navigation;
		FChunkPlan Plan;
		TArray<FCellRecord> Cells;
		FWorldPartitionHelpers::ForEachActorDescInstance<ADreamCityCellActor>(&Partition, [&Cells, bAsLoaded](const FWorldPartitionActorDescInstance* Desc)
		{
			if (const ADreamCityCellActor* Loaded = bAsLoaded ? Cast<ADreamCityCellActor>(Desc->GetActor()) : nullptr)
			{
				Cells.Add({ FVector2D(Loaded->GetActorLocation()), Loaded->NavigationFrom });
				return true;
			}
			FName Value;
			Cells.Add({ FVector2D(Desc->GetActorTransform().GetLocation()),
				Desc->GetProperty(DreamCity::NavigationActorDescProperty(), &Value) ? FromHex(Value.ToString()) : 0 });
			return true;
		});
		Plan.Cells = Cells.Num();
		Plan.Wanted = ChunkFingerprints(Cells, GridSize);
		FWorldPartitionHelpers::ForEachActorDescInstance<ANavigationDataChunkActor>(&Partition, [&Plan, GridSize](const FWorldPartitionActorDescInstance* Desc)
		{
			const FIntPoint Chunk = ChunkAt(FVector2D(Desc->GetActorTransform().GetLocation()), GridSize);
			// A chunk no city's cell is in, or a second actor of a chunk, goes.
			if (!Plan.Wanted.Contains(Chunk) || Plan.Had.Contains(Chunk))
			{
				Plan.LetGo.Add(Desc->GetGuid());
				return true;
			}
			Plan.Had.Add(Chunk, { ChunkFingerprintOf(Desc->GetTags()).Get(0), SettingsOf(Desc->GetTags()).Get(0) });
			return true;
		});
		return Plan;
	}

	/** Packages of chunk actors built or let go of: saved where they still hold an actor, deleted where they hold none --
	 *  after Unload has let go of what was loaded, whose files may be held open till then. */
	bool SaveOrDelete(UWorldPartition& Partition, const TSet<UPackage*>& Packages, FPackageSourceControlHelper& PackageHelper, const TFunctionRef<void()> Unload)
	{
		TArray<UPackage*> Save;
		TArray<UPackage*> Delete;
		for (UPackage* Package : Packages)
		{
			if (!Package || !Package->IsDirty())
			{
				continue;
			}
			if (!UPackage::IsEmptyPackage(Package))
			{
				Save.Add(Package);
			}
			else if (IPlatformFile::GetPlatformPhysical().FileExists(*SourceControlHelpers::PackageFilename(Package->GetName())))
			{
				Delete.Add(Package);
			}
		}
		if (!Save.IsEmpty() && !UWorldPartitionBuilder::SavePackages(Save, PackageHelper))
		{
			return false;
		}
		Unload();
		// Their loaders let go of their files first, or Windows will not delete them: the builder's own DeletePackages goes by
		// name and does not.
		for (UPackage* Package : Delete)
		{
			ResetLoaders(Package);
		}
		// A chunk actor's file that will not go is said, not fatal: it holds no tile, and the next build lets it go again.
		if (!Delete.IsEmpty() && !UWorldPartitionBuilder::DeletePackages(Delete, PackageHelper, /*bErrorsAsWarnings=*/true))
		{
			UE_LOG(LogDreamCity, Warning, TEXT("Some of %d chunk actors that hold no tile could not be deleted: they go at the next build"), Delete.Num());
		}
		// Told only after the save, as the engine's builder does: else the partition may look for what was deleted.
		for (UPackage* Package : Delete)
		{
			if (!IPlatformFile::GetPlatformPhysical().FileExists(*SourceControlHelpers::PackageFilename(Package->GetName())))
			{
				Partition.OnPackageDeleted(Package);
			}
		}
		UPackage::WaitForAsyncFileWrites();
		return true;
	}
}

namespace DreamCityEditor::Navigation
{
	uint64 SettingsFingerprint(const ARecastNavMesh& Mesh)
	{
		using namespace DreamCityNavigationBuilderPrivate;
		FXxHash64Builder Hash;
		Hash.Update(&FingerprintFormat, sizeof(FingerprintFormat));
		for (const TCHAR* const Name : TileShapingSettings)
		{
			if (const FProperty* Property = Mesh.GetClass()->FindPropertyByName(Name))
			{
				FString Value = FString(Name) + TEXT("=");
				Property->ExportTextItem_InContainer(Value, &Mesh, nullptr, nullptr, PPF_None);
				Hash.Update(*Value, Value.Len() * sizeof(TCHAR));
			}
		}
		// Made again at run time or not: the tiles kept with their cached layers, or without.
		const uint8 Generation = static_cast<uint8>(Mesh.GetRuntimeGenerationMode());
		Hash.Update(&Generation, sizeof(Generation));
		return Hash.Finalize().Hash;
	}

	FIntPoint ChunkAt(const FVector2D& Point, const double GridSize)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / GridSize), FMath::FloorToInt32(Point.Y / GridSize));
	}

	TMap<FIntPoint, uint64> ChunkFingerprints(const TConstArrayView<FCellRecord> Cells, const double GridSize)
	{
		using namespace DreamCityNavigationBuilderPrivate;
		TMap<FIntPoint, TArray<const FCellRecord*>> ByChunk;
		for (const FCellRecord& Cell : Cells)
		{
			ByChunk.FindOrAdd(ChunkAt(Cell.Location, GridSize)).Add(&Cell);
		}
		for (TPair<FIntPoint, TArray<const FCellRecord*>>& Chunk : ByChunk)
		{
			Chunk.Value.Sort([](const FCellRecord& A, const FCellRecord& B) { return A.Location.X != B.Location.X ? A.Location.X < B.Location.X : A.Location.Y < B.Location.Y; });
		}
		TMap<FIntPoint, uint64> Out;
		for (const TPair<FIntPoint, TArray<const FCellRecord*>>& Chunk : ByChunk)
		{
			FXxHash64Builder Hash;
			Hash.Update(&FingerprintFormat, sizeof(FingerprintFormat));
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const TArray<const FCellRecord*>* Near = ByChunk.Find(Chunk.Key + FIntPoint(X, Y));
					const int32 Count = Near ? Near->Num() : 0;
					Hash.Update(&Count, sizeof(Count));
					for (int32 Index = 0; Index < Count; ++Index)
					{
						const FCellRecord& Cell = *(*Near)[Index];
						Hash.Update(&Cell.Location, sizeof(Cell.Location));
						Hash.Update(&Cell.Fingerprint, sizeof(Cell.Fingerprint));
					}
				}
			}
			Out.Add(Chunk.Key, Hash.Finalize().Hash);
		}
		return Out;
	}

	FName ChunkTag(const uint64 Fingerprint)
	{
		return DreamCityNavigationBuilderPrivate::TagOf(DreamCityNavigationBuilderPrivate::TagPrefix, Fingerprint);
	}

	TOptional<uint64> ChunkFingerprintOf(const TConstArrayView<FName> Tags)
	{
		return DreamCityNavigationBuilderPrivate::TaggedOf(Tags, DreamCityNavigationBuilderPrivate::TagPrefix);
	}

	FName SettingsTag(const uint64 Settings)
	{
		return DreamCityNavigationBuilderPrivate::TagOf(DreamCityNavigationBuilderPrivate::SettingsTagPrefix, Settings);
	}

	TOptional<uint64> SettingsOf(const TConstArrayView<FName> Tags)
	{
		return DreamCityNavigationBuilderPrivate::TaggedOf(Tags, DreamCityNavigationBuilderPrivate::SettingsTagPrefix);
	}

	TArray<FIntPoint> ChunksToBuild(const TMap<FIntPoint, uint64>& Wanted, const TMap<FIntPoint, FChunkBuilt>& Had, const TOptional<uint64> Settings, const bool bAll)
	{
		TArray<FIntPoint> Out;
		for (const TPair<FIntPoint, uint64>& Chunk : Wanted)
		{
			const FChunkBuilt* Before = Had.Find(Chunk.Key);
			if (bAll || !Before || Before->Fingerprint != Chunk.Value || (Settings.IsSet() && Before->Settings != Settings.GetValue()))
			{
				Out.Add(Chunk.Key);
			}
		}
		return Out;
	}

	int32 StaleChunks(UWorld& World)
	{
		using namespace DreamCityNavigationBuilderPrivate;
		UWorldPartition* Partition = World.GetWorldPartition();
		const double GridSize = World.GetWorldSettings()->NavigationDataChunkGridSize;
		if (!Partition || !PartitionedMesh(World) || GridSize < 1.0)
		{
			return 0;
		}
		// The cells as they are now against what each chunk was built from; not the settings, which only a navigation system
		// sets as a build has them.
		const FChunkPlan Plan = PlanOf(*Partition, GridSize, /*bAsLoaded=*/true);
		return ChunksToBuild(Plan.Wanted, Plan.Had, {}, /*bAll=*/false).Num() + Plan.LetGo.Num();
	}

	void BuildFromEditor(ADreamCityActor& Actor)
	{
		FMessageLog Log(TEXT("DreamCity"));
		UWorld* World = Actor.GetWorld();
		if (!World || !World->IsPartitionedWorld() || !Actor.City)
		{
			Log.Error(LOCTEXT("NotPartitioned", "Build Navigation wants a city baked into a partitioned map's cells: bake it first"));
			Log.Open();
			return;
		}
		if (!Furnish(*World, *Actor.City, FDreamCityBakeOptions().CellSize))
		{
			Log.Error(FText::Format(LOCTEXT("NoBounds", "{0} has no bounds: no navigation is built for it"), FText::FromString(Actor.City->City)));
			Log.Open();
			return;
		}
		const FString Map = World->GetPackage()->GetName();
		const FString Project = FPaths::IsProjectFilePathSet() ? FPaths::GetProjectFilePath() : FString(FApp::GetProjectName());
		const FString Arguments = FString::Printf(TEXT("\"%s\" -run=WorldPartitionBuilderCommandlet %s -Builder=DreamCityNavigationBuilder -log=DreamCityNavigation.log -SCCProvider=%s"),
			*Project, *Map, *ISourceControlModule::Get().GetProvider().GetName().ToString());
		FEditorBuildUtils::RunWorldPartitionBuilder(Map, LOCTEXT("Building", "Building the city's navigation..."), LOCTEXT("Cancelled", "Building the city's navigation was cancelled"),
			LOCTEXT("Failed", "The city's navigation could not be built: see DreamCityNavigation.log in the project's Saved/Logs"), Arguments);
	}
}

UDreamCityNavigationBuilder::UDreamCityNavigationBuilder(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

bool UDreamCityNavigationBuilder::RunInternal(UWorld* World, const FCellInfo& InCellInfo, FPackageSourceControlHelper& PackageHelper)
{
	using namespace DreamCityNavigationBuilderPrivate;
	using namespace DreamCityEditor::Navigation;
	const double Started = FPlatformTime::Seconds();
	UWorldPartition* Partition = World ? World->GetWorldPartition() : nullptr;
	if (!Partition)
	{
		UE_LOG(LogDreamCity, Error, TEXT("Dream City's navigation is built in a partitioned map only"));
		return false;
	}
	FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::EditorWorldPartitionBuildMode);
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	ARecastNavMesh* Mesh = PartitionedMesh(*World);
	const double GridSize = World->GetWorldSettings()->NavigationDataChunkGridSize;
	if (!Navigation || !Mesh || GridSize < 1.0)
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s is not set for a city's navigation (no navigation mesh partitioned with it): compile its city into it with -NavMesh first"),
			*World->GetPackage()->GetName());
		return false;
	}
	const double Overlap = FNavigationSystem::GetWorldPartitionNavigationDataBuilderOverlap(*World);

	// Each city's cells and each chunk actor there is, from their descriptors, nothing loaded.
	// Its settings as the navigation system has set them: an editor's, not set by one, may differ.
	const uint64 Settings = SettingsFingerprint(*Mesh);
	const FChunkPlan Plan = PlanOf(*Partition, GridSize, /*bAsLoaded=*/false);
	const TMap<FIntPoint, uint64>& Wanted = Plan.Wanted;
	const TArray<FGuid>& LetGo = Plan.LetGo;
	const bool bAll = HasParam(TEXT("All"));
	const TArray<FIntPoint> Build = ChunksToBuild(Wanted, Plan.Had, Settings, bAll);
	UE_LOG(LogDreamCity, Display, TEXT("Navigation of %s: %d chunks of %d cells, %d to build%s, %d to let go of; chunks %.0f cm, built %.0f cm round, settings %016llx"),
		*World->GetPackage()->GetName(), Wanted.Num(), Plan.Cells, Build.Num(), bAll ? TEXT(" (all)") : TEXT(""), LetGo.Num(), GridSize, Overlap, Settings);

	// What is built, a square of chunks at a time -- as many across as the map's builder loads (NavigationDataBuilderLoadingCellSize) --
	// with only those of its chunks to build, and what stands within the overlap round them, loaded: from the lowest of the
	// navigation's bounds to the highest, as the engine's builder loads from the world's lowest to its highest.
	const int32 Span = FMath::Max(1, FMath::FloorToInt32(World->GetWorldSettings()->NavigationDataBuilderLoadingCellSize / GridSize));
	FBox Heights(ForceInit);
	for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
	{
		Heights += It->GetComponentsBoundingBox(true);
	}
	if (!Heights.IsValid)
	{
		Heights = Partition->GetEditorWorldBounds();
	}
	TMap<FIntPoint, TArray<FIntPoint>> Squares;
	for (const FIntPoint& Chunk : Build)
	{
		Squares.FindOrAdd(FIntPoint(FMath::FloorToInt32(double(Chunk.X) / Span), FMath::FloorToInt32(double(Chunk.Y) / Span))).Add(Chunk);
	}
	int32 Built = 0;
	int32 Empty = 0;
	int32 Unlinked = 0;
	FVector FirstUnlinked = FVector::ZeroVector;
	for (const TPair<FIntPoint, TArray<FIntPoint>>& Square : Squares)
	{
		FBox Load(ForceInit);
		for (const FIntPoint& Chunk : Square.Value)
		{
			Load += ChunkBox(Chunk, GridSize);
		}
		Load = Load.ExpandBy(FVector(Overlap, Overlap, 0.0));
		Load.Min.Z = Heights.Min.Z;
		Load.Max.Z = Heights.Max.Z;
		TUniquePtr<FLoaderAdapterShape> Loaded = MakeUnique<FLoaderAdapterShape>(World, Load, TEXT("Dream City navigation"));
		Loaded->Load();
		FWorldPartitionHelpers::FakeEngineTick(World);
		FStaticMeshCompilingManager::Get().FinishAllCompilation();
		// The navigation set up again with what is loaded now, as the engine's builder does before each build.
		FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::EditorWorldPartitionBuildMode);
		Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		Navigation->SetBuildBounds(Load);
		FNavigationSystem::Build(*World);

		// Each lift's ends on what was built, as its link finds them (DCF1007): a lift whose end is on no floor of the mesh
		// links nothing. Each lift once, in the square of the chunk its one end is in.
		if (const ANavigationData* Floors = Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate))
		{
			const FNavigationLink Snap;
			const FVector Extent(Snap.SnapRadius, Snap.SnapRadius, Snap.SnapHeight);
			const TSet<FIntPoint> Here(Square.Value);
			for (TActorIterator<ADreamCityCellActor> It(World); It; ++It)
			{
				for (const UDreamCityCellNavComponent* Component : It->Navigation)
				{
					for (int32 Each = 0; Component && Each < Component->Links.Num(); ++Each)
					{
						const FDreamCityNavLink& Link = Component->Links[Each];
						if (!Here.Contains(ChunkAt(FVector2D(Link.Left), GridSize)))
						{
							continue;
						}
						for (const FVector& End : { Link.Left, Link.Right })
						{
							FNavLocation On;
							if (!Floors->ProjectPoint(End, On, Extent) && Unlinked++ == 0)
							{
								FirstUnlinked = End;
							}
						}
					}
				}
			}
		}

		TMap<FIntPoint, ANavigationDataChunkActor*> Actors;
		for (TActorIterator<ANavigationDataChunkActor> It(World); It; ++It)
		{
			Actors.Add(ChunkAt(FVector2D(It->GetActorLocation()), GridSize), *It);
		}
		TSet<UPackage*> Packages;
		for (const FIntPoint& Chunk : Square.Value)
		{
			const FBox Box = ChunkBox(Chunk, GridSize);
			// Shrunk 1 cm, so a tile on the chunk's edge is the one chunk's only.
			const FBox Query = Box.ExpandBy(FVector(-1.0, -1.0, 0.0));
			ANavigationDataChunkActor* Actor = Actors.FindRef(Chunk);
			if (Actor)
			{
				Actor->Modify();
				Actor->GetMutableNavDataChunk().Empty();
			}
			else
			{
				FActorSpawnParameters Spawn;
				Spawn.bDeferConstruction = true;
				Spawn.bCreateActorPackage = true;
				Actor = World->SpawnActor<ANavigationDataChunkActor>(Spawn);
				Actor->SetGridSize(static_cast<uint32>(GridSize));
				Actor->SetActorLocation(FVector(Box.GetCenter().X, Box.GetCenter().Y, 0.0));
				Actor->SetActorLabel(FString::Printf(TEXT("NavDataChunkActor_%s_%d_%d"), *FPackageName::GetShortName(World->GetPackage()), Chunk.X, Chunk.Y));
			}
			FBox Tiles(ForceInit);
			Actor->CollectNavData(Query, Tiles);
			Packages.Add(Actor->GetPackage());
			if (Actor->GetNavDataChunk().IsEmpty() || !Tiles.IsValid)
			{
				// No tile in it: no actor for it.
				World->DestroyActor(Actor);
				++Empty;
				continue;
			}
			Actor->SetDataChunkActorBounds(FBox(FVector(Query.Min.X, Query.Min.Y, Tiles.Min.Z), FVector(Query.Max.X, Query.Max.Y, Tiles.Max.Z)).ExpandBy(FVector(0.0, 0.0, 1.0)));
			Actor->Tags.RemoveAll([](const FName& Tag) { return Tag.ToString().StartsWith(TagPrefix) || Tag.ToString().StartsWith(SettingsTagPrefix); });
			Actor->Tags.Add(ChunkTag(Wanted[Chunk]));
			Actor->Tags.Add(SettingsTag(Settings));
			Actor->MarkPackageDirty();
			++Built;
		}
		if (!SaveOrDelete(*Partition, Packages, PackageHelper, [&Loaded] { Loaded.Reset(); }))
		{
			UE_LOG(LogDreamCity, Error, TEXT("The navigation's chunks round %s could not be saved"), *Load.GetCenter().ToString());
			return false;
		}
		if (FWorldPartitionHelpers::ShouldCollectGarbage())
		{
			FWorldPartitionHelpers::DoCollectGarbage();
		}
	}

	// And the chunks no city holds any more.
	TSet<UPackage*> Gone;
	TArray<FWorldPartitionReference> GoneReferences;
	for (const FGuid& Guid : LetGo)
	{
		FWorldPartitionReference& Reference = GoneReferences.Emplace_GetRef(Partition, Guid);
		if (AActor* Actor = Reference.GetActor())
		{
			Gone.Add(Actor->GetPackage());
			World->DestroyActor(Actor);
		}
	}
	if (!SaveOrDelete(*Partition, Gone, PackageHelper, [&GoneReferences] { GoneReferences.Empty(); }))
	{
		UE_LOG(LogDreamCity, Error, TEXT("The navigation's chunks no city holds could not be deleted"));
		return false;
	}
	if (Unlinked > 0)
	{
		UE_LOG(LogDreamCity, Warning, TEXT("DCF1007: %d ends of the lifts of %s are on no floor of its navigation, the first at %s: those lifts link nothing"),
			Unlinked, *World->GetPackage()->GetName(), *FirstUnlinked.ToCompactString());
	}
	UE_LOG(LogDreamCity, Display, TEXT("Navigation of %s built: %d chunks built, %d of them empty and gone, %d unchanged, %d let go of, in %.1f s"),
		*World->GetPackage()->GetName(), Built, Empty, Wanted.Num() - Build.Num(), LetGo.Num(), FPlatformTime::Seconds() - Started);
	return true;
}

#undef LOCTEXT_NAMESPACE
