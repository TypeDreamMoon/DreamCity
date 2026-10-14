// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBuildings.h"

#include "DreamCityGrammarVM.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"

namespace DreamCityBuildingsPrivate
{
	/**
	 * A mesh placed as its instance says: turned into the scope's axes, then scaled, rotated and moved by the instance.
	 * The instance's scale runs along the scope's axes, so each is carried to the mesh axis turned onto it; composing the
	 * two transforms would scale the mesh along its own axes, and a mesh modelled standing on Z would be stretched out
	 * of its face where the scope stretches it up.
	 */
	FTransform MeshTransform(const FQuat& Turn, const FTransform& Instance)
	{
		const FVector Scale = Instance.GetScale3D();
		FVector MeshScale;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			const FVector Onto = Turn.RotateVector(FVector(Axis == 0, Axis == 1, Axis == 2)).GetAbs();
			MeshScale[Axis] = Scale[Onto.X >= Onto.Y && Onto.X >= Onto.Z ? 0 : (Onto.Y >= Onto.Z ? 1 : 2)];
		}
		return FTransform(Instance.GetRotation() * Turn, Instance.GetTranslation(), MeshScale);
	}
}

void FDreamCityBuildingTarget::Add(const FDreamCityBuilding& Building)
{
	for (const FDreamCityGrammarPolygon& Polygon : Building.Polygons)
	{
		AddPolygon(Polygon);
	}
	for (const FDreamCityPlacedPiece& Piece : Building.Pieces)
	{
		AddPiece(Piece, Building.Lot);
	}
}

void FDreamCityBuildingTarget::AddPolygon(const FDreamCityGrammarPolygon& Polygon)
{
	FString Material = Polygon.Material.IsNone() ? FString() : Polygon.Material.ToString();
	if (Material.IsEmpty() && !Polygon.Mesh.IsEmpty())
	{
		// The cut edge of a tiling, drawn in what its pieces are drawn in.
		if (const FString* Known = MaterialOfMesh.Find(Polygon.Mesh))
		{
			Material = *Known;
		}
		else
		{
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DreamCity::MeshObjectPath(Polygon.Mesh), nullptr, LOAD_NoWarn | LOAD_Quiet);
			const UMaterialInterface* First = Mesh ? Mesh->GetMaterial(0) : nullptr;
			if (First)
			{
				const FString Package = First->GetPackage()->GetName();
				Material = First->GetName() == FPackageName::GetShortName(Package) ? Package : First->GetPathName();
			}
			MaterialOfMesh.Add(Polygon.Mesh, Material);
		}
	}
	SurfaceFor(Material).AddPolygon(Polygon.Points, Polygon.Normal, Polygon.UAxis, Polygon.VAxis, Polygon.UVOrigin, Polygon.UVOffset);
}

void FDreamCityBuildingTarget::AddTriangles(const FString& Material, const TConstArrayView<FVector> Corners, const TConstArrayView<FVector2D> CornerUVs)
{
	SurfaceFor(Material).AddTriangles(Corners, CornerUVs);
}

FDreamCitySurfaceMesh& FDreamCityBuildingTarget::SurfaceFor(const FString& Material)
{
	int32* Found = SurfaceOf.Find(Material);
	if (!Found)
	{
		FDreamCitySurfaceMesh& Surface = Surfaces->AddDefaulted_GetRef();
		Surface.Kind = EDreamCitySurfaceKind::Building;
		Surface.Material = Material;
		Found = &SurfaceOf.Add(Material, Surfaces->Num() - 1);
	}
	return (*Surfaces)[*Found];
}

void FDreamCityBuildingTarget::AddPiece(const FDreamCityPlacedPiece& Piece, const FDreamCityId& Lot)
{
	// A group is a mesh made of given materials: the key holds both, a character no path has between them.
	FString Key = Piece.Mesh;
	for (const FString& Material : Piece.Materials)
	{
		Key += TEXT('|');
		Key += Material;
	}
	int32* Found = GroupOf.Find(Key);
	if (!Found)
	{
		FDreamCityInstanceGroup& Added = Instances->AddDefaulted_GetRef();
		Added.Mesh = Piece.Mesh;
		Added.Materials = Piece.Materials;
		Found = &GroupOf.Add(Key, Instances->Num() - 1);
	}
	FDreamCityInstanceGroup& Group = (*Instances)[*Found];
	Group.Transforms.Add(Piece.Transform);
	Group.Instances.Add(Piece.Instance);
	Group.Lots.Add(Lot);
	// Tints run beside the transforms once a piece of the group has one, the pieces without white.
	if (Piece.bTinted || !Group.Tints.IsEmpty())
	{
		while (Group.Tints.Num() < Group.Transforms.Num() - 1)
		{
			Group.Tints.Add(FVector3f::OneVector);
		}
		Group.Tints.Add(Piece.bTinted ? FVector3f(Piece.Tint.R, Piece.Tint.G, Piece.Tint.B) : FVector3f::OneVector);
	}
}

namespace DreamCity
{
	using namespace DreamCityBuildingsPrivate;

	bool PlacePiece(const FDreamCityGrammarInstance& Instance, const FDreamCityKit* Kit, const FDreamCityInstanceOverride* Override, TFunctionRef<bool(const FString&)> MeshExists,
		FString& OutMesh, FTransform& OutTransform, FTransform* OutStraight)
	{
		if (Override && Override->bHidden)
		{
			return false;
		}
		const int32 SlotIndex = Kit && !Instance.Slot.IsNone() ? Kit->FindSlot(Instance.Slot) : INDEX_NONE;
		const FDreamCityKitSlot* Slot = SlotIndex != INDEX_NONE ? &Kit->Slots[SlotIndex] : nullptr;
		// A mesh given by hand, else the kit's mesh for a slot as the kit says now, else a path the rule named.
		FString Mesh = Override && !Override->Mesh.IsEmpty() ? Override->Mesh : Slot ? Slot->Mesh : Instance.Asset;
		if (!Mesh.IsEmpty() && !MeshExists(Mesh))
		{
			Mesh.Reset();
		}
		FTransform Transform;
		if (Mesh.IsEmpty())
		{
			if (!Slot)
			{
				return false;
			}
			const FVector Size = Slot->Size.ComponentMax(FVector(1.0));
			Transform = FTransform(FQuat::Identity, Size * 0.5 - Slot->Pivot, Size / 100.0) * Instance.Transform;
		}
		else
		{
			const FQuat Turn = Slot ? Slot->MeshRotation : FQuat::Identity;
			Transform = MeshTransform(Turn, Instance.Transform);
			if (OutStraight && !Instance.Curve.IsEmpty())
			{
				*OutStraight = MeshTransform(Turn, Instance.Straight);
				if (Override)
				{
					*OutStraight = Override->Offset * *OutStraight;
				}
			}
		}
		if (Override)
		{
			Transform = Override->Offset * Transform;
		}
		OutMesh = MoveTemp(Mesh);
		OutTransform = Transform;
		return true;
	}

	TArray<FDreamCityPlacedPiece> PlacePieces(const TConstArrayView<FDreamCityGrammarInstance> Instances, const FDreamCityKit* Kit,
		TFunctionRef<const FDreamCityInstanceOverride*(const FDreamCityId&)> OverrideOf, TFunctionRef<bool(const FString&)> MeshExists)
	{
		TArray<FDreamCityPlacedPiece> Pieces;
		Pieces.Reserve(Instances.Num());
		for (const FDreamCityGrammarInstance& Instance : Instances)
		{
			FDreamCityPlacedPiece Piece;
			const FDreamCityInstanceOverride* Override = OverrideOf(Instance.Instance);
			if (PlacePiece(Instance, Kit, Override, MeshExists, Piece.Mesh, Piece.Transform, &Piece.Straight))
			{
				Piece.Instance = Instance.Instance;
				Piece.bTinted = Instance.bTinted;
				Piece.Tint = Instance.Tint;
				Piece.Clip = Instance.Clip;
				if (!Piece.Mesh.IsEmpty())
				{
					Piece.Curve = Instance.Curve;
				}
				// A mesh given by hand is drawn as it is; so is a box standing in for a mesh not there.
				if (!Piece.Mesh.IsEmpty() && !(Override && !Override->Mesh.IsEmpty()))
				{
					for (const FName& Material : Instance.Materials)
					{
						Piece.Materials.Add(Material.IsNone() ? FString() : Material.ToString());
					}
				}
				Pieces.Add(MoveTemp(Piece));
			}
		}
		return Pieces;
	}

	FDreamCityBuilding GrowBuilding(const FDreamCityLot& Lot, const FDreamCityExpansion& Expansion)
	{
		static const FDreamCityKit NoKit;
		FDreamCityBuilding Building;
		Building.Lot = Lot.Id;
		const FDreamCityGrammarIR* Grammar = Expansion.FindGrammar(Lot.Grammar);
		if (!Grammar)
		{
			return Building;
		}
		const FDreamCityKit* Kit = Expansion.FindKit(Grammar->Kit);
		FDreamCityGrammarOutput Expanded = Grammar::Expand(Lot, *Grammar, Kit ? *Kit : NoKit);
		Building.Pieces = PlacePieces(Expanded.Instances, Kit, [&Expansion](const FDreamCityId& Instance) { return Expansion.FindPiece(Instance); },
			[&Expansion](const FString& Mesh) { return Expansion.MeshExists(Mesh); });
		Building.Polygons = MoveTemp(Expanded.Polygons);
		Building.Diagnostics = MoveTemp(Expanded.Diagnostics);
		return Building;
	}
}
