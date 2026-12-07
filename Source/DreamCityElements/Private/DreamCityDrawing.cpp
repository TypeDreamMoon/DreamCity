// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDrawing.h"

#include "Components/DynamicMeshComponent.h"
#include "DreamCityGround.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DynamicMeshEditor.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "DynamicMesh/MeshNormals.h"
#include "DynamicMesh/MeshTangents.h"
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
		case EDreamCitySurfaceKind::Plaza:
			return FLinearColor(0.40f, 0.38f, 0.34f);
		case EDreamCitySurfaceKind::Park:
			return FLinearColor(0.13f, 0.22f, 0.10f);
		case EDreamCitySurfaceKind::Viaduct:
			return FLinearColor(0.30f, 0.29f, 0.27f);
		case EDreamCitySurfaceKind::Tunnel:
			return FLinearColor(0.36f, 0.35f, 0.33f);
		case EDreamCitySurfaceKind::Retaining:
			return FLinearColor(0.42f, 0.40f, 0.37f);
		case EDreamCitySurfaceKind::Cable:
			return FLinearColor(0.02f, 0.02f, 0.02f);
		case EDreamCitySurfaceKind::Kerb:
			return FLinearColor(0.45f, 0.44f, 0.42f);
		case EDreamCitySurfaceKind::Glazing:
		case EDreamCitySurfaceKind::LiftGlass:
			return FLinearColor(0.30f, 0.36f, 0.40f);
		case EDreamCitySurfaceKind::Lettering:
			return FLinearColor(0.85f, 0.85f, 0.82f);
		case EDreamCitySurfaceKind::BusLane:
			return FLinearColor(0.16f, 0.07f, 0.05f);
		case EDreamCitySurfaceKind::MarkingYellow:
			return FLinearColor(0.62f, 0.40f, 0.05f);
		case EDreamCitySurfaceKind::BikeLane:
			return FLinearColor(0.27f, 0.08f, 0.05f);
		case EDreamCitySurfaceKind::ColourPaving:
			return FLinearColor(0.17f, 0.05f, 0.04f);
		case EDreamCitySurfaceKind::Tactile:
			return FLinearColor(0.62f, 0.45f, 0.04f);
		case EDreamCitySurfaceKind::Hump:
			return FLinearColor(0.02f, 0.02f, 0.02f);
		case EDreamCitySurfaceKind::HumpYellow:
			return FLinearColor(0.62f, 0.40f, 0.05f);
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
	UE::Geometry::FDynamicMesh3 MeshOf(const TConstArrayView<FDreamCitySurfaceMesh> Surfaces)
	{
		using namespace UE::Geometry;
		// What any surface keeps, every surface has an entry for in the mesh: a layer of texture coordinates is zero and a
		// colour white where a surface has none.
		int32 UVLayers = 1;
		bool bColors = false;
		bool bTangents = false;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			UVLayers = FMath::Max(UVLayers, 1 + (Surface.ExtraUVs.IsEmpty() ? 0 : Surface.ExtraUVChannels));
			bColors |= !Surface.Colors.IsEmpty();
			bTangents |= !Surface.Tangents.IsEmpty() && !Surface.Normals.IsEmpty();
		}

		FDynamicMesh3 Mesh;
		Mesh.EnableAttributes();
		Mesh.Attributes()->EnableMaterialID();
		if (UVLayers > 1)
		{
			Mesh.Attributes()->SetNumUVLayers(UVLayers);
		}
		if (bColors)
		{
			Mesh.Attributes()->EnablePrimaryColors();
		}
		FDynamicMeshColorOverlay* Colors = Mesh.Attributes()->PrimaryColors();
		FDynamicMeshMaterialAttribute* MaterialIds = Mesh.Attributes()->GetMaterialID();

		// The triangles of surfaces that keep normals, to give them theirs once the others are computed: where in the
		// mesh, and which vertices of the surface, in the order the mesh winds them.
		struct FAuthored
		{
			int32 Triangle;
			int32 Section;
			FIndex3i Corners;
		};
		TArray<FAuthored> Authored;
		for (int32 Section = 0; Section < Surfaces.Num(); ++Section)
		{
			const FDreamCitySurfaceMesh& Surface = Surfaces[Section];
			const int32 Channels = Surface.ExtraUVs.IsEmpty() ? 0 : Surface.ExtraUVChannels;
			TArray<int32> Vertices;
			TArray<TArray<int32>> Elements;
			Elements.SetNum(UVLayers);
			TArray<int32> ColorElements;
			for (int32 Index = 0; Index < Surface.Positions.Num(); ++Index)
			{
				Vertices.Add(Mesh.AppendVertex(FVector3d(Surface.Positions[Index])));
				Elements[0].Add(Mesh.Attributes()->GetUVLayer(0)->AppendElement(Surface.UVs.IsValidIndex(Index) ? Surface.UVs[Index] * 0.01f : FVector2f::ZeroVector));
				for (int32 Layer = 1; Layer < UVLayers; ++Layer)
				{
					Elements[Layer].Add(Mesh.Attributes()->GetUVLayer(Layer)->AppendElement(Layer <= Channels ? Surface.ExtraUVs[Index * Channels + Layer - 1] : FVector2f::ZeroVector));
				}
				if (bColors)
				{
					ColorElements.Add(Colors->AppendElement(Surface.Colors.IsValidIndex(Index) ? FVector4f(FLinearColor(Surface.Colors[Index])) : FVector4f(1.0f, 1.0f, 1.0f, 1.0f)));
				}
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
					for (int32 Layer = 0; Layer < UVLayers; ++Layer)
					{
						Mesh.Attributes()->GetUVLayer(Layer)->SetTriangle(Triangle, FIndex3i(Elements[Layer][A], Elements[Layer][B], Elements[Layer][C]));
					}
					if (bColors)
					{
						Colors->SetTriangle(Triangle, FIndex3i(ColorElements[A], ColorElements[B], ColorElements[C]));
					}
					MaterialIds->SetValue(Triangle, Section);
					if (!Surface.Normals.IsEmpty())
					{
						Authored.Add({ Triangle, Section, FIndex3i(A, B, C) });
					}
				}
			}
		}

		FDynamicMeshNormalOverlay* NormalOverlay = Mesh.Attributes()->PrimaryNormals();
		FMeshNormals::InitializeOverlayToPerVertexNormals(NormalOverlay, false);
		for (const FAuthored& Each : Authored)
		{
			const FIndex3i Elements = NormalOverlay->GetTriangle(Each.Triangle);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				NormalOverlay->SetElement(Elements[Corner], Surfaces[Each.Section].Normals[Each.Corners[Corner]]);
			}
		}

		if (bTangents)
		{
			// Computed along the texture for all, then given what the surfaces kept.
			Mesh.Attributes()->EnableTangents();
			FMeshTangentsf Tangents(&Mesh);
			Tangents.ComputeTriVertexTangents(NormalOverlay, Mesh.Attributes()->PrimaryUV(), FComputeTangentsOptions());
			Tangents.CopyToOverlays(Mesh);
			FDynamicMeshNormalOverlay* TangentOverlay = Mesh.Attributes()->PrimaryTangents();
			FDynamicMeshNormalOverlay* BinormalOverlay = Mesh.Attributes()->PrimaryBiTangents();
			for (const FAuthored& Each : Authored)
			{
				const FDreamCitySurfaceMesh& Surface = Surfaces[Each.Section];
				if (Surface.Tangents.IsEmpty())
				{
					continue;
				}
				const FIndex3i TangentElements = TangentOverlay->GetTriangle(Each.Triangle);
				const FIndex3i BinormalElements = BinormalOverlay->GetTriangle(Each.Triangle);
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					const int32 Vertex = Each.Corners[Corner];
					const FVector3f Tangent(Surface.Tangents[Vertex].X, Surface.Tangents[Vertex].Y, Surface.Tangents[Vertex].Z);
					TangentOverlay->SetElement(TangentElements[Corner], Tangent);
					BinormalOverlay->SetElement(BinormalElements[Corner], FVector3f::CrossProduct(Surface.Normals[Vertex], Tangent) * Surface.Tangents[Vertex].W);
				}
			}
		}
		return Mesh;
	}

	void SetMesh(UDynamicMeshComponent& Component, UE::Geometry::FDynamicMesh3&& Mesh)
	{
		const bool bTangents = Mesh.HasAttributes() && Mesh.Attributes()->HasTangentSpace();
		const bool bColors = Mesh.HasAttributes() && Mesh.Attributes()->HasPrimaryColors();
		Component.SetMesh(MoveTemp(Mesh));
		Component.SetTangentsType(bTangents ? EDynamicMeshComponentTangentsMode::ExternallyProvided : EDynamicMeshComponentTangentsMode::AutoCalculated);
		if (bColors)
		{
			// Colours are linear here and bytes in a static mesh, converted as a static mesh converts them.
			Component.SetVertexColorSpaceTransformMode(EDynamicMeshVertexColorTransformMode::LinearToSRGB);
		}
	}

	void Collide(UDynamicMeshComponent& Component)
	{
		// A dynamic mesh comes with no collision at all. Cooked on another thread, colliding a few frames on, but in a game's world
		// where the project says it collides at once (UDreamCityGroundSettings::bCollideAtOnce).
		Component.SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		const UWorld* World = Component.GetWorld();
		Component.bUseAsyncCooking = !(World && World->IsGameWorld() && GetDefault<UDreamCityGroundSettings>()->bCollideAtOnce);
		Component.bEnableComplexCollision = true;
		Component.bDisableMeshUVHitResults = true;
		Component.CollisionType = CTF_UseComplexAsSimple;
	}

	TArray<bool> DecalsAmong(const TConstArrayView<UMaterialInterface*> Materials)
	{
		TArray<bool> Decals;
		for (const UMaterialInterface* Material : Materials)
		{
			Decals.Add(Material && Material->IsDeferredDecal());
		}
		return Decals;
	}

	FDrawnSurfaces SplitDecals(UE::Geometry::FDynamicMesh3&& Mesh, const TConstArrayView<UMaterialInterface*> Materials)
	{
		return SplitDecals(MoveTemp(Mesh), Materials, DecalsAmong(Materials));
	}

	FDrawnSurfaces SplitDecals(UE::Geometry::FDynamicMesh3&& Mesh, const TConstArrayView<UMaterialInterface*> Materials, const TConstArrayView<bool> Decals)
	{
		using namespace UE::Geometry;
		FDrawnSurfaces Out;
		// Each section's slot in the half it goes to.
		TArray<int32> Slots;
		TArray<bool> Apart;
		for (int32 Section = 0; Section < Materials.Num(); ++Section)
		{
			const bool bDecal = Decals.IsValidIndex(Section) && Decals[Section];
			TArray<UMaterialInterface*>& Into = bDecal ? Out.DecalMaterials : Out.SolidMaterials;
			Slots.Add(Into.Num());
			Apart.Add(bDecal);
			Into.Add(Materials[Section]);
		}
		FDynamicMeshMaterialAttribute* Sections = Mesh.HasAttributes() ? Mesh.Attributes()->GetMaterialID() : nullptr;
		if (Out.DecalMaterials.IsEmpty() || !Sections)
		{
			Out.Solid = MoveTemp(Mesh);
			Out.SolidMaterials.Reset();
			Out.SolidMaterials.Append(Materials.GetData(), Materials.Num());
			Out.DecalMaterials.Reset();
			return Out;
		}
		TArray<int32> Taken;
		for (const int32 Triangle : Mesh.TriangleIndicesItr())
		{
			const int32 Section = Sections->GetValue(Triangle);
			if (Apart.IsValidIndex(Section) && Apart[Section])
			{
				Taken.Add(Triangle);
			}
		}
		Out.Decals.EnableMatchingAttributes(Mesh);
		if (!Taken.IsEmpty())
		{
			FMeshIndexMappings Mappings;
			FDynamicMeshEditResult Result;
			FDynamicMeshEditor(&Out.Decals).AppendTriangles(&Mesh, Taken, Mappings, Result, false);
			FDynamicMeshEditor(&Mesh).RemoveTriangles(Taken, true);
		}
		// Each half's slots, numbered as its materials are.
		const auto Renumber = [&Slots](FDynamicMesh3& Half)
		{
			FDynamicMeshMaterialAttribute* Ids = Half.Attributes()->GetMaterialID();
			for (const int32 Triangle : Half.TriangleIndicesItr())
			{
				const int32 Section = Ids->GetValue(Triangle);
				Ids->SetValue(Triangle, Slots.IsValidIndex(Section) ? Slots[Section] : 0);
			}
		};
		Renumber(Mesh);
		Renumber(Out.Decals);
		Out.Solid = MoveTemp(Mesh);
		return Out;
	}

	void DrawAsDecals(UDynamicMeshComponent& Component)
	{
		Component.SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Component.SetCastShadow(false);
		Component.SetEnableRaytracing(false);
		Component.bAffectDistanceFieldLighting = false;
	}

	UMaterialInterface* MaterialFor(UObject* Outer, const uint8 Kind, const FString& Material)
	{
		using namespace DreamCityDrawingPrivate;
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
