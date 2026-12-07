// Copyright DreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetRegistryModule.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "DreamCityVehicleLook.h"
#include "DynamicMeshToMeshDescription.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/Material.h"
#include "Misc/PackageName.h"
#include "Engine/StaticMesh.h"
#include "MeshConstraints.h"
#include "MeshConstraintsUtil.h"
#include "MeshDescription.h"
#include "MeshDescriptionToDynamicMesh.h"
#include "MeshSimplification.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshCompiler.h"
#include "StaticMeshResources.h"
#include "Vehicles/DreamCityVehicleImport.h"

namespace DreamCityVehicleFarPrivate
{
	using namespace UE::Geometry;

	/** The name a slot's polygons are matched to it by: as it was imported, else as it is called. */
	FName SlotOf(const FSkeletalMaterial& Material)
	{
		return Material.ImportedMaterialSlotName.IsNone() ? Material.MaterialSlotName : Material.ImportedMaterialSlotName;
	}

	/**
	 * The skeletal mesh as it was made, every triangle of it, as a static mesh's description: a vertex a place, a vertex
	 * instance a corner as the mesh has it -- its normal, tangent, texture coordinates and colour -- and a polygon group a
	 * material slot, in their order, so a group's ID is its slot's index.
	 */
	FMeshDescription Describe(const USkeletalMesh& Mesh)
	{
		FMeshDescription Description;
		FStaticMeshAttributes Attributes(Description);
		Attributes.Register();
		const FSkeletalMeshLODModel& Lod = Mesh.GetImportedModel()->LODModels[0];
		const int32 Coordinates = FMath::Max<int32>(1, Lod.NumTexCoords);
		Attributes.GetVertexInstanceUVs().SetNumChannels(Coordinates);
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		TVertexInstanceAttributesRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TVertexInstanceAttributesRef<FVector4f> Colours = Attributes.GetVertexInstanceColors();
		TPolygonGroupAttributesRef<FName> Slots = Attributes.GetPolygonGroupMaterialSlotNames();

		const TArray<FSkeletalMaterial>& Materials = Mesh.GetMaterials();
		TArray<FPolygonGroupID> Groups;
		for (const FSkeletalMaterial& Material : Materials)
		{
			const FPolygonGroupID Group = Description.CreatePolygonGroup();
			Slots[Group] = SlotOf(Material);
			Groups.Add(Group);
		}
		TMap<FVector3f, FVertexID> Places;
		TArray<FVertexInstanceID> Corners;
		TArray<FVertexID> CornerPlaces;
		for (const FSkelMeshSection& Section : Lod.Sections)
		{
			Corners.SetNum(FMath::Max(Corners.Num(), static_cast<int32>(Section.BaseVertexIndex) + Section.SoftVertices.Num()));
			CornerPlaces.SetNum(Corners.Num());
			for (int32 Index = 0; Index < Section.SoftVertices.Num(); ++Index)
			{
				const FSoftSkinVertex& Soft = Section.SoftVertices[Index];
				FVertexID Place;
				if (const FVertexID* There = Places.Find(Soft.Position))
				{
					Place = *There;
				}
				else
				{
					Place = Description.CreateVertex();
					Positions[Place] = Soft.Position;
					Places.Add(Soft.Position, Place);
				}
				const FVertexInstanceID Corner = Description.CreateVertexInstance(Place);
				Normals[Corner] = FVector3f(Soft.TangentZ);
				Tangents[Corner] = FVector3f(Soft.TangentX);
				Signs[Corner] = Soft.TangentZ.W < 0.0f ? -1.0f : 1.0f;
				for (int32 Channel = 0; Channel < Coordinates; ++Channel)
				{
					UVs.Set(Corner, Channel, Soft.UVs[Channel]);
				}
				Colours[Corner] = FVector4f(FLinearColor(Soft.Color));
				Corners[Section.BaseVertexIndex + Index] = Corner;
				CornerPlaces[Section.BaseVertexIndex + Index] = Place;
			}
		}
		for (const FSkelMeshSection& Section : Lod.Sections)
		{
			if (!Groups.IsValidIndex(Section.MaterialIndex))
			{
				continue;
			}
			for (uint32 Triangle = 0; Triangle < Section.NumTriangles; ++Triangle)
			{
				const uint32 First = Section.BaseIndex + Triangle * 3;
				const uint32 A = Lod.IndexBuffer[First];
				const uint32 B = Lod.IndexBuffer[First + 1];
				const uint32 C = Lod.IndexBuffer[First + 2];
				// A triangle of two corners in one place is none.
				if (CornerPlaces[A] == CornerPlaces[B] || CornerPlaces[B] == CornerPlaces[C] || CornerPlaces[A] == CornerPlaces[C])
				{
					continue;
				}
				Description.CreateTriangle(Groups[Section.MaterialIndex], { Corners[A], Corners[B], Corners[C] });
			}
		}
		return Description;
	}

	/**
	 * Description cut to at most Target triangles but its lamps': the lamps' triangles held as they are, every vertex and edge
	 * of them; a slot's edge with another slot, an open edge and a seam kept so, each collapsed only along itself. An edge
	 * collapses to its middle, so no vertex comes to stand outside the mesh's bounds -- a quadric's best place can, a wheel's
	 * rim below the ground -- and those on its bounds are held: it stands where it stood, as large. (Collapsed to one of its
	 * ends instead, an edge where seams meet may not collapse at all, and a mesh shaded flat is seams everywhere.)
	 */
	FMeshDescription Cut(const FMeshDescription& Description, const int32 Lamps, const int32 Target)
	{
		FDynamicMesh3 Mesh;
		FMeshDescriptionToDynamicMesh ToDynamic;
		ToDynamic.Convert(&Description, Mesh);
		FMeshConstraints Constraints;
		FMeshConstraintsUtil::ConstrainAllBoundariesAndSeams(Constraints, Mesh, EEdgeRefineFlags::NoFlip, EEdgeRefineFlags::NoConstraint, EEdgeRefineFlags::NoFlip,
			/*bAllowSeamSplits*/ false, /*bAllowSeamSmoothing*/ false, /*bAllowSeamCollapse*/ true);
		if (const FDynamicMeshMaterialAttribute* Materials = Mesh.HasAttributes() ? Mesh.Attributes()->GetMaterialID() : nullptr)
		{
			for (const int32 Triangle : Mesh.TriangleIndicesItr())
			{
				if (Materials->GetValue(Triangle) != Lamps)
				{
					continue;
				}
				const FIndex3i Vertices = Mesh.GetTriangle(Triangle);
				const FIndex3i Edges = Mesh.GetTriEdges(Triangle);
				for (int32 Corner = 0; Corner < 3; ++Corner)
				{
					Constraints.SetOrUpdateVertexConstraint(Vertices[Corner], FVertexConstraint::FullyConstrained());
					Constraints.SetOrUpdateEdgeConstraint(Edges[Corner], FEdgeConstraint::FullyConstrained());
				}
			}
		}
		const FAxisAlignedBox3d Bounds = Mesh.GetBounds();
		for (const int32 Vertex : Mesh.VertexIndicesItr())
		{
			const FVector3d At = Mesh.GetVertex(Vertex);
			bool bOnBounds = false;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				bOnBounds |= FMath::IsNearlyEqual(At[Axis], Bounds.Min[Axis], 0.01) || FMath::IsNearlyEqual(At[Axis], Bounds.Max[Axis], 0.01);
			}
			if (bOnBounds)
			{
				Constraints.SetOrUpdateVertexConstraint(Vertex, FVertexConstraint::FullyConstrained());
			}
		}
		Mesh.Attributes()->SplitAllBowties();
		FAttrMeshSimplification Reducer(&Mesh);
		Reducer.CollapseMode = FAttrMeshSimplification::ESimplificationCollapseModes::AverageVertexPosition;
		Reducer.bAllowSeamCollapse = true;
		Reducer.SetEdgeFlipTolerance(1.e-5);
		Reducer.SetExternalConstraints(MoveTemp(Constraints));
		Reducer.MeshBoundaryConstraint = EEdgeRefineFlags::NoFlip;
		Reducer.GroupBoundaryConstraint = EEdgeRefineFlags::NoConstraint;
		Reducer.MaterialBoundaryConstraint = EEdgeRefineFlags::NoFlip;
		Reducer.SimplifyToTriangleCount(Target);
		Mesh.CompactInPlace();

		FMeshDescription Cut;
		FStaticMeshAttributes(Cut).Register();
		FDynamicMeshToMeshDescription ToDescription;
		ToDescription.Convert(&Mesh, Cut);
		return Cut;
	}
}

namespace DreamCity::Vehicles
{
	UStaticMesh* MakeFar(const USkeletalMesh& Mesh, const FShape& Shape, const FOptions& Options, TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		using namespace DreamCityVehicleFarPrivate;
		const TArray<FSkeletalMaterial>& Materials = Mesh.GetMaterials();
		FMeshDescription Description = Describe(Mesh);
		const int32 Lamps = Materials.IndexOfByPredicate([](const FSkeletalMaterial& Material) { return Material.MaterialSlotName == TEXT("Lamps"); });
		const int32 Whole = Description.Triangles().Num();
		if (!Options.bNanite && Whole > Options.FarTriangles)
		{
			Description = Cut(Description, Lamps, FMath::Max(Options.FarTriangles, Shape.LampTriangles));
			// Its groups made again a material each, a group's ID its material's index: each slot's name again.
			FStaticMeshAttributes Attributes(Description);
			TPolygonGroupAttributesRef<FName> Slots = Attributes.GetPolygonGroupMaterialSlotNames();
			for (const FPolygonGroupID Group : Description.PolygonGroups().GetElementIDs())
			{
				Slots[Group] = Materials.IsValidIndex(Group.GetValue()) ? SlotOf(Materials[Group.GetValue()]) : Slots[Group];
			}
		}
		const int32 Kept = Description.Triangles().Num();
		if (!Options.bNanite && Kept > Options.FarTriangles)
		{
			AddDiagnostic(Diagnostics, Codes::FarOverBudget, EDreamCityDiagnosticSeverity::Warning,
				FString::Printf(TEXT("its far mesh is %d triangles where %d were asked, its lamps' %d kept whole"), Kept, Options.FarTriangles, Shape.LampTriangles), &Mesh);
		}

		const FString Name = TEXT("SM_Veh_") + Shape.Name;
		UPackage* Package = PackageBeside(Mesh, Name);
		UStaticMesh* Far = FindObject<UStaticMesh>(Package, *Name);
		const bool bMade = !Far;
		Far = Far ? Far : NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
		Far->PreEditChange(nullptr);
		// Its slots the mesh's, but its Glass the traffic's far glass, opaque: hundreds of far vehicles drawn with the near pane
		// would each be sorted and drawn over, and far off no one sees into a car.
		UMaterialInterface* FarGlass = LoadObject<UMaterial>(nullptr, *(FString(DreamCity::Traffic::VehicleGlassFarMasterPath) + TEXT(".")
			+ FPackageName::GetShortName(DreamCity::Traffic::VehicleGlassFarMasterPath)));
		TArray<FStaticMaterial> Slots;
		for (const FSkeletalMaterial& Material : Materials)
		{
			const bool bGlass = FarGlass && Material.MaterialSlotName == TEXT("Glass");
			Slots.Add(FStaticMaterial(bGlass ? FarGlass : Material.MaterialInterface.Get(), Material.MaterialSlotName, SlotOf(Material)));
		}
		Far->SetStaticMaterials(Slots);
		Far->GetSectionInfoMap().Clear();
		Far->SetNumSourceModels(1);
		FStaticMeshSourceModel& Source = Far->GetSourceModel(0);
		Source.BuildSettings.bRecomputeNormals = false;
		Source.BuildSettings.bRecomputeTangents = true;
		Source.BuildSettings.bUseMikkTSpace = true;
		Source.BuildSettings.bGenerateLightmapUVs = false;
		Source.BuildSettings.bRemoveDegenerates = true;
		FMeshNaniteSettings Nanite = Far->GetNaniteSettings();
		Nanite.bEnabled = Options.bNanite;
		if (Options.bNanite)
		{
			Nanite.FallbackTarget = ENaniteFallbackTarget::PercentTriangles;
			Nanite.FallbackPercentTriangles = FMath::Clamp(static_cast<float>(Options.FarTriangles) / FMath::Max(Whole, 1), 0.0f, 1.0f);
		}
		Far->SetNaniteSettings(Nanite);
		Far->CreateMeshDescription(0, MoveTemp(Description));
		Far->CommitMeshDescription(0);
		Far->Build(/*bInSilent*/ true);
		Far->PostEditChange();
		FStaticMeshCompilingManager::Get().FinishCompilation({ Far });
		FillZeroDensities(*Far);
		Far->MarkPackageDirty();
		if (bMade)
		{
			FAssetRegistryModule::AssetCreated(Far);
		}
		return Far;
	}

	int32 FillZeroDensities(UStaticMesh& Mesh)
	{
		FStaticMeshCompilingManager::Get().FinishCompilation({ &Mesh });
		const FStaticMeshRenderData* RenderData = Mesh.GetRenderData();
		if (!RenderData || RenderData->LODResources.IsEmpty())
		{
			return 0;
		}
		const int32 Channels = FMath::Min(static_cast<int32>(RenderData->LODResources[0].GetNumTexCoords()), static_cast<int32>(TEXSTREAM_MAX_NUM_UVCHANNELS));
		TArray<FStaticMaterial>& Slots = Mesh.GetStaticMaterials();
		TSet<int32> Given;
		for (int32 Channel = 0; Channel < Channels; ++Channel)
		{
			double Sum = 0.0;
			int32 Count = 0;
			for (const FStaticMaterial& Slot : Slots)
			{
				if (Slot.UVChannelData.bInitialized && Slot.UVChannelData.LocalUVDensities[Channel] > 0.0f)
				{
					Sum += Slot.UVChannelData.LocalUVDensities[Channel];
					++Count;
				}
			}
			const float Density = Count > 0 ? static_cast<float>(Sum / Count) : FMath::Max(static_cast<float>(Mesh.GetBounds().SphereRadius * 2.0), 1.0f);
			for (int32 Index = 0; Index < Slots.Num(); ++Index)
			{
				FMeshUVChannelInfo& Data = Slots[Index].UVChannelData;
				if (Data.bInitialized && !(Data.LocalUVDensities[Channel] > 0.0f))
				{
					Data.LocalUVDensities[Channel] = Density;
					Data.bOverrideDensities = true;
					Given.Add(Index);
				}
			}
		}
		if (!Given.IsEmpty())
		{
			// Kept as given: the render data's copy, for texture streaming's views, made again from them.
			Mesh.UpdateUVChannelData(false);
		}
		return Given.Num();
	}
}
