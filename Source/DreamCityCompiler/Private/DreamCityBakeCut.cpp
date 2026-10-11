// Copyright DreamMoon. All Rights Reserved.

#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/PackageName.h"
#include "StaticMeshAttributes.h"

namespace DreamCityBakeCutPrivate
{
	struct FCorner
	{
		FVector Position;
		FVector2D UV;
	};

	/** A point this near a wall (cm) counts as on its kept side. */
	constexpr double OnWall = 1e-6;

	/** Keeps what of a convex polygon lies on the side of a plane its normal faces, the texture coordinates carried along
	 *  each edge the plane cuts (Sutherland and Hodgman). */
	TArray<FCorner> KeepInFront(const TArray<FCorner>& In, const FVector& Point, const FVector& Normal)
	{
		TArray<FCorner> Out;
		for (int32 Index = 0; Index < In.Num(); ++Index)
		{
			const FCorner& A = In[Index];
			const FCorner& B = In[(Index + 1) % In.Num()];
			const double DA = FVector::DotProduct(A.Position - Point, Normal);
			const double DB = FVector::DotProduct(B.Position - Point, Normal);
			if (DA >= -OnWall)
			{
				Out.Add(A);
			}
			if ((DA >= -OnWall) != (DB >= -OnWall))
			{
				const double T = DA / (DA - DB);
				Out.Add({ FMath::Lerp(A.Position, B.Position, T), FMath::Lerp(A.UV, B.UV, T) });
			}
		}
		return Out;
	}

	/** The normal the points wind counter-clockwise about (Newell's), unit, or zero. */
	FVector WindingNormal(const TArray<FVector>& Points)
	{
		FVector Normal = FVector::ZeroVector;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector& A = Points[Index];
			const FVector& B = Points[(Index + 1) % Points.Num()];
			Normal += FVector((A.Y - B.Y) * (A.Z + B.Z), (A.Z - B.Z) * (A.X + B.X), (A.X - B.X) * (A.Y + B.Y));
		}
		return Normal.GetSafeNormal();
	}

	/** A clip as convex pieces, each wound counter-clockwise about Normal: itself when it is convex, else its
	 *  triangles. */
	TArray<TArray<FVector>> ConvexPieces(const TArray<FVector>& Clip, const FVector& Normal)
	{
		bool bConvex = true;
		for (int32 Index = 0; Index < Clip.Num() && bConvex; ++Index)
		{
			const FVector& A = Clip[Index];
			const FVector& B = Clip[(Index + 1) % Clip.Num()];
			const FVector& C = Clip[(Index + 2) % Clip.Num()];
			bConvex = FVector::DotProduct(FVector::CrossProduct(B - A, C - B), Normal) >= -OnWall;
		}
		if (bConvex)
		{
			return { Clip };
		}
		FVector AxisU;
		FVector AxisV;
		Normal.FindBestAxisVectors(AxisU, AxisV);
		TArray<FVector2d> Flat;
		for (const FVector& Point : Clip)
		{
			Flat.Emplace(FVector::DotProduct(Point, AxisU), FVector::DotProduct(Point, AxisV));
		}
		TArray<UE::Geometry::FIndex3i> Triangles;
		PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
		TArray<TArray<FVector>> Pieces;
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			TArray<FVector> Piece = { Clip[Triangle.A], Clip[Triangle.B], Clip[Triangle.C] };
			if (FVector::DotProduct(WindingNormal(Piece), Normal) < 0)
			{
				Swap(Piece[1], Piece[2]);
			}
			Pieces.Add(MoveTemp(Piece));
		}
		return Pieces;
	}

	/** "/Game/Kit/MI_Tile" for the asset /Game/Kit/MI_Tile.MI_Tile, as the city names materials; the full path for any
	 *  other. */
	FString PathOf(const UMaterialInterface& Material)
	{
		const FString Package = Material.GetPackage()->GetName();
		return Material.GetName() == FPackageName::GetShortName(Package) ? Package : Material.GetPathName();
	}
}

namespace DreamCity::Project
{
	using namespace DreamCityBakeCutPrivate;

	bool CutPiece(const FDreamCityPlacedPiece& Piece, FDreamCityBuildingTarget& Target)
	{
		if (Piece.Clip.Num() < 3 || Piece.Mesh.IsEmpty())
		{
			return false;
		}
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Piece.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FMeshDescription* Source = Mesh ? Mesh->GetMeshDescription(0) : nullptr;
		const FVector Normal = WindingNormal(Piece.Clip);
		if (!Source || Normal.IsZero())
		{
			return false;
		}

		// The walls the clip's edges raise along its normal, facing in, piece by convex piece.
		struct FWall
		{
			FVector Point;
			FVector Inward;
		};
		TArray<TArray<FWall>> Prisms;
		for (const TArray<FVector>& Convex : ConvexPieces(Piece.Clip, Normal))
		{
			TArray<FWall>& Walls = Prisms.AddDefaulted_GetRef();
			for (int32 Index = 0; Index < Convex.Num(); ++Index)
			{
				const FVector Along = Convex[(Index + 1) % Convex.Num()] - Convex[Index];
				if (!Along.IsNearlyZero())
				{
					Walls.Add({ Convex[Index], FVector::CrossProduct(Normal, Along).GetSafeNormal() });
				}
			}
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

		// Normals go by the inverse of the scale, so a mirrored piece still faces out.
		const FVector Scale = Piece.Transform.GetScale3D();
		const FVector InverseScale(Scale.X != 0 ? 1.0 / Scale.X : 0.0, Scale.Y != 0 ? 1.0 / Scale.Y : 0.0, Scale.Z != 0 ? 1.0 / Scale.Z : 0.0);
		const bool bMirrored = Scale.X * Scale.Y * Scale.Z < 0;
		TMap<FString, TPair<TArray<FVector>, TArray<FVector2D>>> Cut;
		for (const FTriangleID Triangle : Source->Triangles().GetElementIDs())
		{
			const TArrayView<const FVertexInstanceID> Instances = Source->GetTriangleVertexInstances(Triangle);
			TArray<FCorner> Corners;
			FVector Facing = FVector::ZeroVector;
			for (const FVertexInstanceID Instance : Instances)
			{
				const FVector Local(Positions[Source->GetVertexInstanceVertex(Instance)]);
				// Drawn texture coordinates are in cm, a metre to a unit: the mesh's own are kept as they are.
				Corners.Add({ Piece.Transform.TransformPosition(Local), FVector2D(UVs.IsValid() ? UVs.Get(Instance, 0) : FVector2f::ZeroVector) * 100.0 });
				if (Normals.IsValid())
				{
					Facing += Piece.Transform.GetRotation().RotateVector(FVector(Normals[Instance]) * InverseScale);
				}
			}
			if (Corners.Num() != 3)
			{
				continue;
			}
			// Outward: as its corners' normals say, else as the engine winds a mesh's triangles, (c - a) x (b - a).
			if (Facing.IsNearlyZero())
			{
				Facing = FVector::CrossProduct(Corners[2].Position - Corners[0].Position, Corners[1].Position - Corners[0].Position) * (bMirrored ? -1.0 : 1.0);
			}
			const FString& Material = MaterialOf(Source->GetTrianglePolygonGroup(Triangle));
			TPair<TArray<FVector>, TArray<FVector2D>>& Into = Cut.FindOrAdd(Material);
			for (const TArray<FWall>& Walls : Prisms)
			{
				TArray<FCorner> Kept = Corners;
				for (const FWall& Wall : Walls)
				{
					Kept = KeepInFront(Kept, Wall.Point, Wall.Inward);
					if (Kept.Num() < 3)
					{
						break;
					}
				}
				for (int32 Index = 1; Index + 1 < Kept.Num(); ++Index)
				{
					const FCorner* A = &Kept[0];
					const FCorner* B = &Kept[Index];
					const FCorner* C = &Kept[Index + 1];
					const FVector Winds = FVector::CrossProduct(B->Position - A->Position, C->Position - A->Position);
					if (Winds.SizeSquared() <= UE_SMALL_NUMBER)
					{
						continue;
					}
					if (FVector::DotProduct(Winds, Facing) < 0)
					{
						Swap(B, C);
					}
					Into.Key.Append({ A->Position, B->Position, C->Position });
					Into.Value.Append({ A->UV, B->UV, C->UV });
				}
			}
		}
		for (const TPair<FString, TPair<TArray<FVector>, TArray<FVector2D>>>& Each : Cut)
		{
			Target.AddTriangles(Each.Key, Each.Value.Key, Each.Value.Value);
		}
		return true;
	}
}
