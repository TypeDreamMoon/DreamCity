// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDrawing.h"

#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMesh/MeshNormals.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"

namespace DreamCityDrawingPrivate
{
	const TCHAR* const BaseMaterial = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");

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
		case EDreamCitySurfaceKind::StreetPiece:
		{
			static const FLinearColor Palette[] = { FLinearColor(0.55f, 0.50f, 0.45f), FLinearColor(0.45f, 0.47f, 0.50f), FLinearColor(0.60f, 0.57f, 0.50f), FLinearColor(0.50f, 0.42f, 0.38f) };
			return Palette[GetTypeHash(Material) % UE_ARRAY_COUNT(Palette)];
		}
		default:
			return FLinearColor(0.55f, 0.53f, 0.50f);
		}
	}

	/** "/Game/Kit/M_Wall" names the asset "/Game/Kit/M_Wall.M_Wall". */
	FString ObjectPathOf(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}
}

namespace DreamCityDrawing
{
	using namespace DreamCityDrawingPrivate;

	UE::Geometry::FDynamicMesh3 MeshOf(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces)
	{
		UE::Geometry::FDynamicMesh3 Mesh;
		Mesh.EnableAttributes();
		Mesh.Attributes()->EnableMaterialID();
		UE::Geometry::FDynamicMeshUVOverlay* UVs = Mesh.Attributes()->PrimaryUV();
		UE::Geometry::FDynamicMeshMaterialAttribute* MaterialIds = Mesh.Attributes()->GetMaterialID();
		for (int32 Section = 0; Section < Surfaces.Num(); ++Section)
		{
			const FDreamCitySurfaceMesh& Surface = Surfaces[Section];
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
		}
		UE::Geometry::FMeshNormals::InitializeOverlayToPerVertexNormals(Mesh.Attributes()->PrimaryNormals(), false);
		return Mesh;
	}

	UMaterialInterface* MaterialFor(UObject* Outer, const uint8 Kind, const FString& Material)
	{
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
		UMaterialInstanceDynamic* Coloured = UMaterialInstanceDynamic::Create(Base, Outer);
		Coloured->SetFlags(RF_Transient);
		Coloured->SetVectorParameterValue(TEXT("Color"), ColourOf(Kind, Material));
		return Coloured;
	}
}
