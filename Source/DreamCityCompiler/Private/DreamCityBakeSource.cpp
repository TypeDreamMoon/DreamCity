// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeSource.h"

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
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
}

namespace DreamCityBakeSource
{
	using namespace DreamCityBakeSourcePrivate;

	bool Read(const FDreamCityPlacedPiece& Piece, const TFunctionRef<void(const FTriangle&)> Visit)
	{
		if (Piece.Mesh.IsEmpty())
		{
			return false;
		}
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Piece.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FMeshDescription* Source = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		if (!Source)
		{
			return false;
		}

		// Each material slot of the mesh as the piece is made of it: its own material where the piece keeps it.
		const TArray<FStaticMaterial>& Materials = Mesh->GetStaticMaterials();
		const FStaticMeshConstAttributes Attributes(*Source);
		const TVertexAttributesConstRef<FVector3f> Positions = Attributes.GetVertexPositions();
		const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		const TPolygonGroupAttributesConstRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		TMap<FPolygonGroupID, FString> MaterialOfGroup;
		const auto MaterialOf = [&](const FPolygonGroupID Group) -> const FString&
		{
			if (const FString* Known = MaterialOfGroup.Find(Group))
			{
				return *Known;
			}
			const FName Slot = SlotNames.IsValid() ? SlotNames[Group] : NAME_None;
			int32 Index = Materials.IndexOfByPredicate([Slot](const FStaticMaterial& Each) { return !Slot.IsNone() && (Each.ImportedMaterialSlotName == Slot || Each.MaterialSlotName == Slot); });
			if (Index == INDEX_NONE)
			{
				Index = Group.GetValue();
			}
			FString Material;
			if (Piece.Materials.IsValidIndex(Index) && !Piece.Materials[Index].IsEmpty())
			{
				Material = Piece.Materials[Index];
			}
			else if (Materials.IsValidIndex(Index) && Materials[Index].MaterialInterface)
			{
				Material = PathOf(*Materials[Index].MaterialInterface);
			}
			return MaterialOfGroup.Add(Group, Material);
		};

		for (const FTriangleID Triangle : Source->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexInstanceID> Instances = Source->GetTriangleVertexInstances(Triangle);
			if (Instances.Num() != 3)
			{
				continue;
			}
			FTriangle Found;
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FVertexInstanceID Instance = Instances[Corner];
				Found.Positions[Corner] = FVector(Positions[Source->GetVertexInstanceVertex(Instance)]);
				// Drawn texture coordinates are in cm, a metre to a unit: the mesh's own are kept as they are.
				Found.UVs[Corner] = FVector2D(UVs.IsValid() ? UVs.Get(Instance, 0) : FVector2f::ZeroVector) * 100.0;
				Found.Normals[Corner] = Normals.IsValid() ? FVector(Normals[Instance]) : FVector::ZeroVector;
			}
			Found.Material = &MaterialOf(Source->GetTrianglePolygonGroup(Triangle));
			Visit(Found);
		}
		return true;
	}

	FVector FacingOf(const FTriangle& Triangle, const FTransform& Placed)
	{
		const FVector Scale = Placed.GetScale3D();
		const FVector InverseScale(Scale.X != 0 ? 1.0 / Scale.X : 0.0, Scale.Y != 0 ? 1.0 / Scale.Y : 0.0, Scale.Z != 0 ? 1.0 / Scale.Z : 0.0);
		FVector Facing = FVector::ZeroVector;
		for (const FVector& Normal : Triangle.Normals)
		{
			Facing += Placed.GetRotation().RotateVector(Normal * InverseScale);
		}
		return Facing;
	}

	bool IsMirrored(const FTransform& Placed)
	{
		const FVector Scale = Placed.GetScale3D();
		return Scale.X * Scale.Y * Scale.Z < 0;
	}
}
