// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityDrawing.h"
#include "DreamCityReevaluation.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

ADreamCityActor::ADreamCityActor()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = false;
#if WITH_EDITORONLY_DATA
	// The city as a whole, not a place in it: always loaded in a partitioned world.
	bIsSpatiallyLoaded = false;
#endif
}

void ADreamCityActor::PostRegisterAllComponents()
{
	Super::PostRegisterAllComponents();
	if (!IsTemplate() && City && (City != Drawn || City->Revision != DrawnRevision))
	{
		Rebuild();
	}
}

#if WITH_EDITOR
TFunction<void(ADreamCityActor&)> ADreamCityActor::CompileHandler;
TFunction<void(ADreamCityActor&)> ADreamCityActor::BakeHandler;

void ADreamCityActor::Compile()
{
	if (CompileHandler)
	{
		CompileHandler(*this);
	}
}

void ADreamCityActor::BakeIntoCells()
{
	if (BakeHandler)
	{
		BakeHandler(*this);
	}
}

void ADreamCityActor::PostEditChangeProperty(FPropertyChangedEvent& Event)
{
	Super::PostEditChangeProperty(Event);
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, City) || Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, bPreview))
	{
		Rebuild();
	}
	// Other overrides are other hands: the city is made with them.
	if (Event.GetMemberPropertyName() == GET_MEMBER_NAME_CHECKED(ADreamCityActor, Overrides) && bRemakeWhenOverridesChange && Event.ChangeType != EPropertyChangeType::Interactive)
	{
		DreamCity::Reevaluation::MarkDirty(*this);
	}
}
#endif

void ADreamCityActor::Clear()
{
	if (Surfaces)
	{
		Surfaces->DestroyComponent();
		Surfaces = nullptr;
	}
	for (UHierarchicalInstancedStaticMeshComponent* Piece : Pieces)
	{
		if (Piece)
		{
			Piece->DestroyComponent();
		}
	}
	Pieces.Reset();
}

void ADreamCityActor::Rebuild()
{
	Clear();
	Drawn = City;
	DrawnRevision = City ? City->Revision : INDEX_NONE;
	if (!City || !bPreview || IsTemplate())
	{
		return;
	}
	// In a game a city grown at run time draws itself, cell by cell.
	if (GetWorld() && GetWorld()->IsGameWorld() && FindComponentByClass<UDreamCityRuntimeComponent>())
	{
		return;
	}

	// The surfaces: one mesh, a material slot per kind and material.
	TArray<UMaterialInterface*> Materials;
	for (const FDreamCitySurfaceMesh& Surface : City->Surfaces)
	{
		Materials.Add(DreamCityDrawing::MaterialFor(this, static_cast<uint8>(Surface.Kind), DreamCity::SurfaceMaterialPath(Surface)));
	}
	Surfaces = NewObject<UDynamicMeshComponent>(this, NAME_None, RF_Transient);
	Surfaces->SetupAttachment(RootComponent);
	Surfaces->SetMesh(DreamCityDrawing::MeshOf(City->Surfaces));
	// Along the texture, so a material's normals -- a roof's tiles drawn flat -- lie the way it runs.
	Surfaces->SetTangentsType(EDynamicMeshComponentTangentsMode::AutoCalculated);
	Surfaces->ConfigureMaterialSet(Materials);
	Surfaces->SetTwoSided(true);
	Surfaces->RegisterComponent();

	// The kit pieces, the lots' and then what the street profiles placed: an instanced mesh per mesh, boxes for slots
	// without one.
	UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, DreamCity::BoxMesh);
	TArray<const FDreamCityInstanceGroup*> Groups;
	for (const TArray<FDreamCityInstanceGroup>* Each : { &City->Instances, &City->StreetPieces })
	{
		for (const FDreamCityInstanceGroup& Group : *Each)
		{
			Groups.Add(&Group);
		}
	}
	for (const FDreamCityInstanceGroup* Each : Groups)
	{
		const FDreamCityInstanceGroup& Group = *Each;
		UStaticMesh* StaticMesh = Group.Mesh.IsEmpty() ? Box : LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Group.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!StaticMesh || Group.Transforms.IsEmpty())
		{
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* Piece = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		Piece->SetupAttachment(RootComponent);
		Piece->SetStaticMesh(StaticMesh);
		if (Group.Mesh.IsEmpty())
		{
			Piece->SetMaterial(0, DreamCityDrawing::MaterialFor(this, DreamCityDrawing::BoxKind, FString()));
		}
		DreamCity::ApplyMaterials(*Piece, Group.Materials);
		Piece->RegisterComponent();
		Piece->AddInstances(Group.Transforms, false);
		DreamCity::ApplyTints(*Piece, 0, Group.Tints);
		Pieces.Add(Piece);
	}
}
