// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoomDrawing.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityDrawing.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace DreamCityRoomDrawingPrivate
{
	/** Drawn where the world says, whatever its parent is: what it draws is placed in world space. */
	void AttachRoomPart(USceneComponent& Component, USceneComponent& Parent)
	{
		Component.SetupAttachment(&Parent);
		Component.SetAbsolute(true, true, true);
		Component.SetWorldTransform(FTransform::Identity);
	}
}

UStaticMesh* UDreamCityRoomDrawing::MeshFor(const FString& Mesh)
{
	if (const TObjectPtr<UStaticMesh>* Found = Meshes.Find(Mesh))
	{
		return *Found;
	}
	UStaticMesh* Loaded = Mesh.IsEmpty() ? nullptr : LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
	Meshes.Add(Mesh, Loaded);
	return Loaded;
}

void UDreamCityRoomDrawing::Draw(const FDreamCityFurnishing& Furnished, const FDreamCityId& Lot)
{
	// Gathered as a bake gathers a building: its surfaces by material, its pieces by mesh and materials.
	FDreamCityBuilding Building;
	Building.Lot = Lot;
	Building.Pieces = Furnished.Pieces;
	Building.Polygons = Furnished.Polygons;
	TArray<FDreamCitySurfaceMesh> Gathered;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Gathered, Groups);
	Target.Add(Building);

	for (const FDreamCityPlacedPiece& Piece : Furnished.Pieces)
	{
		const UStaticMesh* Mesh = MeshFor(Piece.Mesh);
		if (Mesh)
		{
			Boxes.Add(Mesh->GetBoundingBox().TransformBy(Piece.Transform));
			Placements.Emplace(Mesh->GetBoundingBox(), Piece.Transform);
		}
	}

	if (!Gathered.IsEmpty())
	{
		TArray<UMaterialInterface*> Sections;
		for (const FDreamCitySurfaceMesh& Surface : Gathered)
		{
			Sections.Add(DreamCityDrawing::MaterialFor(this, static_cast<uint8>(Surface.Kind), DreamCity::SurfaceMaterialPath(Surface)));
		}
		DreamCityDrawing::FDrawnSurfaces Drawn = DreamCityDrawing::SplitDecals(DreamCityDrawing::MeshOf(Gathered), Sections);
		if (Drawn.Solid.TriangleCount() > 0)
		{
			UDynamicMeshComponent* Component = NewObject<UDynamicMeshComponent>(GetOwner(), NAME_None, RF_Transient);
			DreamCityRoomDrawingPrivate::AttachRoomPart(*Component, *this);
			DreamCityDrawing::SetMesh(*Component, MoveTemp(Drawn.Solid));
			Component->ConfigureMaterialSet(Drawn.SolidMaterials);
			Component->SetTwoSided(true);
			Component->RegisterComponent();
			Surfaces.Add(Component);
		}
	}

	for (FDreamCityInstanceGroup& Group : Groups)
	{
		UStaticMesh* Mesh = MeshFor(Group.Mesh);
		if (!Mesh || Group.Transforms.IsEmpty())
		{
			continue;
		}
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
		DreamCityRoomDrawingPrivate::AttachRoomPart(*Component, *this);
		Component->SetStaticMesh(Mesh);
		DreamCity::ApplyMaterials(*Component, Group.Materials);
		DreamCity::ApplyDecal(*Component, Group.bDecal);
		DreamCity::ApplyCullDistance(*Component, Group.CullDistance);
		// A room's pieces collide each with a body of its own: there is no lot's body of the room's to merge them into.
		DreamCity::Collision::ApplyMode(*Component, Group.Collision == EDreamCityCollision::None ? EDreamCityCollision::None : EDreamCityCollision::Own);
		Component->RegisterComponent();
		DreamCity::ApplyShown(*Component, Group.Shown, Group.Rounds);
		Pieces.Add(Component);
		Pending += Group.Transforms.Num();
		FPendingGroup& Queued = Queue.AddDefaulted_GetRef();
		Queued.Component = Component;
		Queued.Group = MoveTemp(Group);
	}
}

int32 UDreamCityRoomDrawing::AddPending(const int32 Budget)
{
	int32 Added = 0;
	while (!Queue.IsEmpty() && Added < Budget)
	{
		FPendingGroup& Front = Queue[0];
		const FDreamCityInstanceGroup& Group = Front.Group;
		const int32 Left = Group.Transforms.Num() - Front.Next;
		UInstancedStaticMeshComponent* Component = Front.Component.Get();
		if (!Component || Left <= 0)
		{
			Pending -= FMath::Max(Left, 0);
			Queue.RemoveAt(0, EAllowShrinking::No);
			continue;
		}
		const int32 Count = FMath::Min(Left, Budget - Added);
		const int32 First = Component->GetInstanceCount();
		Component->AddInstances(TArray<FTransform>(Group.Transforms.GetData() + Front.Next, Count), /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
		const bool bTints = Group.Tints.Num() >= Front.Next + Count;
		const bool bGrimes = Group.Grimes.Num() >= Front.Next + Count;
		const bool bLights = Group.Lights.Num() >= Front.Next + Count;
		if (bTints || bGrimes || bLights)
		{
			DreamCity::ApplyCustomData(*Component, First, bTints ? MakeArrayView(Group.Tints.GetData() + Front.Next, Count) : TConstArrayView<FVector3f>(),
				bGrimes ? MakeArrayView(Group.Grimes.GetData() + Front.Next, Count) : TConstArrayView<FVector2f>(),
				bLights ? MakeArrayView(Group.Lights.GetData() + Front.Next, Count) : TConstArrayView<FVector3f>());
		}
		Front.Next += Count;
		Added += Count;
		Pending -= Count;
		Laid += Count;
		if (Front.Next >= Group.Transforms.Num())
		{
			Queue.RemoveAt(0, EAllowShrinking::No);
		}
	}
	return Added;
}

void UDreamCityRoomDrawing::OnUnregister()
{
	for (UInstancedStaticMeshComponent* Component : Pieces)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	for (UDynamicMeshComponent* Component : Surfaces)
	{
		if (Component)
		{
			Component->DestroyComponent();
		}
	}
	Pieces.Reset();
	Surfaces.Reset();
	Queue.Reset();
	Pending = 0;
	Super::OnUnregister();
}
