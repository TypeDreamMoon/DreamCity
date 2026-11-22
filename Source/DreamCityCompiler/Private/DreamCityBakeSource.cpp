// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeSource.h"

#include "DreamCityBuildings.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "MeshDescriptionHelper.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"

namespace DreamCityBakeSourcePrivate
{
	/** "/Game/Kit/MI_Tile" for the asset /Game/Kit/MI_Tile.MI_Tile, as the city names materials; the full path for any
	 *  other. */
	FString PathOf(const UMaterialInterface& Material)
	{
		const FString Package = Material.GetPackage()->GetName();
		return Material.GetName() == FPackageName::GetShortName(Package) ? Package : Material.GetPathName();
	}

	/** Where in a mesh's materials a polygon group is, and the material the mesh itself has there. */
	struct FGroup
	{
		int32 Slot = INDEX_NONE;
		FString Own;
	};

	/** A mesh as it is built to be drawn, and what its surfaces keep of it. */
	struct FSource
	{
		FMeshDescription Render;
		FDreamCitySurfaceLayout Layout;
		TArray<FGroup> Groups;
	};

	using FMeshes = TMap<FString, TSharedPtr<const FSource>>;
	thread_local FMeshes* Active = nullptr;

	TSharedPtr<const FSource> Build(const FString& Path)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FMeshDescription* Original = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Original)
		{
			return nullptr;
		}
		const TSharedRef<FSource> Source = MakeShared<FSource>();
		Source->Render = *Original;
		// As the engine builds the mesh to draw it, its own settings deciding what is computed and what is kept; no
		// lightmap coordinates, which many pieces in one surface would share.
		FMeshBuildSettings Settings = Mesh->GetSourceModel(0).BuildSettings;
		Settings.bGenerateLightmapUVs = false;
		FMeshDescriptionHelper(&Settings).SetupRenderMeshDescription(Mesh, Source->Render, Mesh->IsNaniteEnabled(), true);

		const FStaticMeshConstAttributes Attributes(Source->Render);
		const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		const TVertexInstanceAttributesConstRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		const TVertexInstanceAttributesConstRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		const TVertexInstanceAttributesConstRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
		const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		FDreamCitySurfaceLayout& Layout = Source->Layout;
		Layout.bNormals = Normals.IsValid();
		Layout.bTangents = Normals.IsValid() && Tangents.IsValid() && Signs.IsValid();
		for (const FVertexInstanceID Instance : Source->Render.VertexInstances().GetElementIDs())
		{
			// Tangents the build could not make -- no texture coordinates to run along -- leave none to keep.
			Layout.bTangents = Layout.bTangents && !Tangents[Instance].IsNearlyZero();
			Layout.bColors = Layout.bColors || (Colors.IsValid() && Colors[Instance] != FVector4f(1.0f, 1.0f, 1.0f, 1.0f));
		}
		Layout.ExtraUVs = UVs.IsValid() ? FMath::Clamp(UVs.GetNumChannels() - 1, 0, FDreamCityMeshCorner::MaxCarried / 2 - 3) : 0;

		// Each polygon group's material slot: by the slot's name, else by the group's index.
		const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();
		const TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		Source->Groups.SetNum(Source->Render.PolygonGroups().GetArraySize());
		for (const FPolygonGroupID Group : Source->Render.PolygonGroups().GetElementIDs())
		{
			const FName Slot = SlotNames.IsValid() ? SlotNames[Group] : NAME_None;
			int32 Index = Materials.IndexOfByPredicate([Slot](const FStaticMaterial& Each) { return !Slot.IsNone() && (Each.ImportedMaterialSlotName == Slot || Each.MaterialSlotName == Slot); });
			if (Index == INDEX_NONE)
			{
				Index = Group.GetValue();
			}
			FGroup& Found = Source->Groups[Group.GetValue()];
			Found.Slot = Index;
			if (Materials.IsValidIndex(Index) && Materials[Index].MaterialInterface)
			{
				Found.Own = PathOf(*Materials[Index].MaterialInterface);
			}
		}
		return Source;
	}

	TSharedPtr<const FSource> Load(const FString& Path)
	{
		if (!Active)
		{
			return Build(Path);
		}
		if (const TSharedPtr<const FSource>* Known = Active->Find(Path))
		{
			return *Known;
		}
		return Active->Add(Path, Build(Path));
	}
}

namespace DreamCityBakeSource
{
	FString SourceOf(const FString& Path)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Mesh || !Mesh->IsSourceModelValid(0))
		{
			return FString();
		}
		const FStaticMeshSourceModel& Model = Mesh->GetSourceModel(0);
		const FMeshDescriptionBulkData* Bulk = Model.GetMeshDescriptionBulkData();
		if (!Bulk)
		{
			return FString();
		}
		// The settings as text: they name objects too, which binary could not write.
		FString Settings;
		FMeshBuildSettings::StaticStruct()->ExportText(Settings, &Model.BuildSettings, nullptr, nullptr, PPF_None, nullptr);
		FString Key = FString::Printf(TEXT("%s|%08x|%d"), *Bulk->GetUnversionedIdString(), FCrc::StrCrc32(*Settings), Mesh->IsNaniteEnabled() ? 1 : 0);
		for (const FStaticMaterial& Material : Mesh->GetStaticMaterials())
		{
			Key += TEXT("|") + GetPathNameSafe(Material.MaterialInterface);
		}
		return Key;
	}

	FScope::FScope()
	{
		using namespace DreamCityBakeSourcePrivate;
		Outer = Active;
		Meshes = new FMeshes();
		Active = static_cast<FMeshes*>(Meshes);
	}

	FScope::~FScope()
	{
		using namespace DreamCityBakeSourcePrivate;
		Active = static_cast<FMeshes*>(Outer);
		delete static_cast<FMeshes*>(Meshes);
	}

	void Tint(const FDreamCityPlacedPiece& Piece, FDreamCitySurfaceLayout& Layout, TArray<FDreamCityMeshCorner>& Corners)
	{
		if (!Piece.bTinted)
		{
			return;
		}
		if (!Layout.bColors)
		{
			const int32 Was = Layout.Carried();
			if (Was + 4 > FDreamCityMeshCorner::MaxCarried)
			{
				return;
			}
			for (FDreamCityMeshCorner& Corner : Corners)
			{
				for (int32 Index = Was - 1; Index >= Layout.ColorAt(); --Index)
				{
					Corner.Carried[Index + 4] = Corner.Carried[Index];
				}
				for (int32 Channel = 0; Channel < 4; ++Channel)
				{
					Corner.Carried[Layout.ColorAt() + Channel] = 1.0f;
				}
			}
			Layout.bColors = true;
		}
		for (FDreamCityMeshCorner& Corner : Corners)
		{
			Corner.Carried[Layout.ColorAt()] *= Piece.Tint.R;
			Corner.Carried[Layout.ColorAt() + 1] *= Piece.Tint.G;
			Corner.Carried[Layout.ColorAt() + 2] *= Piece.Tint.B;
		}
	}

	bool IsMirrored(const FTransform& Placed)
	{
		const FVector Scale = Placed.GetScale3D();
		return Scale.X * Scale.Y * Scale.Z < 0;
	}

	bool Read(const FDreamCityPlacedPiece& Piece, const FTransform& Placed, const TFunctionRef<void(const FDreamCitySurfaceLayout&, const FPlacedTriangle&)> Visit)
	{
		using namespace DreamCityBakeSourcePrivate;
		if (Piece.Mesh.IsEmpty())
		{
			return false;
		}
		const TSharedPtr<const FSource> Source = Load(Piece.Mesh);
		if (!Source)
		{
			return false;
		}
		const FMeshDescription& Render = Source->Render;
		const FDreamCitySurfaceLayout& Layout = Source->Layout;
		const FStaticMeshConstAttributes Attributes(Render);
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		const TVertexInstanceAttributesConstRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
		const TVertexInstanceAttributesConstRef<float> Signs = Attributes.GetVertexInstanceBinormalSigns();
		const TVertexInstanceAttributesConstRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
		const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();

		// Normals go by the inverse of the scale, so a mirrored piece still faces out.
		const FVector Scale = Placed.GetScale3D();
		const FVector InverseScale(Scale.X != 0 ? 1.0 / Scale.X : 0.0, Scale.Y != 0 ? 1.0 / Scale.Y : 0.0, Scale.Z != 0 ? 1.0 / Scale.Z : 0.0);
		const FQuat Turn = Placed.GetRotation();
		const bool bMirrored = IsMirrored(Placed);

		// Each material slot of the mesh as the piece is made of it: its own material where the piece keeps it.
		TArray<FString> Materials;
		Materials.SetNum(Source->Groups.Num());
		for (int32 Group = 0; Group < Materials.Num(); ++Group)
		{
			const int32 Slot = Source->Groups[Group].Slot;
			Materials[Group] = Piece.Materials.IsValidIndex(Slot) && !Piece.Materials[Slot].IsEmpty() ? Piece.Materials[Slot] : Source->Groups[Group].Own;
		}

		for (const FTriangleID Triangle : Render.Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexInstanceID> Instances = Render.GetTriangleVertexInstances(Triangle);
			if (Instances.Num() != 3)
			{
				continue;
			}
			FPlacedTriangle Found;
			FDreamCityMeshCorner Own[3];
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FVertexInstanceID Instance = Instances[Corner];
				FDreamCityMeshCorner& Each = Own[Corner];
				Each.Position = FVector(Positions[Render.GetVertexInstanceVertex(Instance)]);
				// Drawn texture coordinates are in cm, a metre to a unit: the mesh's own are kept as they are.
				if (UVs.IsValid() && UVs.GetNumChannels() > 0)
				{
					const FVector2f UV = UVs.Get(Instance, 0);
					Each.Carried[0] = UV.X * 100.0f;
					Each.Carried[1] = UV.Y * 100.0f;
				}
				if (Layout.bNormals)
				{
					Each.Normal = FVector(Normals[Instance]).GetSafeNormal();
				}
				if (Layout.bTangents)
				{
					Each.Tangent = FVector(Tangents[Instance]).GetSafeNormal();
					Each.BinormalSign = Signs[Instance] < 0.0f ? -1.0 : 1.0;
				}
				if (Layout.bColors)
				{
					const FVector4f Color = Colors[Instance];
					Each.Carried[Layout.ColorAt()] = Color.X;
					Each.Carried[Layout.ColorAt() + 1] = Color.Y;
					Each.Carried[Layout.ColorAt() + 2] = Color.Z;
					Each.Carried[Layout.ColorAt() + 3] = Color.W;
				}
				for (int32 Channel = 0; Channel < Layout.ExtraUVs; ++Channel)
				{
					const FVector2f UV = UVs.Get(Instance, Channel + 1);
					Each.Carried[Layout.ExtraUVAt(Channel)] = UV.X;
					Each.Carried[Layout.ExtraUVAt(Channel) + 1] = UV.Y;
				}
			}
			// A normal the build left zero is the triangle's own.
			const FVector Flat = FVector::CrossProduct(Own[2].Position - Own[0].Position, Own[1].Position - Own[0].Position).GetSafeNormal();
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				FDreamCityMeshCorner Each = Own[Corner];
				if (Layout.bNormals && Each.Normal.IsZero())
				{
					Each.Normal = Flat;
				}
				FDreamCityMeshCorner& Out = Found.Corners[Corner];
				Out = Each;
				Out.Position = Placed.TransformPosition(Each.Position);
				if (Layout.bNormals)
				{
					Out.Normal = Turn.RotateVector(Each.Normal * InverseScale).GetSafeNormal();
					Found.Facing += Out.Normal;
				}
				if (Layout.bTangents)
				{
					Out.Tangent = Placed.TransformVector(Each.Tangent).GetSafeNormal();
					Out.BinormalSign = bMirrored ? -Each.BinormalSign : Each.BinormalSign;
				}
			}
			// Outward: as its corners' normals say, else as the engine winds a mesh's triangles, (c - a) x (b - a).
			if (Found.Facing.IsNearlyZero())
			{
				Found.Facing = FVector::CrossProduct(Found.Corners[2].Position - Found.Corners[0].Position, Found.Corners[1].Position - Found.Corners[0].Position) * (bMirrored ? -1.0 : 1.0);
			}
			Found.Material = &Materials[Render.GetTrianglePolygonGroup(Triangle).GetValue()];
			Visit(Layout, Found);
		}
		return true;
	}
}
