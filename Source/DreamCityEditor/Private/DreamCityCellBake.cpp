// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCellBake.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityHandEdits.h"
#include "DreamCityLog.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshAttributes.h"
#include "UObject/Linker.h"
#include "UObject/Package.h"
#include "WorldPartition/HLOD/HLODLayer.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionHelpers.h"

namespace DreamCityCellBakePrivate
{
	const TCHAR* const FallbackMaterial = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** "/Game/Kit/SM_Wall" names the asset "/Game/Kit/SM_Wall.SM_Wall". */
	FString ObjectPathOf(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}

	template <typename T>
	T* LoadQuietly(const FString& Path)
	{
		return Path.IsEmpty() ? nullptr : LoadObject<T>(nullptr, *ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	UMaterialInterface* MaterialOf(const FDreamCitySurfaceMesh& Surface)
	{
		UMaterialInterface* Material = LoadQuietly<UMaterialInterface>(DreamCity::SurfaceMaterialPath(Surface));
		return Material ? Material : LoadObject<UMaterialInterface>(nullptr, FallbackMaterial);
	}

	/** "SM_Cell_m3_5" for the cell (-3, 5): package names keep to letters, digits and underscores. */
	FString CellName(const FIntPoint& Cell)
	{
		const auto Part = [](const int32 Value) { return Value < 0 ? FString::Printf(TEXT("m%d"), -Value) : FString::FromInt(Value); };
		return FString::Printf(TEXT("SM_Cell_%s_%s"), *Part(Cell.X), *Part(Cell.Y));
	}

	/** The asset's package, loaded when it is on disk, made otherwise. */
	UPackage* PackageAt(const FString& Path)
	{
		if (FPackageName::DoesPackageExist(Path))
		{
			if (UPackage* Loaded = LoadPackage(nullptr, *Path, LOAD_None))
			{
				return Loaded;
			}
		}
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		return Package;
	}

	/**
	 * Writes a cell's surfaces into a static mesh asset, relative to Origin: a section per surface, its material the
	 * one the surface asks for. Normals are left to the build; collision is the mesh itself, so the streets can be
	 * walked on.
	 */
	UStaticMesh* WriteSurfaces(const FString& Path, TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FVector& Origin)
	{
		const FString Name = FPackageName::GetShortName(Path);
		UPackage* Package = PackageAt(Path);
		UStaticMesh* Mesh = FindObject<UStaticMesh>(Package, *Name);
		if (!Mesh)
		{
			Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		}
		Mesh->PreEditChange(nullptr);

		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		UVs.SetNumChannels(1);
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		TArray<FStaticMaterial> Materials;
		const FVector3f Offset(Origin);
		for (int32 Section = 0; Section < Surfaces.Num(); ++Section)
		{
			const FDreamCitySurfaceMesh& Surface = Surfaces[Section];
			const FPolygonGroupID Group = Description.CreatePolygonGroup();
			const FName Slot(*FString::Printf(TEXT("%s_%d"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Surface.Kind)), Section));
			SlotNames[Group] = Slot;
			Materials.Emplace(MaterialOf(Surface), Slot, Slot);
			TArray<FVertexID> Vertices;
			Vertices.Reserve(Surface.Positions.Num());
			for (const FVector3f& Position : Surface.Positions)
			{
				const FVertexID Vertex = Description.CreateVertex();
				Positions[Vertex] = Position - Offset;
				Vertices.Add(Vertex);
			}
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				// The asset winds (b - a) x (c - a) out; a static mesh, left-handed, takes (c - a) x (b - a).
				const int32 Corners[3] = { Surface.Indices[Index], Surface.Indices[Index + 2], Surface.Indices[Index + 1] };
				TArray<FVertexInstanceID, TFixedAllocator<3>> Instances;
				for (const int32 Corner : Corners)
				{
					const FVertexInstanceID Instance = Description.CreateVertexInstance(Vertices[Corner]);
					// Texture coordinates in metres.
					UVs.Set(Instance, 0, Surface.UVs.IsValidIndex(Corner) ? Surface.UVs[Corner] * 0.01f : FVector2f::ZeroVector);
					Instances.Add(Instance);
				}
				Description.CreateTriangle(Group, Instances);
			}
		}

		Mesh->GetStaticMaterials() = Materials;
		if (Mesh->GetNumSourceModels() == 0)
		{
			Mesh->SetNumSourceModels(1);
		}
		FStaticMeshSourceModel& Source = Mesh->GetSourceModel(0);
		Source.BuildSettings.bRecomputeNormals = true;
		Source.BuildSettings.bRecomputeTangents = true;
		Source.BuildSettings.bUseMikkTSpace = true;
		Source.BuildSettings.bGenerateLightmapUVs = false;
		Mesh->CreateMeshDescription(0, MoveTemp(Description));
		Mesh->CommitMeshDescription(0);
		Mesh->CreateBodySetup();
		Mesh->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
		Mesh->Build(true);
		Mesh->PostEditChange();
		Mesh->MarkPackageDirty();
		return Mesh;
	}

	/** Deletes an asset's package, or an actor's of a partitioned world: unloaded, and its file removed. */
	void DeleteAsset(const FString& Path)
	{
		if (UPackage* Package = FindPackage(nullptr, *Path))
		{
			FAssetRegistryModule::PackageDeleted(Package);
			// A package read from disk holds its file open until its loader lets go; the file cannot go before then.
			ResetLoaders(Package);
			ForEachObjectWithPackage(Package, [](UObject* Object)
			{
				Object->ClearFlags(RF_Public | RF_Standalone);
				Object->MarkAsGarbage();
				return true;
			});
			Package->ClearDirtyFlag();
			Package->MarkAsGarbage();
		}
		FString Filename;
		if (FPackageName::DoesPackageExist(Path, &Filename))
		{
			IFileManager::Get().Delete(*Filename, false, true);
		}
	}

	/**
	 * Marks the materials an instanced mesh is drawn with for instanced meshes, as the editor does when it first draws
	 * one, so the mark is saved with the bake. A material made for meshes placed one by one -- a pack's, say -- may not
	 * carry it, and a game draws an instanced mesh of one with the engine's default material.
	 */
	void MarkForInstancing(UInstancedStaticMeshComponent& Component)
	{
		for (int32 Slot = 0; Slot < Component.GetNumMaterials(); ++Slot)
		{
			const UMaterialInterface* Material = Component.GetMaterial(Slot);
			UMaterial* Base = Material ? const_cast<UMaterialInterface*>(Material)->GetMaterial() : nullptr;
			if (Base && !Base->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
			{
				Base->SetMaterialUsage(MATUSAGE_InstancedStaticMeshes);
				if (!Base->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes))
				{
					UE_LOG(LogDreamCity, Warning, TEXT("%s is not marked for instanced meshes and could not be: a game draws %s with the default material"),
						*Base->GetPathName(), *Component.GetStaticMesh()->GetPathName());
				}
			}
		}
	}

	/** Sets an actor's pieces to these: an instanced mesh per mesh and materials, reused when both are the same. */
	void SetPieces(AActor& Actor, TArray<FDreamCityCellPieces>& Pieces, TConstArrayView<FDreamCityInstanceGroup> Groups)
	{
		TArray<FDreamCityCellPieces> Old = MoveTemp(Pieces);
		Pieces.Reset();
		for (const FDreamCityInstanceGroup& Group : Groups)
		{
			UStaticMesh* Mesh = Group.Mesh.IsEmpty() ? LoadObject<UStaticMesh>(nullptr, BoxMesh) : LoadQuietly<UStaticMesh>(Group.Mesh);
			if (!Mesh)
			{
				continue;
			}
			const int32 Reused = Old.IndexOfByPredicate([&Group](const FDreamCityCellPieces& Pieces) { return Pieces.Mesh == Group.Mesh && Pieces.Materials == Group.Materials && Pieces.Component; });
			UInstancedStaticMeshComponent* Component = nullptr;
			if (Reused != INDEX_NONE)
			{
				Component = Old[Reused].Component;
				Old.RemoveAtSwap(Reused);
				Component->ClearInstances();
			}
			else
			{
				Component = NewObject<UInstancedStaticMeshComponent>(&Actor, MakeUniqueObjectName(&Actor, UInstancedStaticMeshComponent::StaticClass(), TEXT("Pieces")), RF_Transactional);
				Component->SetMobility(EComponentMobility::Static);
				Component->SetupAttachment(Actor.GetRootComponent());
				Actor.AddInstanceComponent(Component);
				Component->RegisterComponent();
			}
			Component->SetStaticMesh(Mesh);
			if (Group.Mesh.IsEmpty())
			{
				Component->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr, FallbackMaterial));
			}
			DreamCity::ApplyMaterials(*Component, Group.Materials);
			MarkForInstancing(*Component);
			Component->AddInstances(Group.Transforms, false, true);
			DreamCity::ApplyTints(*Component, 0, Group.Tints);
			FDreamCityCellPieces& Added = Pieces.AddDefaulted_GetRef();
			Added.Component = Component;
			Added.Mesh = Group.Mesh;
			Added.Materials = Group.Materials;
			Added.Instances = Group.Instances;
			Added.Lots = Group.Lots;
			Added.Baked = Group.Transforms;
			Added.Tints = Group.Tints;
		}
		for (const FDreamCityCellPieces& Unused : Old)
		{
			if (Unused.Component)
			{
				Actor.RemoveInstanceComponent(Unused.Component);
				Unused.Component->DestroyComponent();
			}
		}
	}
}

namespace DreamCityEditor
{
	using namespace DreamCityCellBakePrivate;

	void BakeCells(UWorld& World, UDreamCityData& Data, const FDreamCityBakeOptions& Options, FDreamCityBakeResult& Result)
	{
		const FString CityPath = Data.GetOutermost()->GetName();

		// In a partitioned world, the city's cell and lot actors are loaded first, so they are found.
		if (UWorldPartition* Partition = World.GetWorldPartition())
		{
			const auto Load = [Partition, &Result](const FWorldPartitionActorDescInstance* Desc)
			{
				Result.Loaded.Emplace(Partition, Desc->GetGuid());
				return true;
			};
			FWorldPartitionHelpers::ForEachActorDescInstance<ADreamCityCellActor>(Partition, Load);
			FWorldPartitionHelpers::ForEachActorDescInstance<ADreamCityLotActor>(Partition, Load);
		}
		// Hand edits are kept, reverted or let go of before a bake writes over them.
		Result.HandEdits = DreamCity::HandEdits::Find(World, CityPath).Num();
		if (Result.HandEdits > 0 && !Options.bDiscardHandEdits)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s has %d hand edits in its cells: adopt, revert or let go of them first; nothing is baked"), *Data.City, Result.HandEdits);
			return;
		}

		TMap<FIntPoint, ADreamCityCellActor*> Existing;
		for (TActorIterator<ADreamCityCellActor> It(&World); It; ++It)
		{
			if (It->City == CityPath)
			{
				Existing.Add(It->Cell, *It);
			}
		}

		const TArray<FDreamCityCell> Cells = Data.SplitIntoCells(Options.CellSize);
		for (const FDreamCityCell& Cell : Cells)
		{
			const FVector Origin((Cell.Cell.X + 0.5) * Options.CellSize, (Cell.Cell.Y + 0.5) * Options.CellSize, 0.0);
			ADreamCityCellActor* Actor = nullptr;
			if (ADreamCityCellActor** Found = Existing.Find(Cell.Cell))
			{
				Actor = *Found;
				Existing.Remove(Cell.Cell);
				Actor->Modify();
				Actor->SetActorLocation(Origin);
			}
			else
			{
				Actor = World.SpawnActor<ADreamCityCellActor>(Origin, FRotator::ZeroRotator);
				Actor->City = CityPath;
				Actor->Cell = Cell.Cell;
				++Result.Added;
			}
#if WITH_EDITOR
			Actor->SetActorLabel(FString::Printf(TEXT("%s_%s"), *Data.City, *CellName(Cell.Cell).RightChop(3)));
			Actor->SetFolderPath(*FString::Printf(TEXT("%s/Cells"), *Data.City));
			Actor->SetHLODLayer(Options.HLODLayer);
#endif
			UStaticMesh* Surfaces = Cell.Surfaces.IsEmpty() ? nullptr : WriteSurfaces(FString::Printf(TEXT("%s_Cells/%s"), *CityPath, *CellName(Cell.Cell)), Cell.Surfaces, Origin);
			Actor->Surfaces->SetStaticMesh(Surfaces);
			SetPieces(*Actor, Actor->Pieces, Cell.Instances);
			SetPieces(*Actor, Actor->StreetPieces, Cell.StreetPieces);
			Actor->MarkPackageDirty();
			++Result.Cells;
		}

		// Cells now empty go, with their meshes. In a partitioned world each keeps a package of its own, which no save
		// collects once the actor has left its level: it goes too, or the cell is back the next time the world loads.
		for (const TPair<FIntPoint, ADreamCityCellActor*>& Gone : Existing)
		{
			DeleteAsset(FString::Printf(TEXT("%s_Cells/%s"), *CityPath, *CellName(Gone.Key)));
			const UPackage* External = Gone.Value->GetExternalPackage();
			const FString ExternalPath = External ? External->GetName() : FString();
			World.EditorDestroyActor(Gone.Value, true);
			if (!ExternalPath.IsEmpty())
			{
				DeleteAsset(ExternalPath);
			}
			++Result.Removed;
		}

		// Lots let go of get an actor of their own, once; one already there is the hands' and is left alone.
		TSet<FDreamCityId> Placed;
		for (TActorIterator<ADreamCityLotActor> It(&World); It; ++It)
		{
			if (It->City == CityPath)
			{
				Placed.Add(It->Lot);
			}
		}
		for (const FDreamCityDetachedLot& Detached : Data.Detached)
		{
			if (Placed.Contains(Detached.Lot))
			{
				continue;
			}
			const FDreamCityLot* Lot = Data.Lots.FindByPredicate([&Detached](const FDreamCityLot& Each) { return Each.Id == Detached.Lot; });
			FVector Origin = FVector::ZeroVector;
			if (Lot && !Lot->Polygon.IsEmpty())
			{
				for (const FVector2D& Corner : Lot->Polygon)
				{
					Origin += FVector(Corner, 0.0);
				}
				Origin /= Lot->Polygon.Num();
				Origin.Z = Lot->BaseZ;
			}
			ADreamCityLotActor* Actor = World.SpawnActor<ADreamCityLotActor>(Origin, FRotator::ZeroRotator);
			Actor->City = CityPath;
			Actor->Lot = Detached.Lot;
			const FString Name = FString::Printf(TEXT("SM_Lot_%s"), *Detached.Lot.ToString().Replace(TEXT(":"), TEXT("_")));
#if WITH_EDITOR
			Actor->SetActorLabel(FString::Printf(TEXT("%s_%s"), *Data.City, *Name.RightChop(3)));
			Actor->SetFolderPath(*FString::Printf(TEXT("%s/Lots"), *Data.City));
#endif
			Actor->Surfaces->SetStaticMesh(Detached.Surfaces.IsEmpty() ? nullptr : WriteSurfaces(FString::Printf(TEXT("%s_Lots/%s"), *CityPath, *Name), Detached.Surfaces, Origin));
			SetPieces(*Actor, Actor->Pieces, Detached.Instances);
			Actor->MarkPackageDirty();
			++Result.LetGo;
		}

		// The city actor stops drawing what the cells now hold.
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (It->City == &Data && It->bPreview)
			{
				It->Modify();
				It->bPreview = false;
				It->Rebuild();
				It->MarkPackageDirty();
			}
		}
		UE_LOG(LogDreamCity, Display, TEXT("Baked %s into %d cells (%d new, %d removed)%s"), *Data.City, Result.Cells, Result.Added, Result.Removed,
			Result.LetGo > 0 ? *FString::Printf(TEXT("; %d lots let go of"), Result.LetGo) : TEXT(""));
	}
}
