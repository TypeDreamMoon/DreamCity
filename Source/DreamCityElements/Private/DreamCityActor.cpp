// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"

#include "Components/DynamicMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "DreamCityData.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/MeshNormals.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

namespace DreamCityActorPrivate
{
	const TCHAR* const BaseMaterial = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const TCHAR* const BoxMesh = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** Kit pieces drawn as boxes; not a surface kind. */
	constexpr uint8 BoxKind = 0xFF;

	/** Muted, linear colours by surface kind. */
	FLinearColor ColourOf(const uint8 Kind, const FString& Material)
	{
		switch (static_cast<EDreamCitySurfaceKind>(Kind))
		{
		case EDreamCitySurfaceKind::Ground:
			return FLinearColor(0.20f, 0.22f, 0.17f);
		case EDreamCitySurfaceKind::Carriageway:
			return FLinearColor(0.05f, 0.05f, 0.055f);
		case EDreamCitySurfaceKind::Sidewalk:
			return FLinearColor(0.32f, 0.31f, 0.29f);
		case EDreamCitySurfaceKind::Crossing:
			return FLinearColor(0.60f, 0.60f, 0.57f);
		case EDreamCitySurfaceKind::Median:
			return FLinearColor(0.18f, 0.22f, 0.14f);
		case EDreamCitySurfaceKind::Marking:
			return FLinearColor(0.70f, 0.70f, 0.65f);
		case EDreamCitySurfaceKind::Water:
			return FLinearColor(0.10f, 0.16f, 0.20f);
		case EDreamCitySurfaceKind::Wall:
			return FLinearColor(0.42f, 0.39f, 0.34f);
		case EDreamCitySurfaceKind::Building:
		{
			static const FLinearColor Palette[] = { FLinearColor(0.55f, 0.50f, 0.45f), FLinearColor(0.45f, 0.47f, 0.50f), FLinearColor(0.60f, 0.57f, 0.50f), FLinearColor(0.50f, 0.42f, 0.38f) };
			return Palette[GetTypeHash(Material) % UE_ARRAY_COUNT(Palette)];
		}
		default:
			return FLinearColor(0.55f, 0.53f, 0.50f);
		}
	}

	/** "/Game/Kit/SM_Wall" names the asset "/Game/Kit/SM_Wall.SM_Wall". */
	FString ObjectPathOf(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}
}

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

UMaterialInterface* ADreamCityActor::MaterialFor(const uint8 Kind, const FString& Material) const
{
	using namespace DreamCityActorPrivate;
	if (!Material.IsEmpty())
	{
		if (UMaterialInterface* Named = LoadObject<UMaterialInterface>(nullptr, *ObjectPathOf(Material), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Named;
		}
	}
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, BaseMaterial);
	if (!Base)
	{
		return nullptr;
	}
	UMaterialInstanceDynamic* Coloured = UMaterialInstanceDynamic::Create(Base, const_cast<ADreamCityActor*>(this));
	Coloured->SetFlags(RF_Transient);
	Coloured->SetVectorParameterValue(TEXT("Color"), ColourOf(Kind, Material));
	return Coloured;
}

void ADreamCityActor::Rebuild()
{
	using namespace DreamCityActorPrivate;
	Clear();
	Drawn = City;
	DrawnRevision = City ? City->Revision : INDEX_NONE;
	if (!City || !bPreview || IsTemplate())
	{
		return;
	}

	// The surfaces: one mesh, a material slot per kind and material.
	UE::Geometry::FDynamicMesh3 Mesh;
	Mesh.EnableAttributes();
	Mesh.Attributes()->EnableMaterialID();
	UE::Geometry::FDynamicMeshUVOverlay* UVs = Mesh.Attributes()->PrimaryUV();
	UE::Geometry::FDynamicMeshMaterialAttribute* MaterialIds = Mesh.Attributes()->GetMaterialID();
	TArray<UMaterialInterface*> Materials;
	for (int32 Section = 0; Section < City->Surfaces.Num(); ++Section)
	{
		const FDreamCitySurfaceMesh& Surface = City->Surfaces[Section];
		TArray<int32> Vertices;
		TArray<int32> Elements;
		for (int32 Index = 0; Index < Surface.Positions.Num(); ++Index)
		{
			Vertices.Add(Mesh.AppendVertex(FVector3d(Surface.Positions[Index])));
			Elements.Add(UVs->AppendElement(Surface.UVs.IsValidIndex(Index) ? Surface.UVs[Index] * 0.01f : FVector2f::ZeroVector));
		}
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			// The asset winds (b - a) x (c - a) out; a dynamic mesh, left-handed, takes (c - a) x (b - a).
			const int32 A = Surface.Indices[Index];
			const int32 B = Surface.Indices[Index + 2];
			const int32 C = Surface.Indices[Index + 1];
			const int32 Triangle = Mesh.AppendTriangle(Vertices[A], Vertices[B], Vertices[C]);
			if (Triangle >= 0)
			{
				UVs->SetTriangle(Triangle, UE::Geometry::FIndex3i(Elements[A], Elements[B], Elements[C]));
				MaterialIds->SetValue(Triangle, Section);
			}
		}
		Materials.Add(MaterialFor(static_cast<uint8>(Surface.Kind), DreamCity::SurfaceMaterialPath(Surface)));
	}
	UE::Geometry::FMeshNormals::InitializeOverlayToPerVertexNormals(Mesh.Attributes()->PrimaryNormals(), false);
	Surfaces = NewObject<UDynamicMeshComponent>(this, NAME_None, RF_Transient);
	Surfaces->SetupAttachment(RootComponent);
	Surfaces->SetMesh(MoveTemp(Mesh));
	Surfaces->ConfigureMaterialSet(Materials);
	Surfaces->SetTwoSided(true);
	Surfaces->RegisterComponent();

	// The kit pieces: an instanced mesh per mesh, boxes for slots without one.
	UStaticMesh* Box = LoadObject<UStaticMesh>(nullptr, BoxMesh);
	for (const FDreamCityInstanceGroup& Group : City->Instances)
	{
		UStaticMesh* StaticMesh = Group.Mesh.IsEmpty() ? Box : LoadObject<UStaticMesh>(nullptr, *ObjectPathOf(Group.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!StaticMesh || Group.Transforms.IsEmpty())
		{
			continue;
		}
		UHierarchicalInstancedStaticMeshComponent* Piece = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, NAME_None, RF_Transient);
		Piece->SetupAttachment(RootComponent);
		Piece->SetStaticMesh(StaticMesh);
		if (Group.Mesh.IsEmpty())
		{
			Piece->SetMaterial(0, MaterialFor(BoxKind, FString()));
		}
		Piece->RegisterComponent();
		Piece->AddInstances(Group.Transforms, false);
		Pieces.Add(Piece);
	}
}
