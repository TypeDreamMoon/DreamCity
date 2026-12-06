// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavigationWorld.h"

#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "UObject/UnrealType.h"

namespace DreamCityNavigationWorldPrivate
{
	/** Sets what ANavigationData keeps to itself, as its Details panel would -- but without the panel's PostEditChange,
	 *  which writes the value into the project's DefaultEngine.ini as well. */
	void SetRuntimeGeneration(ANavigationData& Data, const ERuntimeGenerationType Type)
	{
		const FProperty* Property = ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"));
		if (ensure(Property && Property->GetElementSize() == sizeof(ERuntimeGenerationType)))
		{
			*Property->ContainerPtrToValuePtr<ERuntimeGenerationType>(&Data) = Type;
		}
	}

	template <typename T>
	T* FirstOf(UWorld& World)
	{
		for (TActorIterator<T> It(&World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

namespace DreamCityEditor::Navigation
{
	bool Furnish(UWorld& World, const UDreamCityData& Data, const double CellSize)
	{
		using namespace DreamCityNavigationWorldPrivate;
		if (!Data.Bounds.IsValid)
		{
			UE_LOG(LogDreamCity, Warning, TEXT("%s has no bounds: no navigation set for it"), *Data.GetName());
			return false;
		}

		ARecastNavMesh* Mesh = FirstOf<ARecastNavMesh>(World);
		if (!Mesh)
		{
			Mesh = World.SpawnActor<ARecastNavMesh>();
		}
		Mesh->Modify();
		Mesh->bIsWorldPartitioned = true;
		SetRuntimeGeneration(*Mesh, ERuntimeGenerationType::DynamicModifiersOnly);
		Mesh->TileSizeUU = TileSize;
		for (FNavMeshResolutionParam& Resolution : Mesh->NavMeshResolutionParams)
		{
			Resolution.CellSize = VoxelSize;
			Resolution.CellHeight = VoxelHeight;
		}
		Mesh->DefaultMaxSearchNodes = SearchNodes;
		Mesh->RecreateDefaultFilter();
		Mesh->SetIsSpatiallyLoaded(false);
		Mesh->MarkPackageDirty();

		const FBox Bounds(Data.Bounds.Min - FVector(Margin, Margin, Below), Data.Bounds.Max + FVector(Margin, Margin, Above));
		ANavMeshBoundsVolume* Volume = FirstOf<ANavMeshBoundsVolume>(World);
		if (!Volume)
		{
			Volume = World.SpawnActor<ANavMeshBoundsVolume>(Bounds.GetCenter(), FRotator::ZeroRotator);
		}
		Volume->Modify();
		Volume->SetActorLocation(Bounds.GetCenter());
		UCubeBuilder* Cube = NewObject<UCubeBuilder>();
		Cube->X = Bounds.GetSize().X;
		Cube->Y = Bounds.GetSize().Y;
		Cube->Z = Bounds.GetSize().Z;
		UActorFactory::CreateBrushForVolumeActor(Volume, Cube);
		Volume->SetIsSpatiallyLoaded(false);
		Volume->MarkPackageDirty();

		AWorldSettings* Settings = World.GetWorldSettings();
		Settings->Modify();
		Settings->NavigationDataChunkGridSize = static_cast<uint32>(FMath::RoundToInt(CellSize));
		Settings->NavigationDataBuilderLoadingCellSize = FMath::Max(BuilderLoadingSize, Settings->NavigationDataChunkGridSize);
		Settings->MarkPackageDirty();

		UE_LOG(LogDreamCity, Display, TEXT("Navigation set for %s: tiles %.0f cm, chunks %u cm, bounds %s"), *Data.GetName(), TileSize,
			Settings->NavigationDataChunkGridSize, *Bounds.ToString());
		return true;
	}
}
